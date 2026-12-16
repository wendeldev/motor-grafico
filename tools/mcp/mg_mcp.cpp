// mg_mcp.cpp - servidor MCP (Model Context Protocol) do Motor Gráfico.
//
// Deixa um assistente (Claude) criar e editar projetos usando o MESMO núcleo do editor: as mudanças passam pela
// normalização do projeto, os testes jogam a fase de verdade (World) e os prints saem do desenho por software.
//
// Protocolo: JSON-RPC 2.0, uma mensagem por linha em stdin/stdout. Uso:
//   mg_mcp <pasta dos projetos>          (padrão: ./projetos, ou a variável MG_PROJETOS)
// Os projetos ficam em <pasta>/<nome>/ e "publicar" gera <pasta>/<nome>.zip — o editor Android baixa esse .zip
// pelo botão "Baixar do Claude".
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "core/Json.h"
#include "editor/Editor.h"
#include "game/Assistant.h"
#include "game/Blueprint.h"
#include "game/Catalog.h"
#include "game/Project.h"
#include "game/World.h"
#include "render/Image.h"
#include "render/SceneRenderer.h"
#include "render/SoftRenderer.h"
#include "render/Model3D.h"
#include "studio/AssetStudio.h"
#ifdef MG_MCP_GL
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include "render/GLRenderer.h"
#include "render/Scene3D.h"
#endif

extern "C" unsigned char* stbi_zlib_compress(unsigned char* data, int data_len, int* out_len, int quality);
extern "C" char* stbi_zlib_decode_noheader_malloc(const char* buffer, int len, int* outlen);

namespace fs = std::filesystem;
using namespace mg;

#ifndef MG_SOURCE_DIR
#define MG_SOURCE_DIR "."
#endif

namespace {

std::string g_root;
std::map<std::string, std::unique_ptr<Editor>> g_open;

struct ToolError { std::string msg; };
[[noreturn]] void fail(const std::string& m) { throw ToolError{m}; }

// ------------------------------------------------------------------ utilidades

std::string base64(const std::string& in) {
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((in.size() + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 2 < in.size(); i += 3) {
        unsigned v = (unsigned char)in[i] << 16 | (unsigned char)in[i + 1] << 8 | (unsigned char)in[i + 2];
        out += t[v >> 18]; out += t[(v >> 12) & 63]; out += t[(v >> 6) & 63]; out += t[v & 63];
    }
    if (i + 1 == in.size()) {
        unsigned v = (unsigned char)in[i] << 16;
        out += t[v >> 18]; out += t[(v >> 12) & 63]; out += "==";
    } else if (i + 2 == in.size()) {
        unsigned v = (unsigned char)in[i] << 16 | (unsigned char)in[i + 1] << 8;
        out += t[v >> 18]; out += t[(v >> 12) & 63]; out += t[(v >> 6) & 63]; out += '=';
    }
    return out;
}

std::string unbase64(const std::string& in) {
    std::string out;
    unsigned v = 0;
    int bits = 0;
    for (char ch : in) {
        int d;
        if (ch >= 'A' && ch <= 'Z') d = ch - 'A';
        else if (ch >= 'a' && ch <= 'z') d = ch - 'a' + 26;
        else if (ch >= '0' && ch <= '9') d = ch - '0' + 52;
        else if (ch == '+' || ch == '-') d = 62;
        else if (ch == '/' || ch == '_') d = 63;
        else continue;
        v = v << 6 | (unsigned)d;
        bits += 6;
        if (bits >= 8) { bits -= 8; out += (char)((v >> bits) & 0xff); }
    }
    return out;
}

// Nome de pasta seguro a partir do nome do projeto ("Meu Jogo!" -> "meu-jogo").
std::string slug(const std::string& s) {
    std::string out;
    for (unsigned char ch : s) {
        if (std::isalnum(ch)) out += (char)std::tolower(ch);
        else if (ch >= 0x80) out += (char)ch;   // mantém acentos (UTF-8)
        else if (!out.empty() && out.back() != '-') out += '-';
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    return out.empty() ? "projeto" : out;
}

bool validProjectName(const std::string& n) {
    return !n.empty() && n.find("..") == std::string::npos && n.find('/') == std::string::npos && n[0] != '.';
}

std::string projDir(const std::string& name) {
    if (!validProjectName(name)) fail("nome de projeto inválido: " + name);
    return g_root + "/" + name;
}

Editor& openProj(const std::string& name) {
    auto it = g_open.find(name);
    if (it != g_open.end()) return *it->second;
    std::string dir = projDir(name), err;
    if (!fs::exists(dir + "/project.json")) fail("projeto não encontrado: " + name + " (use listar_projetos)");
    auto ed = std::make_unique<Editor>();
    ed->setViewport(960, 540, 1);
    if (!ed->openProject(dir, err)) fail("não abriu o projeto: " + err);
    Editor& ref = *ed;
    g_open[name] = std::move(ed);
    return ref;
}

void saveProj(Editor& ed) {
    std::string err;
    if (!ed.save(err)) fail("não salvou: " + err);
}

// Aplica um projeto modificado (completo ou leve) e salva.
void applyProject(Editor& ed, const Json& p) {
    std::string err;
    if (!ed.setProjectJson(p.dump(), err)) fail("projeto recusado: " + err);
    saveProj(ed);
}

const Json& findScene(const Json& p, const std::string& key) {
    if (key.empty()) {
        const Json* s = findById(p.get("scenes"), p.get("settings").getStr("startScene"));
        if (s) return *s;
        if (p.get("scenes").size()) return p.get("scenes")[0];
        fail("o projeto não tem fases");
    }
    for (auto& s : p.get("scenes").items()) if (s.getStr("id") == key || s.getStr("name") == key) return s;
    char* end = nullptr;
    long i = std::strtol(key.c_str(), &end, 10);
    if (end && *end == 0 && i >= 0 && (size_t)i < p.get("scenes").size()) return p.get("scenes")[(size_t)i];
    fail("fase não encontrada: " + key);
}

int sceneIndex(const Json& p, const std::string& key) {
    const Json& s = findScene(p, key);
    return indexById(p.get("scenes"), s.getStr("id"));
}

int layerIndex(const Json& scene, const Json& key, const char* wantKind) {
    const Json& layers = scene.get("layers");
    if (key.isNumber()) {
        int i = key.integer();
        if (i >= 0 && (size_t)i < layers.size()) return i;
        fail("camada fora da lista: " + std::to_string(i));
    }
    std::string k = key.str("");
    for (size_t i = 0; i < layers.size(); ++i)
        if (!k.empty() ? (layers[i].getStr("id") == k || layers[i].getStr("name") == k) : layers[i].getStr("kind") == wantKind)
            return (int)i;
    fail(k.empty() ? std::string("a fase não tem camada do tipo ") + wantKind : "camada não encontrada: " + k);
}

std::string typeId(const Json& p, const std::string& key) {
    for (auto& t : p.get("objectTypes").items()) if (t.getStr("id") == key) return key;
    for (auto& t : p.get("objectTypes").items()) if (t.getStr("name") == key) return t.getStr("id");
    fail("tipo de objeto não encontrado: " + key + " (veja resumo)");
}

// Caminho dentro do JSON: "objectTypes/Herói/behaviors/0". Em listas, cada parte pode ser índice, id, nome ou uid.
Json* walk(Json& root, const std::string& path, bool create, std::string* lastKey = nullptr, Json** parent = nullptr) {
    Json* cur = &root;
    std::vector<std::string> parts;
    std::stringstream ss(path);
    std::string part;
    while (std::getline(ss, part, '/')) if (!part.empty()) parts.push_back(part);
    for (size_t pi = 0; pi < parts.size(); ++pi) {
        const std::string& k = parts[pi];
        if (parent) *parent = cur;
        if (lastKey) *lastKey = k;
        if (cur->isArray()) {
            Json* next = nullptr;
            for (auto& it : cur->items())
                if (it.isObject() && (it.getStr("id") == k || it.getStr("name") == k ||
                                      (it.has("uid") && std::to_string(it.getInt("uid")) == k))) { next = &it; break; }
            if (!next) {
                char* end = nullptr;
                long i = std::strtol(k.c_str(), &end, 10);
                if (end && *end == 0 && i >= 0 && (size_t)i < cur->size()) next = &(*cur)[(size_t)i];
            }
            if (!next) return nullptr;
            cur = next;
        } else if (cur->isObject()) {
            Json* next = cur->find(k);
            if (!next) {
                if (!create) return nullptr;
                next = &(*cur)[k];
            }
            cur = next;
        } else if (create && cur->isNull()) {
            cur = &(*cur)[k];
        } else {
            return nullptr;
        }
    }
    return cur;
}

std::string clip(const std::string& s, size_t max = 60000) {
    if (s.size() <= max) return s;
    return s.substr(0, max) + "\n... (cortado: " + std::to_string(s.size()) + " caracteres no total; peça um caminho mais específico)";
}

// ------------------------------------------------------------------ zip (deflate via stb)

uint32_t crc32(const std::string& d) {
    static uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        init = true;
    }
    uint32_t c = 0xffffffffu;
    for (unsigned char b : d) c = table[(c ^ b) & 0xff] ^ (c >> 8);
    return c ^ 0xffffffffu;
}

void put16(std::string& o, unsigned v) { o += (char)(v & 0xff); o += (char)((v >> 8) & 0xff); }
void put32(std::string& o, uint32_t v) { put16(o, v & 0xffff); put16(o, v >> 16); }

size_t writeZip(const std::string& dir, const std::string& outPath, int& files) {
    std::vector<std::string> paths;
    for (auto& e : fs::recursive_directory_iterator(dir)) {
        if (!e.is_regular_file()) continue;
        std::string rel = fs::relative(e.path(), dir).generic_string();
        bool hidden = rel[0] == '.' || rel.find("/.") != std::string::npos;
        if (!hidden) paths.push_back(rel);
    }
    std::sort(paths.begin(), paths.end(), [](const std::string& a, const std::string& b) {
        if (a == "project.json") return b != "project.json";
        if (b == "project.json") return false;
        return a < b;
    });
    std::string zip, central;
    for (auto& rel : paths) {
        std::string data;
        readTextFile(dir + "/" + rel, data);
        uint32_t crc = crc32(data);
        int zlen = 0;
        unsigned char* z = stbi_zlib_compress((unsigned char*)data.data(), (int)data.size(), &zlen, 8);
        std::string comp;
        unsigned method = 0;
        if (z && zlen > 6 && (size_t)(zlen - 6) < data.size()) { comp.assign((char*)z + 2, (size_t)zlen - 6); method = 8; }
        else comp = data;
        free(z);
        uint32_t offset = (uint32_t)zip.size();
        auto header = [&](std::string& o, bool centralDir) {
            put32(o, centralDir ? 0x02014b50 : 0x04034b50);
            if (centralDir) put16(o, 20);
            put16(o, 20); put16(o, 0x0800 /* nomes em UTF-8 */); put16(o, method);
            put16(o, 0); put16(o, 0x21);   // hora/data fixas (zip reproduzível)
            put32(o, crc); put32(o, (uint32_t)comp.size()); put32(o, (uint32_t)data.size());
            put16(o, (unsigned)rel.size()); put16(o, 0);
            if (centralDir) { put16(o, 0); put16(o, 0); put16(o, 0); put32(o, 0); put32(o, offset); }
            o += rel;
        };
        header(zip, false);
        zip += comp;
        header(central, true);
    }
    uint32_t cdOff = (uint32_t)zip.size();
    zip += central;
    put32(zip, 0x06054b50); put16(zip, 0); put16(zip, 0);
    put16(zip, (unsigned)paths.size()); put16(zip, (unsigned)paths.size());
    put32(zip, (uint32_t)central.size()); put32(zip, cdOff); put16(zip, 0);
    if (!writeTextFile(outPath, zip)) fail("não gravou " + outPath);
    files = (int)paths.size();
    return zip.size();
}

unsigned rd16(const std::string& d, size_t o) { return (unsigned char)d[o] | (unsigned char)d[o + 1] << 8; }
uint32_t rd32(const std::string& d, size_t o) { return rd16(d, o) | (uint32_t)rd16(d, o + 2) << 16; }

// Abre um .zip (feito pelo editor do tablet ou por este servidor) em dest. Lê o diretório central (o zip do Java
// usa descritor de dados: os tamanhos não estão no cabeçalho local). Retorna quantos arquivos saíram.
int extractZip(const std::string& zipPath, const std::string& dest) {
    std::string z;
    if (!readTextFile(zipPath, z) || z.size() < 22) fail("não leu o zip " + zipPath);
    size_t eocd = std::string::npos;
    for (size_t i = z.size() - 22 + 1; i-- > 0 && i + 65557 >= z.size();)
        if (rd32(z, i) == 0x06054b50) { eocd = i; break; }
    if (eocd == std::string::npos) fail("zip inválido (sem diretório central)");
    unsigned count = rd16(z, eocd + 10);
    size_t p = rd32(z, eocd + 16);
    fs::path root = fs::absolute(dest).lexically_normal();
    int files = 0;
    for (unsigned k = 0; k < count; ++k) {
        if (p + 46 > z.size() || rd32(z, p) != 0x02014b50) fail("zip inválido (entrada " + std::to_string(k) + ")");
        unsigned method = rd16(z, p + 10);
        uint32_t csize = rd32(z, p + 20), usize = rd32(z, p + 24), crc = rd32(z, p + 16);
        unsigned nlen = rd16(z, p + 28), elen = rd16(z, p + 30), clen = rd16(z, p + 32);
        uint32_t local = rd32(z, p + 42);
        std::string name = z.substr(p + 46, nlen);
        p += 46 + nlen + elen + clen;
        if (name.empty() || name.back() == '/') continue;
        fs::path out = (root / name).lexically_normal();
        std::string rel = out.lexically_relative(root).generic_string();
        if (rel.empty() || rel.rfind("..", 0) == 0) fail("entrada perigosa no zip: " + name);
        if (rel == ".claude.json") continue;   // controle do tablet
        if (local + 30 > z.size()) fail("zip inválido");
        size_t data = local + 30 + rd16(z, local + 26) + rd16(z, local + 28);
        if (data + csize > z.size()) fail("zip cortado: " + name);
        std::string bytes;
        if (method == 0) bytes = z.substr(data, csize);
        else if (method == 8) {
            int n = 0;
            char* d = stbi_zlib_decode_noheader_malloc(z.data() + data, (int)csize, &n);
            if (!d) fail("não descompactou " + name);
            bytes.assign(d, (size_t)n);
            free(d);
        } else fail("compressão não suportada em " + name);
        if (bytes.size() != usize || crc32(bytes) != crc) fail("arquivo corrompido no zip: " + name);
        makeDirs(out.parent_path().string());
        if (!writeTextFile(out.string(), bytes)) fail("não gravou " + rel);
        ++files;
    }
    return files;
}

// ------------------------------------------------------------------ desenho

std::string renderPng(World& w, const Camera2D& cam, int W, int H, const std::string& name) {
    DrawList dl;
    RenderOptions opt;
    buildSceneDrawList(w, cam, W, H, opt, dl);
    SoftRenderer sr;
    std::vector<uint8_t> px;
    sr.render(dl, W, H, px);
    makeDirs(g_root + "/.prints");
    std::string path = g_root + "/.prints/" + name + ".png";
    writePng(path, W, H, px.data());
    std::string bytes;
    readTextFile(path, bytes);
    return bytes;
}

#ifdef MG_MCP_GL
// Fases 3D: desenho de verdade com o renderer OpenGL ES 2.0 do jogo (Mesa sem tela: EGL + pbuffer).
const int kGlMaxW = 1600, kGlMaxH = 1000;
struct GlState {
    bool tried = false, ok = false;
    EGLDisplay dpy = EGL_NO_DISPLAY;
    std::unique_ptr<GLRenderer> r;
} g_gl;

bool glReady() {
    if (g_gl.tried) return g_gl.ok;
    g_gl.tried = true;
    auto getPlatformDisplay = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay dpy = getPlatformDisplay ? getPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr) : EGL_NO_DISPLAY;
    if (dpy == EGL_NO_DISPLAY) dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (dpy == EGL_NO_DISPLAY || !eglInitialize(dpy, nullptr, nullptr)) return false;
    const EGLint cfgAttr[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8,
                              EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 16, EGL_NONE};
    EGLConfig cfg;
    EGLint n = 0;
    eglBindAPI(EGL_OPENGL_ES_API);
    if (!eglChooseConfig(dpy, cfgAttr, &cfg, 1, &n) || n <= 0) return false;
    const EGLint pb[] = {EGL_WIDTH, kGlMaxW, EGL_HEIGHT, kGlMaxH, EGL_NONE};
    EGLSurface surf = eglCreatePbufferSurface(dpy, cfg, pb);
    const EGLint ctxAttr[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctxAttr);
    if (surf == EGL_NO_SURFACE || ctx == EGL_NO_CONTEXT || !eglMakeCurrent(dpy, surf, surf, ctx)) return false;
    g_gl.dpy = dpy;
    g_gl.r = std::make_unique<GLRenderer>();
    std::string err;
    if (!g_gl.r->init(err)) { std::fprintf(stderr, "mg_mcp: shaders: %s\n", err.c_str()); return false; }
    g_gl.ok = true;
    return true;
}

std::string render3DPng(const World& w, const View3D& v, int W, int H, const std::string& name) {
    W = std::min(W, kGlMaxW);
    H = std::min(H, kGlMaxH);
    DrawList3D dl;
    buildScene3D(w, v, dl);
    g_gl.r->releaseTextures();   // as imagens podem ter mudado desde o último print
    g_gl.r->render3D(dl, W, H);
    glFinish();
    std::vector<uint8_t> raw((size_t)W * H * 4), px(raw.size());
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, raw.data());
    for (int y = 0; y < H; ++y)
        std::copy(raw.begin() + (size_t)(H - 1 - y) * W * 4, raw.begin() + (size_t)(H - y) * W * 4, px.begin() + (size_t)y * W * 4);
    for (size_t i = 3; i < px.size(); i += 4) px[i] = 255;
    makeDirs(g_root + "/.prints");
    std::string path = g_root + "/.prints/" + name + ".png";
    writePng(path, W, H, px.data());
    std::string bytes;
    readTextFile(path, bytes);
    return bytes;
}
#endif

// Print do que o jogador vê agora (2D por software; 3D pelo OpenGL quando disponível).
std::string renderGameView(World& w, const std::string& name) {
#ifdef MG_MCP_GL
    if (w.is3d && glReady()) {
        View3D v = gameView3D(w, 960, 540);
        return render3DPng(w, v, 960, 540, name);
    }
#endif
    return renderPng(w, w.camera, 960, 540, name);
}

Json imageContent(const std::string& png) {
    Json c = Json::object();
    c["type"] = "image";
    c["data"] = base64(png);
    c["mimeType"] = "image/png";
    return c;
}

Json textContent(const std::string& t) {
    Json c = Json::object();
    c["type"] = "text";
    c["text"] = t;
    return c;
}

int playerIndex(World& w) {
    for (size_t i = 0; i < w.instances.size(); ++i)
        if (!w.instances[i].dead && w.types[(size_t)w.instances[i].type].isPlayer()) return (int)i;
    return -1;
}

void startWorld(Editor& ed, World& w, const std::string& sceneId) {
    std::string err;
    if (!w.init(ed.project(), ed.dir(), true, err)) fail("o jogo não iniciou: " + err);
    if (!sceneId.empty() && !w.loadScene(sceneId, err)) fail("a fase não carregou: " + err);
    w.setViewport(960, 540);
}

// ------------------------------------------------------------------ ferramentas

Json toolListar(const Json&) {
    Json out = Json::array();
    if (fs::exists(g_root))
        for (auto& e : fs::directory_iterator(g_root)) {
            if (!e.is_directory() || !fs::exists(e.path() / "project.json")) continue;
            std::string n = e.path().filename().string();
            if (n[0] == '.') continue;
            Json p;
            std::string err;
            Json row = Json::object();
            row["projeto"] = n;
            if (loadProject(e.path().string(), p, err)) {
                row["nome"] = p.getStr("name");
                row["fases"] = (int)p.get("scenes").size();
            }
            row["publicado"] = fs::exists(g_root + "/" + n + ".zip");
            out.push(row);
        }
    Json r = Json::object();
    r["pasta"] = g_root;
    r["projetos"] = out;
    return r;
}

Json summary(const Json& p) {
    Json r = Json::object();
    r["nome"] = p.getStr("name");
    r["faseInicial"] = p.get("settings").getStr("startScene");
    Json scenes = Json::array();
    for (auto& s : p.get("scenes").items()) {
        Json sc = Json::object();
        sc["id"] = s.getStr("id"); sc["nome"] = s.getStr("name");
        sc["colunas"] = s.getInt("cols"); sc["linhas"] = s.getInt("rows"); sc["tile"] = s.getInt("tileSize");
        if (s.getStr("projection") != "") sc["projecao"] = s.getStr("projection");
        Json layers = Json::array();
        for (auto& l : s.get("layers").items()) {
            Json lj = Json::object();
            lj["id"] = l.getStr("id"); lj["nome"] = l.getStr("name"); lj["tipo"] = l.getStr("kind");
            if (!l.getStr("tileset").empty()) lj["tileset"] = l.getStr("tileset");
            if (!l.getStr("sheet").empty()) lj["sheet"] = l.getStr("sheet");
            layers.push(lj);
        }
        sc["camadas"] = layers;
        std::map<std::string, int> count;
        for (auto& in : s.get("instances").items()) {
            const Json* t = findById(p.get("objectTypes"), in.getStr("type"));
            ++count[t ? t->getStr("name") : in.getStr("type")];
        }
        Json objs = Json::object();
        for (auto& kv : count) objs[kv.first] = kv.second;
        sc["objetos"] = objs;
        scenes.push(sc);
    }
    r["fases"] = scenes;
    Json types = Json::array();
    for (auto& t : p.get("objectTypes").items()) {
        Json tj = Json::object();
        tj["id"] = t.getStr("id"); tj["nome"] = t.getStr("name");
        Json bs = Json::array();
        for (auto& b : t.get("behaviors").items()) bs.push(b.getStr("type"));
        tj["comportamentos"] = bs;
        types.push(tj);
    }
    r["tiposDeObjeto"] = types;
    Json sheets = Json::array();
    for (auto& s : p.get("sheets").items()) {
        Json sj = Json::object();
        sj["id"] = s.getStr("id"); sj["nome"] = s.getStr("name"); sj["arquivo"] = s.getStr("file");
        sj["quadro"] = std::to_string(s.getInt("frameW")) + "x" + std::to_string(s.getInt("frameH"));
        sj["imagem"] = std::to_string(s.getInt("imgW")) + "x" + std::to_string(s.getInt("imgH"));
        sheets.push(sj);
    }
    r["sheets"] = sheets;
    for (auto k : {"animations", "sounds", "items", "quests", "dialogs", "events", "skills", "cutscenes", "scripts"})
        r[std::string("qtd_") + k] = (int)p.get(k).size();
    return r;
}

Json toolCriar(const Json& a) {
    std::string nome = a.getStr("nome");
    if (nome.empty()) fail("informe o nome");
    std::string pasta = a.getStr("pasta", slug(nome));
    std::string dir = projDir(pasta), err;
    if (fs::exists(dir)) fail("já existe um projeto em " + pasta);
    std::string tipo = a.getStr("tipo", "vazio");
    auto ed = std::make_unique<Editor>();
    ed->setViewport(960, 540, 1);
    std::string demo = std::string(MG_SOURCE_DIR) + "/android/editor/src/main/assets/demo";
    auto copyDemo = [&]() {
        for (auto sub : {"images", "sounds", "models"}) {
            makeDirs(dir + "/" + sub);
            if (fs::exists(demo + "/" + sub))
                for (auto& f : fs::directory_iterator(demo + "/" + sub))
                    fs::copy_file(f.path(), dir + "/" + sub + "/" + f.path().filename().string(), fs::copy_options::overwrite_existing);
        }
    };
    if (tipo == "exemplo") {
        makeDirs(dir);
        copyDemo();
        if (!ed->createDemo(dir, err)) fail(err);
        Json p = ed->project();
        p["name"] = nome;
        if (!ed->setProjectJson(p.dump(), err)) fail(err);
    } else if (tipo == "plataforma" || tipo == "visto_de_cima" || tipo == "3d" || tipo == "fps") {
        // Modelos prontos (os mesmos da tela inicial do app): 2D, 2,5D, 3D e tiro em primeira pessoa.
        std::string kind = tipo == "plataforma" ? "platform" : tipo == "visto_de_cima" ? "topdown" : tipo;
        makeDirs(dir);
        copyDemo();
        if (!ed->createTemplate(dir, kind, nome, err)) fail(err);
    } else {
        if (!ed->createProject(dir, nome, err)) fail(err);
        if (a.getBool("arte_de_exemplo")) copyDemo();
    }
    saveProj(*ed);
    g_open[pasta] = std::move(ed);
    Json r = Json::object();
    r["projeto"] = pasta;
    r["resumo"] = summary(g_open[pasta]->project());
    return r;
}

// Assistente: uma frase vira um jogo pronto (mesmo código do botão "✨ Descrever o jogo" do app).
Json toolAssistente(const Json& a) {
    std::string frase = a.getStr("frase");
    if (frase.empty()) fail("informe a frase (ex.: 'Quero uma fase em uma floresta com zumbis à noite')");
    std::string nome = a.getStr("nome", "Meu jogo");
    std::string pasta = a.getStr("pasta", slug(nome));
    std::string dir = projDir(pasta), err;
    if (fs::exists(dir)) fail("já existe um projeto em " + pasta);
    Json plan = assistantPlan(frase, a.getStr("estilo"));
    std::string assets = std::string(MG_SOURCE_DIR) + "/android/editor/src/main/assets";
    makeDirs(dir);
    for (auto sub : {"images", "sounds", "models"}) {
        makeDirs(dir + "/" + sub);
        std::string from = assets + "/demo/" + sub;
        if (fs::exists(from))
            for (auto& f : fs::directory_iterator(from))
                fs::copy_file(f.path(), dir + "/" + sub + "/" + f.path().filename().string(), fs::copy_options::overwrite_existing);
    }
    Json files = assistantFiles(plan);
    for (auto& f : files.items())
        fs::copy_file(assets + "/biblioteca/" + f.getStr("from"), dir + "/" + f.getStr("to"), fs::copy_options::overwrite_existing);
    if (!createAssistantProject(dir, plan, nome, err)) { fs::remove_all(dir); fail(err); }
    auto ed = std::make_unique<Editor>();
    ed->setViewport(960, 540, 1);
    if (!ed->openProject(dir, err)) fail(err);
    g_open[pasta] = std::move(ed);
    Json r = Json::object();
    r["projeto"] = pasta;
    r["entendi"] = plan.getStr("summary");
    r["plano"] = plan;
    r["resumo"] = summary(g_open[pasta]->project());
    return r;
}

Json toolResumo(const Json& a) { return summary(openProj(a.getStr("projeto")).project()); }

Json toolLer(const Json& a) {
    Editor& ed = openProj(a.getStr("projeto"));
    std::string err;
    Json lite = Json::parse(ed.projectLiteJson(), &err);
    lite.remove("__lite");
    for (auto& s : lite["scenes"].items()) s.remove("__src");
    Json* v = walk(lite, a.getStr("caminho"), false);
    if (!v) fail("caminho não encontrado: " + a.getStr("caminho"));
    return *v;
}

Json toolAlterar(const Json& a) {
    Editor& ed = openProj(a.getStr("projeto"));
    std::string err;
    Json lite = Json::parse(ed.projectLiteJson(), &err);
    const Json& ops = a.get("operacoes");
    if (!ops.isArray() || ops.size() == 0) fail("operacoes deve ser uma lista");
    Json log = Json::array();
    for (auto& op : ops.items()) {
        std::string kind = op.getStr("op", "definir"), path = op.getStr("caminho");
        const Json& val = op.get("valor");
        if (kind == "definir") {
            Json* t = walk(lite, path, true);
            if (!t) fail("caminho não encontrado: " + path);
            *t = val;
        } else if (kind == "mesclar") {
            Json* t = walk(lite, path, true);
            if (!t || !val.isObject()) fail("mesclar precisa de um caminho para objeto e um valor objeto: " + path);
            if (!t->isObject()) *t = Json::object();
            for (auto& m : val.members()) (*t)[m.first] = m.second;
        } else if (kind == "adicionar") {
            Json* t = walk(lite, path, true);
            if (!t) fail("caminho não encontrado: " + path);
            if (t->isNull()) *t = Json::array();
            if (!t->isArray()) fail("adicionar precisa de uma lista: " + path);
            Json item = val;
            // ids automáticos para itens de listas com id (tipos, sheets, animações, fases...)
            if (item.isObject() && !item.has("id") && (t->size() == 0 || (*t)[0].has("id"))) {
                std::string prefix = path.substr(path.find_last_of('/') + 1);
                if (prefix.size() > 1 && prefix.back() == 's') prefix.pop_back();
                item["id"] = makeId(lite, prefix.empty() ? "id" : prefix);
            }
            if (op.has("posicao")) {
                int pos = std::max(0, std::min((int)t->size(), op.getInt("posicao")));
                t->insert((size_t)pos, item);
            } else {
                t->push(item);
            }
            if (item.isObject() && item.has("id")) log.push("adicionado " + path + " id=" + item.getStr("id"));
        } else if (kind == "remover") {
            std::string key;
            Json* parent = nullptr;
            Json* t = walk(lite, path, false, &key, &parent);
            if (!t || !parent) fail("caminho não encontrado: " + path);
            if (parent->isObject()) parent->remove(key);
            else for (size_t i = 0; i < parent->size(); ++i) if (&(*parent)[i] == t) { parent->erase(i); break; }
        } else {
            fail("op desconhecida: " + kind + " (use definir, mesclar, adicionar ou remover)");
        }
    }
    applyProject(ed, lite);
    Json r = Json::object();
    r["ok"] = true;
    if (log.size()) r["log"] = log;
    return r;
}

// Caracteres para mostrar tiles no mapa em texto.
const std::string kGlyphs = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ#$%&*+=?@^~<>";

Json toolVerMapa(const Json& a) {
    Editor& ed = openProj(a.getStr("projeto"));
    const Json& p = ed.project();
    const Json& s = findScene(p, a.getStr("fase"));
    int li = layerIndex(s, a.get("camada"), "tiles");
    const Json& l = s.get("layers")[(size_t)li];
    if (l.getStr("kind") != "tiles") fail("a camada " + l.getStr("name") + " não é de tiles");
    int cols = s.getInt("cols"), rows = s.getInt("rows");
    int x0 = std::max(0, a.getInt("x")), y0 = std::max(0, a.getInt("y"));
    int w = std::min(cols - x0, a.getInt("largura", 200)), h = std::min(rows - y0, a.getInt("altura", 100));
    const Json& tiles = l.get("tiles");
    std::map<int, char> legend;
    Json linhas = Json::array();
    for (int r = y0; r < y0 + h; ++r) {
        std::string line;
        for (int c = x0; c < x0 + w; ++c) {
            int t = tiles[(size_t)(r * cols + c)].integer(-1);
            if (t < 0) { line += '.'; continue; }
            auto it = legend.find(t);
            if (it == legend.end()) {
                char g = legend.size() < kGlyphs.size() ? kGlyphs[legend.size()] : '!';
                it = legend.emplace(t, g).first;
            }
            line += it->second;
        }
        linhas.push(line);
    }
    Json leg = Json::object();
    leg["."] = -1;
    for (auto& kv : legend) leg[std::string(1, kv.second)] = kv.first;
    Json r = Json::object();
    r["fase"] = s.getStr("name"); r["camada"] = l.getStr("name");
    r["colunas"] = cols; r["linhas_total"] = rows; r["x"] = x0; r["y"] = y0;
    r["legenda"] = leg;
    r["linhas"] = linhas;
    return r;
}

Json toolPintar(const Json& a) {
    Editor& ed = openProj(a.getStr("projeto"));
    Json p = ed.project();
    int si = sceneIndex(p, a.getStr("fase"));
    Json& s = p["scenes"][(size_t)si];
    int li = layerIndex(s, a.get("camada"), "tiles");
    Json& l = s["layers"][(size_t)li];
    if (l.getStr("kind") != "tiles") fail("a camada " + l.getStr("name") + " não é de tiles");
    int cols = s.getInt("cols"), rows = s.getInt("rows");
    Json& tiles = l["tiles"];
    int changed = 0;
    auto set = [&](int c, int r, int t) {
        if (c < 0 || r < 0 || c >= cols || r >= rows) return;
        Json& cell = tiles[(size_t)(r * cols + c)];
        if (cell.integer(-1) != t) { cell = t; ++changed; }
    };
    if (a.get("linhas").isArray()) {
        std::map<std::string, int> legend;
        legend["."] = -1;
        for (auto& m : a.get("legenda").members()) legend[m.first] = m.second.integer(-1);
        int x0 = a.getInt("x"), y0 = a.getInt("y");
        for (size_t r = 0; r < a.get("linhas").size(); ++r) {
            const std::string& line = a.get("linhas")[r].str();
            int c = 0;
            for (size_t i = 0; i < line.size();) {
                // um "caractere" UTF-8 inteiro
                size_t n = 1;
                unsigned char ch = (unsigned char)line[i];
                if (ch >= 0xF0) n = 4; else if (ch >= 0xE0) n = 3; else if (ch >= 0xC0) n = 2;
                std::string g = line.substr(i, n);
                i += n;
                auto it = legend.find(g);
                if (it != legend.end()) set(x0 + c, y0 + (int)r, it->second);
                ++c;   // caractere fora da legenda (ex.: espaço) = não mexe
            }
        }
    }
    for (auto& rc : a.get("retangulos").items()) {
        int x = rc.getInt("x"), y = rc.getInt("y"), w = rc.getInt("largura", 1), h = rc.getInt("altura", 1), t = rc.getInt("tile", -1);
        for (int r = y; r < y + h; ++r) for (int c = x; c < x + w; ++c) set(c, r, t);
    }
    applyProject(ed, p);
    Json r = Json::object();
    r["tilesAlterados"] = changed;
    r["camada"] = l.getStr("name");
    return r;
}

Json toolColocar(const Json& a) {
    Editor& ed = openProj(a.getStr("projeto"));
    Json p = ed.project();
    int si = sceneIndex(p, a.getStr("fase"));
    Json& s = p["scenes"][(size_t)si];
    float ts = (float)s.getInt("tileSize", 32);
    Json uids = Json::array();
    for (auto& o : a.get("objetos").items()) {
        std::string type = typeId(p, o.getStr("tipo"));
        int li = layerIndex(s, o.get("camada"), "objects");
        Json in = Json::object();
        int uid = s.getInt("nextUid", 1);
        s["nextUid"] = uid + 1;
        in["uid"] = uid;
        in["type"] = type;
        in["layer"] = s["layers"][(size_t)li].getStr("id");
        // coluna/linha = célula da grade (o objeto fica com os pés na base da célula, centralizado)
        double x = o.has("coluna") ? (o.getNum("coluna") + 0.5) * ts : o.getNum("x");
        double y = o.has("linha") ? (o.getNum("linha") + 1.0) * ts : o.getNum("y");
        in["x"] = x; in["y"] = y;
        in["z"] = o.getNum("z");
        in["flip"] = o.getBool("flip");
        if (o.has("giro")) in["yaw"] = o.getNum("giro");
        in["vars"] = o.get("vars").isObject() ? o.get("vars") : Json::object();
        s["instances"].push(in);
        uids.push(uid);
    }
    applyProject(ed, p);
    Json r = Json::object();
    r["uids"] = uids;
    return r;
}

Json toolRemoverObjetos(const Json& a) {
    Editor& ed = openProj(a.getStr("projeto"));
    Json p = ed.project();
    int si = sceneIndex(p, a.getStr("fase"));
    Json& list = p["scenes"][(size_t)si]["instances"];
    std::string type = a.has("tipo") ? typeId(p, a.getStr("tipo")) : "";
    int removed = 0;
    for (size_t i = list.size(); i-- > 0;) {
        bool hit = !type.empty() && list[i].getStr("type") == type;
        for (auto& u : a.get("uids").items()) if (u.integer() == list[i].getInt("uid")) hit = true;
        if (hit) { list.erase(i); ++removed; }
    }
    applyProject(ed, p);
    Json r = Json::object();
    r["removidos"] = removed;
    return r;
}

std::string readSource(const Json& a, const std::string& what) {
    std::string data;
    if (a.has("base64")) data = unbase64(a.getStr("base64"));
    else if (a.has("origem")) {
        if (!readTextFile(a.getStr("origem"), data)) fail("não leu " + a.getStr("origem"));
    } else fail("informe origem (caminho de arquivo) ou base64 do " + what);
    if (data.empty()) fail(what + " vazio");
    return data;
}

std::string safeFileName(std::string n) {
    n = n.substr(n.find_last_of("/\\") + 1);
    if (n.empty() || n[0] == '.') fail("nome de arquivo inválido");
    return n;
}

Json toolImportarImagem(const Json& a) {
    Editor& ed = openProj(a.getStr("projeto"));
    std::string data = readSource(a, "imagem");
    std::string file = safeFileName(a.getStr("arquivo", a.has("origem") ? a.getStr("origem") : a.getStr("nome", "imagem") + ".png"));
    makeDirs(ed.dir() + "/images");
    std::string dest = ed.dir() + "/images/" + file;
    if (!writeTextFile(dest, data)) fail("não gravou a imagem");
    Image img;
    if (!loadImage(dest, img)) { fs::remove(dest); fail("o arquivo não é uma imagem PNG/JPG/BMP válida"); }
    Json p = ed.project();
    std::string rel = "images/" + file;
    Json* sh = nullptr;
    for (auto& s : p["sheets"].items()) if (s.getStr("file") == rel) sh = &s;
    if (!sh) {
        Json s = Json::object();
        s["id"] = makeId(p, "sheet");
        s["file"] = rel;
        p["sheets"].push(s);
        sh = &p["sheets"][p["sheets"].size() - 1];
    }
    (*sh)["name"] = a.getStr("nome", file.substr(0, file.find_last_of('.')));
    (*sh)["imgW"] = img.w;
    (*sh)["imgH"] = img.h;
    int fw = a.getInt("largura_quadro"), fh = a.getInt("altura_quadro");
    if (fw <= 0 || fh <= 0) {
        SheetGuess g = guessSheetGrid(img);
        if (fw <= 0) fw = g.ok ? g.frameW : img.w;
        if (fh <= 0) fh = g.ok ? g.frameH : img.h;
    }
    (*sh)["frameW"] = fw;
    (*sh)["frameH"] = fh;
    std::string id = sh->getStr("id");
    applyProject(ed, p);
    Json r = Json::object();
    r["sheet"] = id;
    r["arquivo"] = rel;
    r["imagem"] = std::to_string(img.w) + "x" + std::to_string(img.h);
    r["quadro"] = std::to_string(fw) + "x" + std::to_string(fh);
    r["quadros"] = (img.w / std::max(1, fw)) * (img.h / std::max(1, fh));
    return r;
}

Json toolImportarSom(const Json& a) {
    Editor& ed = openProj(a.getStr("projeto"));
    std::string data = readSource(a, "som");
    std::string file = safeFileName(a.getStr("arquivo", a.has("origem") ? a.getStr("origem") : a.getStr("nome", "som") + ".wav"));
    makeDirs(ed.dir() + "/sounds");
    if (!writeTextFile(ed.dir() + "/sounds/" + file, data)) fail("não gravou o som");
    Json p = ed.project();
    std::string rel = "sounds/" + file, id;
    for (auto& s : p["sounds"].items()) if (s.getStr("file") == rel) id = s.getStr("id");
    if (id.empty()) {
        Json s = Json::object();
        id = makeId(p, "sound");
        s["id"] = id; s["file"] = rel;
        s["name"] = a.getStr("nome", file.substr(0, file.find_last_of('.')));
        p["sounds"].push(s);
    }
    applyProject(ed, p);
    Json r = Json::object();
    r["som"] = id;
    r["arquivo"] = rel;
    return r;
}

Json toolImportarModelo(const Json& a) {
    Editor& ed = openProj(a.getStr("projeto"));
    std::string data = readSource(a, "modelo");
    std::string file = safeFileName(a.getStr("arquivo", a.has("origem") ? a.getStr("origem") : a.getStr("nome", "modelo") + ".glb"));
    std::string ext = file.substr(file.find_last_of('.') + 1);
    if (ext != "glb" && ext != "obj" && ext != "mtl" && ext != "png" && ext != "jpg")
        fail("modelo: use .glb (ou .obj com .mtl e texturas)");
    makeDirs(ed.dir() + "/models");
    if (!writeTextFile(ed.dir() + "/models/" + file, data)) fail("não gravou o modelo");
    Json r = Json::object();
    r["arquivo"] = "models/" + file;
    if (ext == "mtl" || ext == "png" || ext == "jpg") return r;   // complementos do .obj
    Json p = ed.project();
    std::string rel = "models/" + file, id;
    for (auto& m : p["models"].items()) if (m.getStr("file") == rel) id = m.getStr("id");
    if (id.empty()) {
        Json m = Json::object();
        id = makeId(p, "model");
        m["id"] = id;
        m["file"] = rel;
        m["name"] = a.getStr("nome", file.substr(0, file.find_last_of('.')));
        p["models"].push(m);
    }
    applyProject(ed, p);
    r["modelo"] = id;
    return r;
}


// Estúdio de Criação: pedido em texto -> ficha -> modelo 3D com esqueleto e animações -> spritesheet -> projeto.
std::string readAll(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

Json toolEstudio(const Json& a, Json& content) {
    const std::string acao = a.getStr("acao", "plano");
    std::string err;
    if (acao == "catalogo") return studioCatalog();
    if (acao == "provedores") { Json r = Json::object(); r["provedores"] = studioProviders(); return r; }
    if (acao == "plano") return studioPlan(a.getStr("texto"), a.getStr("modo", "3d"), a.getStr("estilo"), a.getInt("semente", -1));
    std::string proj = a.getStr("projeto");
    Editor* ed = proj.empty() ? nullptr : &openProj(proj);
    std::string work = ed ? ed->dir() + "/studio/.tmp" : (fs::temp_directory_path() / "mg_estudio").string();
    makeDirs(work);
    auto spec = [&]() {
        if (a.get("ficha").isObject()) return studioNormalize(a.get("ficha"));
        if (a.getStr("texto").empty()) fail("informe texto (pedido) ou ficha");
        return studioPlan(a.getStr("texto"), a.getStr("modo", "3d"), a.getStr("estilo"), a.getInt("semente", -1));
    };
    auto modelPath = [&]() {
        std::string m = a.getStr("modelo");
        if (m.empty()) fail("informe modelo (caminho do .glb no projeto)");
        if (m[0] != '/' && ed) m = ed->dir() + "/" + m;
        if (!fs::exists(m)) fail("modelo não encontrado: " + a.getStr("modelo"));
        return m;
    };
    if (acao == "gerar") {
        Json sp = spec();
        if (a.has("variar") && a.getBool("variar")) sp = studioVariant(sp);
        std::vector<uint8_t> glb;
        Json rep;
        if (!studioBuild(sp, glb, rep, err)) fail(err);
        static int serial = 0;
        std::string base = work + "/previa_" + std::to_string(++serial);
        writeTextFile(base + ".glb", std::string(glb.begin(), glb.end()));
        Image img;
        Json po = Json::object();
        po["largura"] = 384; po["altura"] = 384; po["estilo"] = sp.getStr("estilo"); po["giro"] = a.getNum("giro", 30);
        if (!a.getStr("animacao").empty()) { po["animacao"] = a.getStr("animacao"); po["tempo"] = a.getNum("tempo", 0.25); }
        if (studioRenderFrame(base + ".glb", po, img, err) && writePng(base + ".png", img.w, img.h, img.rgba.data()))
            content.push(imageContent(readAll(base + ".png")));
        Json r = Json::object();
        r["ficha"] = sp;
        r["relatorio"] = rep;
        r["modelo"] = base + ".glb";
        return r;
    }
    if (acao == "spritesheet") {
        Image img;
        Json meta;
        if (!studioBakeSheet(modelPath(), a, img, meta, err)) fail(err);
        std::string out = work + "/spritesheet.png";
        writePng(out, img.w, img.h, img.rgba.data());
        content.push(imageContent(readAll(out)));
        meta["imagem"] = out;
        return meta;
    }
    if (acao == "autorig") {
        std::vector<uint8_t> glb;
        Json rep;
        if (!studioAutoRig(modelPath(), a, glb, rep, err)) fail(err);
        std::string out = work + "/" + a.getStr("saida", "animado") + ".glb";
        writeTextFile(out, std::string(glb.begin(), glb.end()));
        clearModelCache();
        rep["modelo"] = out;
        Image img;
        Json po = Json::object();
        po["largura"] = 384; po["altura"] = 384; po["animacao"] = a.getStr("animacao", "Walk"); po["tempo"] = 0.25;
        if (studioRenderFrame(out, po, img, err) && writePng(work + "/autorig.png", img.w, img.h, img.rgba.data()))
            content.push(imageContent(readAll(work + "/autorig.png")));
        return rep;
    }
    if (acao == "exportar") {
        std::string fmt = a.getStr("formato", "gltf"), src = modelPath(), name = a.getStr("nome", "modelo");
        std::string dest = ed ? ed->dir() + "/exportado" : work;
        makeDirs(dest);
        Json r = Json::object();
        if (fmt == "obj") { if (!studioExportObj(src, dest, name, r, err)) fail(err); r["pasta"] = dest; return r; }
        std::string data = readAll(src);
        std::vector<uint8_t> glb(data.begin(), data.end());
        if (fmt == "gltf") {
            std::string txt;
            if (!studioGlbToGltf(glb, txt, err)) fail(err);
            writeTextFile(dest + "/" + name + ".gltf", txt);
            r["arquivo"] = dest + "/" + name + ".gltf";
        } else {
            writeTextFile(dest + "/" + name + ".glb", data);
            r["arquivo"] = dest + "/" + name + ".glb";
        }
        return r;
    }
    if (!ed) fail("informe projeto");
    if (acao == "historico") { Json r = Json::object(); r["versoes"] = studioHistory(ed->dir()); return r; }
    if (acao == "importar") {
        Json req = a;
        if (!req.get("ficha").isObject() && req.getStr("modelo").empty()) req["ficha"] = spec();
        Json p = ed->project();
        Json res;
        if (!studioImport(p, ed->dir(), req, res, err)) fail(err);
        applyProject(*ed, p);
        std::string sheetImg = ed->dir() + "/" + res.get("arquivos")[res.get("arquivos").size() - 1].str("");
        if (fs::exists(sheetImg)) content.push(imageContent(readAll(sheetImg)));
        return res;
    }
    fail("acao desconhecida: " + acao + " (plano, gerar, importar, autorig, spritesheet, exportar, historico, catalogo, provedores)");
}

Json toolCriarTipo(const Json& a) {
    Editor& ed = openProj(a.getStr("projeto"));
    Json p = ed.project();
    std::string sheet = a.getStr("sheet");
    if (!sheet.empty()) {
        bool ok = false;
        for (auto& s : p["sheets"].items())
            if (s.getStr("id") == sheet || s.getStr("name") == sheet) { sheet = s.getStr("id"); ok = true; break; }
        if (!ok) fail("sheet não encontrada: " + sheet);
    }
    std::string id = addPresetType(p, a.getStr("modelo", "decoration"), a.getStr("nome", "Objeto"), sheet, a.getInt("quadro"));
    if (id.empty()) fail("modelo desconhecido: " + a.getStr("modelo"));
    applyProject(ed, p);
    Json r = Json::object();
    r["tipo"] = id;
    const Json* t = findById(ed.project().get("objectTypes"), id);
    if (t) r["definicao"] = *t;
    return r;
}

Json toolCatalogo(const Json& a) {
    const Json& c = catalog();
    std::string g = a.getStr("grupo");
    if (g.empty()) {
        Json r = Json::object();
        for (auto& m : c.members()) {
            Json names = Json::array();
            if (m.second.isArray())
                for (auto& e : m.second.items()) if (e.getStr("status", "pronto") == "pronto") names.push(e.getStr("type"));
            r[m.first] = names;
        }
        return r;
    }
    const Json& grp = c.get(g);
    if (grp.isNull()) fail("grupo desconhecido: " + g);
    std::string t = a.getStr("tipo");
    if (t.empty()) return grp;
    for (auto& e : grp.items()) if (e.getStr("type") == t) return e;
    fail("não achei " + t + " em " + g);
}

// Blueprint: blocos ligados (programação visual). Mesmo formato que o editor do tablet grava.
Json toolBlueprint(const Json& a) {
    const std::string acao = a.getStr("acao", "listar");
    if (acao == "blocos") {
        Json r = Json::array();
        const std::string cat = a.getStr("categoria");
        if (cat.empty()) {
            for (auto& c : blueprintCategories().items()) {
                int n = 0;
                for (auto& d : blueprintNodes().items()) if (d.getStr("category") == c.getStr("id")) ++n;
                Json e = Json::object();
                e["categoria"] = c.getStr("id"); e["nome"] = c.getStr("label"); e["blocos"] = n;
                r.push(e);
            }
            return r;
        }
        for (auto& d : blueprintNodes().items()) {
            if (d.getStr("category") != cat) continue;
            Json e = Json::object();
            e["type"] = d.getStr("type"); e["label"] = d.getStr("label");
            Json ps = Json::object();
            for (auto& p : d.get("params").items()) ps[p.getStr("name")] = p.get("default");
            e["params"] = ps;
            auto pinsOf = [](const Json& l) {
                std::string s;
                for (auto& p : l.items()) s += (s.empty() ? "" : ", ") + p.getStr("name") + ":" + p.getStr("type");
                return s;
            };
            e["entradas"] = pinsOf(d.get("inputs"));
            e["saidas"] = pinsOf(d.get("outputs"));
            r.push(e);
        }
        return r;
    }
    Editor& ed = openProj(a.getStr("projeto"));
    std::string err;
    Json lite = Json::parse(ed.projectLiteJson(), &err);
    if (!lite.get("blueprints").isArray()) lite["blueprints"] = Json::array();
    Json& list = lite["blueprints"];
    Json r = Json::object();
    auto problems = [&](const Json& bp) {
        Json pr = validateBlueprint(lite, bp);
        Json out = Json::array();
        for (auto& e : pr.items()) out.push(e.getStr("level") + (e.getStr("node").empty() ? "" : " [" + e.getStr("node") + "]") + ": " + e.getStr("message"));
        return out;
    };
    if (acao == "listar") {
        Json l = Json::array();
        for (auto& b : list.items()) {
            Json e = Json::object();
            e["id"] = b.getStr("id"); e["nome"] = b.getStr("name");
            e["blocos"] = (int)b.get("nodes").size(); e["ligacoes"] = (int)b.get("links").size();
            e["problemas"] = problems(b);
            l.push(e);
        }
        r["blueprints"] = l;
        Json ex = Json::array();
        Json exs = blueprintExamples(lite);
        for (auto& e : exs.items()) ex.push(e.getStr("id") + ": " + e.getStr("help"));
        r["exemplos"] = ex;
        return r;
    }
    if (acao == "ver") {
        for (auto& b : list.items()) if (b.getStr("id") == a.getStr("id")) return b;
        fail("blueprint não encontrado: " + a.getStr("id"));
    }
    Json saved;
    if (acao == "salvar" || acao == "exemplo") {
        Json bp;
        if (acao == "exemplo") {
            Json exs = blueprintExamples(lite);
            for (auto& e : exs.items()) if (e.getStr("id") == a.getStr("exemplo")) bp = e.get("blueprint");
            if (!bp.isObject()) fail("exemplo não encontrado: " + a.getStr("exemplo") + " (use acao=listar)");
            bp["id"] = makeId(lite, "bp");
        } else {
            bp = a.get("blueprint");
            if (!bp.isObject()) fail("blueprint deve ser um objeto {name, nodes, links}");
            if (bp.getStr("id").empty()) bp["id"] = makeId(lite, "bp");
            if (!bp.has("enabled")) bp["enabled"] = true;
            if (!bp.has("scene")) bp["scene"] = "";
            if (!bp.get("links").isArray()) bp["links"] = Json::array();
            // Padrões dos parâmetros e posições automáticas.
            int i = 0;
            for (auto& n : bp["nodes"].items()) {
                if (!n.has("x")) { n["x"] = 40 + (i % 4) * 260; n["y"] = 40 + (i / 4) * 200; }
                if (!n.get("params").isObject()) n["params"] = Json::object();
                if (const Json* d = blueprintNodeDef(n.getStr("type")))
                    for (auto& p : d->get("params").items())
                        if (!n["params"].has(p.getStr("name"))) n["params"][p.getStr("name")] = p.get("default");
                ++i;
            }
        }
        bool replaced = false;
        for (auto& b : list.items()) if (b.getStr("id") == bp.getStr("id")) { b = bp; replaced = true; }
        if (!replaced) list.push(bp);
        saved = bp;
    } else if (acao == "consertar") {
        bool found = false;
        for (auto& b : list.items())
            if (b.getStr("id") == a.getStr("id")) {
                Json fixes;
                b = repairBlueprint(lite, b, fixes);
                r["consertos"] = fixes;
                saved = b;
                found = true;
            }
        if (!found) fail("blueprint não encontrado: " + a.getStr("id"));
    } else if (acao == "apagar") {
        bool found = false;
        for (size_t i = 0; i < list.size(); ++i)
            if (list[i].getStr("id") == a.getStr("id")) { list.erase(i); found = true; break; }
        if (!found) fail("blueprint não encontrado: " + a.getStr("id"));
    } else {
        fail("acao desconhecida: " + acao + " (blocos, listar, ver, salvar, exemplo, consertar, apagar)");
    }
    applyProject(ed, lite);
    r["ok"] = true;
    if (saved.isObject()) {
        r["id"] = saved.getStr("id");
        r["problemas"] = problems(saved);
    }
    return r;
}

Json toolValidar(const Json& a) {
    Editor& ed = openProj(a.getStr("projeto"));
    const Json& p = ed.project();
    Json problems = Json::array();
    auto missing = [&](const std::string& rel, const std::string& who) {
        if (!rel.empty() && rel.rfind("builtin:", 0) != 0 && !fs::exists(ed.dir() + "/" + rel)) problems.push(who + ": arquivo faltando " + rel);
    };
    for (auto& s : p.get("sheets").items()) missing(s.getStr("file"), "sheet " + s.getStr("name"));
    for (auto& s : p.get("sounds").items()) missing(s.getStr("file"), "som " + s.getStr("name"));
    for (auto& s : p.get("models").items()) missing(s.getStr("file"), "modelo " + s.getStr("name"));
    for (auto& t : p.get("objectTypes").items())
        if (!t.getStr("sheet").empty() && !findById(p.get("sheets"), t.getStr("sheet")))
            problems.push("tipo " + t.getStr("name") + ": sheet inexistente " + t.getStr("sheet"));
    for (auto& s : p.get("scenes").items())
        for (auto& l : s.get("layers").items()) {
            if (l.getStr("kind") != "tiles") continue;
            bool painted = false;
            for (auto& t : l.get("tiles").items()) if (t.integer(-1) >= 0) { painted = true; break; }
            const std::string ts = l.getStr("tileset");
            if (painted && ts.empty()) problems.push("fase " + s.getStr("name") + ", camada " + l.getStr("name") + ": tem tiles mas não tem tileset");
            else if (!ts.empty() && !findById(p.get("sheets"), ts))
                problems.push("fase " + s.getStr("name") + ", camada " + l.getStr("name") + ": tileset inexistente " + ts);
        }
    {
        Json bpp = validateBlueprints(p);
        for (auto& e : bpp.items())
            if (e.getStr("level") == "erro") problems.push("blueprint " + e.getStr("name") + ": " + e.getStr("message"));
    }
    Json scenes = Json::array();
    for (auto& s : p.get("scenes").items()) {
        World w;
        std::string err;
        Json sj = Json::object();
        sj["fase"] = s.getStr("name");
        if (!w.init(p, ed.dir(), true, err) || !w.loadScene(s.getStr("id"), err)) {
            problems.push("fase " + s.getStr("name") + ": " + err);
            continue;
        }
        for (auto& in : s.get("instances").items())
            if (!findById(p.get("objectTypes"), in.getStr("type")))
                problems.push("fase " + s.getStr("name") + ": objeto uid " + std::to_string(in.getInt("uid")) + " com tipo inexistente");
        for (int i = 0; i < 60; ++i) w.update(1.f / 60);
        sj["heroi"] = playerIndex(w) >= 0;
        sj["objetos"] = (int)w.instances.size();
        if (!w.messages.empty()) sj["mensagens"] = w.messages.back().text;
        scenes.push(sj);
    }
    Json r = Json::object();
    r["ok"] = problems.size() == 0;
    r["problemas"] = problems;
    r["fases"] = scenes;
    return r;
}

Json stateReport(World& w, int heroUid) {
    Json r = Json::object();
    r["fase"] = w.sceneName;
    Instance* h = heroUid >= 0 ? w.findInstance(heroUid) : nullptr;
    if (!h) { int pi = playerIndex(w); if (pi >= 0) h = &w.instances[(size_t)pi]; }
    if (h) {
        Json hj = Json::object();
        hj["x"] = std::round(h->x); hj["y"] = std::round(h->y); hj["vida"] = h->hp; hj["vidaMax"] = h->maxHp;
        // Armas (FPS): na mão, pente e reserva de cada uma (-1 = sem fim).
        const TypeRT& ht = w.types[(size_t)h->type];
        if (!ht.weapons.empty() && h->wMag.size() == ht.weapons.size()) {
            Json ws = Json::array();
            for (size_t k = 0; k < ht.weapons.size(); ++k) {
                Json wj = Json::object();
                wj["nome"] = ht.weapons[k].name;
                wj["pente"] = ht.weapons[k].magazine > 0 ? h->wMag[k] : -1;
                wj["reserva"] = h->wReserve[k];
                wj["tem"] = h->wOwned[k] != 0;
                wj["naMao"] = (int)k == h->weapon;
                ws.push(wj);
            }
            hj["armas"] = ws;
        }
        r["heroi"] = hj;
    } else {
        r["heroi"] = nullptr;
    }
    Json items = Json::object(), globals = Json::object(), quests = Json::object();
    for (auto& kv : w.state.items) if (kv.second) items[kv.first] = kv.second;
    for (auto& kv : w.state.globals) globals[kv.first] = kv.second;
    for (auto& kv : w.state.quests) quests[kv.first] = kv.second;
    r["itens"] = items; r["variaveis"] = globals; r["missoes"] = quests;
    if (w.rpg.enabled) { r["nivel"] = w.state.level; r["exp"] = w.state.exp; }
    r["fimDeJogo"] = w.ended;
    if (w.dialog.active) r["dialogo"] = w.dialogText();
    return r;
}

Json toolTestar(const Json& a, Json& content) {
    Editor& ed = openProj(a.getStr("projeto"));
    const Json& s = findScene(ed.project(), a.getStr("fase"));
    World w;
    startWorld(ed, w, s.getStr("id"));
    float secs = std::min(900.f, (float)a.getNum("segundos", 10));
    int frames = (int)(secs * 60);
    bool autoDialog = a.getBool("avancar_dialogos", true);
    bool autopilot = a.getBool("piloto_automatico");
    std::vector<int> shots;
    for (auto& t : a.get("prints").items()) shots.push_back((int)(t.num() * 60));
    int pi = playerIndex(w);
    int heroUid = pi >= 0 ? w.instances[(size_t)pi].uid : -1;
    float startX = pi >= 0 ? w.instances[(size_t)pi].x : 0, maxX = startX, minX = startX;
    Json events = Json::array();
    std::string lastScene = w.sceneId, lastMsg;
    int deaths = 0, dialogs = 0;
    float minHpSeen = 1e9f;
    std::map<std::string, int> soundsPlayed;
    bool heroAlive = pi >= 0;
    for (int f = 0; f < frames; ++f) {
        float t = f / 60.f;
        bool in[In_Count] = {};
        for (auto& step : a.get("roteiro").items()) {
            if (t < step.getNum("de") || t >= step.getNum("ate", 1e9)) continue;
            for (auto& b : step.get("botoes").items()) {
                int id = inputFromName(b.str());
                if (id >= 0) in[id] = true;
            }
            // Primeira pessoa: "girar" (graus/s para a direita) e "olhar_cima" (graus/s) giram a câmera como o arrasto.
            float gy = (float)step.getNum("girar", 0), gl = (float)step.getNum("olhar_cima", 0);
            if (gy != 0 || gl != 0) {
                float sens = w.cam3d.sensitivity > 0 ? w.cam3d.sensitivity : 1;
                w.lookBy(gy / 60.f / (180.f * sens), -gl / 60.f / (120.f * sens));
            }
        }
        for (auto& tp : a.get("teleportes").items()) {
            if ((int)std::lround(tp.getNum("t") * 60) != f) continue;
            Instance* h = heroUid >= 0 ? w.findInstance(heroUid) : nullptr;
            if (h) {
                float ts = (float)w.tileSize;
                h->x = (float)tp.getNum("x") * ts;
                h->y = (float)tp.getNum("y") * ts;
                h->vx = h->vy = 0;
                events.push("t=" + std::to_string((int)t) + "s teleporte para (" + Json(tp.getNum("x")).dump() + ", " +
                            Json(tp.getNum("y")).dump() + ")");
            }
        }
        if (autopilot) {
            // Piloto automático (plataforma): anda para a direita, pula buraco, parede e inimigo, ataca quem estiver perto.
            Instance* h = heroUid >= 0 ? w.findInstance(heroUid) : nullptr;
            if (h) {
                float ts = (float)w.tileSize;
                int row = (int)std::floor((h->y + 2) / ts);
                int ahead = (int)std::floor((h->x + ts * 0.9f) / ts), ahead2 = (int)std::floor((h->x + ts * 1.6f) / ts);
                int wallRow = (int)std::floor((h->y - ts * 0.5f) / ts);
                bool gap = !w.tileSolidAt(ahead, row, nullptr) && !w.tileSolidAt(ahead2, row, nullptr);
                bool wall = w.tileSolidAt(ahead, wallRow, nullptr) || h->hitWall;
                bool enemyNear = false, enemyAhead = false;
                for (auto& e : w.instances) {
                    if (e.dead || !w.types[(size_t)e.type].ai) continue;
                    float dx = e.x - h->x, dy = std::fabs(e.y - h->y);
                    if (dy < ts * 1.5f && std::fabs(dx) < ts * 1.3f) enemyNear = true;
                    if (dy < ts * 1.5f && dx > 0 && dx < ts * 2.5f) enemyAhead = true;
                }
                in[In_Right] = true;
                in[In_Attack] = enemyNear && (f % 10) < 2;
                bool wantJump = gap || wall || enemyAhead;
                in[In_Jump] = wantJump && (h->onGround || h->vy < 0);
            }
        }
        for (int i = 0; i < In_Count; ++i) w.setInput(i, in[i]);
        if (w.levelUp.active) {   // menu de subir de nível: escolhe a carta pedida (ou a 1ª)
            int pick = 0;
            const Json& pref = a.get("preferir");
            for (size_t k = 0; k < w.levelUp.options.size() && pref.isArray(); ++k)
                for (auto& pid : pref.items())
                    if (w.levelUp.options[k].id == pid.str("")) { pick = (int)k; break; }
            std::string nm = w.levelUp.options.empty() ? "" : w.levelUp.options[(size_t)pick].name;
            int lvl = w.levelUp.options.empty() ? 0 : w.levelUp.options[(size_t)pick].level;
            w.chooseLevelUp(pick);
            events.push("t=" + std::to_string((int)t) + "s nível " + std::to_string(w.state.level) + ": escolheu " + nm +
                        " (nv " + std::to_string(lvl) + ")");
        }
        if (w.dialog.active && autoDialog) {
            ++dialogs;
            if (w.dialogChoiceTexts().empty()) w.dialogAdvance(-1);
            else w.dialogAdvance(0);
        }
        w.update(1.f / 60);
        for (auto& sc : w.soundQueue) ++soundsPlayed[sc.path.substr(sc.path.find_last_of('/') + 1)];
        w.soundQueue.clear();
        if (w.sceneId != lastScene) {
            events.push("t=" + std::to_string((int)t) + "s trocou para a fase " + w.sceneName);
            lastScene = w.sceneId;
            int npi = playerIndex(w);
            heroUid = npi >= 0 ? w.instances[(size_t)npi].uid : -1;
        }
        if (!w.messages.empty() && w.messages.back().text != lastMsg) {
            lastMsg = w.messages.back().text;
            events.push("t=" + std::to_string((int)t) + "s mensagem: " + lastMsg);
        }
        Instance* h = heroUid >= 0 ? w.findInstance(heroUid) : nullptr;
        if (h && a.getBool("vida_infinita")) { minHpSeen = std::min(minHpSeen, h->hp); h->hp = w.effectiveMaxHp(*h); }
        if (h) { maxX = std::max(maxX, h->x); minX = std::min(minX, h->x); heroAlive = true; }
        else if (heroAlive) {
            ++deaths;
            heroAlive = false;
            events.push("t=" + std::to_string((int)t) + "s o herói sumiu (morreu ou caiu)");
            int npi = playerIndex(w);
            if (npi >= 0) heroUid = w.instances[(size_t)npi].uid;
        }
        if (w.ended) { events.push("t=" + std::to_string((int)t) + "s fim de jogo"); break; }
        if (std::find(shots.begin(), shots.end(), f) != shots.end())
            content.push(imageContent(renderGameView(w, "teste_" + std::to_string(f))));
    }
    Json r = stateReport(w, heroUid);
    r["segundosJogados"] = secs;
    r["andouParaDireita"] = std::round(maxX - startX);
    r["andouParaEsquerda"] = std::round(startX - minX);
    r["mortes"] = deaths;
    if (a.getBool("vida_infinita") && minHpSeen < 1e9f) r["vidaMinima"] = std::round(minHpSeen);
    r["dialogosAvancados"] = dialogs;
    if (w.kills > 0 || w.hordeTime > 0) {
        r["abates"] = w.kills;
        r["tempoDeHorda"] = std::floor(w.hordeTime);
        int alive = 0;
        for (auto& in : w.instances) if (!in.dead && in.type >= 0 && w.types[(size_t)in.type].ai) ++alive;
        r["inimigosVivos"] = alive;
        Json chefes = Json::array();
        for (auto& in : w.instances) {
            if (in.dead || in.type < 0) continue;
            const auto& ty = w.types[(size_t)in.type];
            if (!ty.rpgEnemy || !ty.rpgE.boss) continue;
            Json c = Json::object();
            c["tipo"] = ty.name;
            c["x"] = std::round(in.x / w.tileSize * 10) / 10;
            c["y"] = std::round(in.y / w.tileSize * 10) / 10;
            c["vida"] = std::round(in.hp);
            c["vidaMax"] = std::round(in.maxHp);
            chefes.push(c);
        }
        r["chefesVivos"] = chefes;
    }
    {
        int ground = 0;
        for (auto& in : w.instances) if (!in.dead && in.vars.count("saque")) ++ground;
        if (ground > 0) r["saqueNoChao"] = ground;
    }
    if (w.rpg.enabled) {
        Json sk = Json::object();
        for (auto& kv : w.state.skillLv) sk[kv.first] = kv.second;
        r["poderes"] = sk;
        Json ps = Json::object();
        for (auto& kv : w.state.passiveLv) ps[kv.first] = kv.second;
        r["passivas"] = ps;
        Json sl = Json::array();
        for (auto& id : w.state.slots) sl.push(id);
        r["botoes"] = sl;
    }
    if (!soundsPlayed.empty()) {
        Json so = Json::object();
        for (auto& kv : soundsPlayed) so[kv.first] = kv.second;
        r["sons"] = so;
    }
    if (!w.music.empty()) r["musica"] = w.music.substr(w.music.find_last_of('/') + 1);
    r["eventos"] = events;
    if (a.getBool("print_final", true)) content.push(imageContent(renderGameView(w, "teste_final")));
    return r;
}

Json toolPrint(const Json& a, Json& content) {
    Editor& ed = openProj(a.getStr("projeto"));
    const Json& s = findScene(ed.project(), a.getStr("fase"));
    World w;
    startWorld(ed, w, s.getStr("id"));
    for (int i = 0; i < 3; ++i) w.update(1.f / 60);
    float ts = (float)s.getInt("tileSize", 32);
    if (w.is3d) {
#ifdef MG_MCP_GL
        if (!glReady()) fail("fase 3D: este servidor não conseguiu abrir o OpenGL (EGL/Mesa) para desenhar");
        Json r = Json::object();
        r["fase"] = s.getStr("name");
        if (a.getStr("modo", "fase") == "jogo") {
            content.push(imageContent(renderGameView(w, slug(s.getStr("name")) + "_jogo")));
            r["tamanho"] = "960x540";
            return r;
        }
        // Vista de cima inclinada: alvo no centro do recorte (tiles), giro e inclinação escolhidos.
        float cx = (float)(a.has("x") ? a.getNum("x") + a.getNum("largura", 0) / 2 : s.getInt("cols") / 2.0) * ts;
        float cy = (float)(a.has("y") ? a.getNum("y") + a.getNum("altura", 0) / 2 : s.getInt("rows") / 2.0) * ts;
        if (a.has("alvo_x")) cx = (float)a.getNum("alvo_x") * ts;
        if (a.has("alvo_y")) cy = (float)a.getNum("alvo_y") * ts;
        float span = (float)std::max(a.getNum("largura", s.getInt("cols")), a.getNum("altura", s.getInt("rows"))) * ts;
        float dist = a.has("distancia") ? (float)a.getNum("distancia") * ts : span * 0.95f;
        int W = 1280, H = 800;
        if (!a.getBool("neblina", true)) w.light3d.fogEnd = 0;
        View3D v = makeView3D(World::to3D(cx, cy, (float)a.getNum("alvo_z", 0) * ts), (float)a.getNum("giro", w.cam3d.yaw), (float)a.getNum("inclinacao", 55), dist,
                              (float)a.getNum("fov", 50), W, H);
        content.push(imageContent(render3DPng(w, v, W, H, slug(s.getStr("name")))));
        r["tamanho"] = std::to_string(W) + "x" + std::to_string(H);
        return r;
#else
        fail("fase 3D: este servidor foi compilado sem OpenGL (instale libgles-dev e libegl-dev e recompile)");
#endif
    }
    float worldW = s.getInt("cols") * ts, worldH = s.getInt("rows") * ts;
    Camera2D cam;
    int W, H;
    if (a.getStr("modo", "fase") == "jogo") {
        cam = w.camera;
        W = 960; H = 540;
    } else {
        // Recorte em tiles (x, y, largura, altura); padrão = fase inteira, até 1600 px de largura.
        float x = (float)a.getNum("x") * ts, y = (float)a.getNum("y") * ts;
        float rw = a.has("largura") ? (float)a.getNum("largura") * ts : worldW - x;
        float rh = a.has("altura") ? (float)a.getNum("altura") * ts : worldH - y;
        rw = std::max(ts, std::min(rw, worldW - x));
        rh = std::max(ts, std::min(rh, worldH - y));
        float scale = std::min({(float)a.getNum("escala", 1.0), 1600.f / rw, 1600.f / rh});
        W = std::max(16, (int)(rw * scale));
        H = std::max(16, (int)(rh * scale));
        cam.x = x; cam.y = y; cam.scale = scale;
    }
    content.push(imageContent(renderPng(w, cam, W, H, slug(s.getStr("name")))));
    Json r = Json::object();
    r["fase"] = s.getStr("name");
    r["tamanho"] = std::to_string(W) + "x" + std::to_string(H);
    return r;
}

Json toolDesfazer(const Json& a) {
    Editor& ed = openProj(a.getStr("projeto"));
    int n = std::max(1, a.getInt("passos", 1)), done = 0;
    for (int i = 0; i < n && ed.state().getBool("canUndo"); ++i, ++done) ed.command(Json::parse(R"({"cmd":"undo"})"));
    saveProj(ed);
    Json r = Json::object();
    r["desfeitos"] = done;
    return r;
}

Json toolPublicar(const Json& a) {
    std::string name = a.getStr("projeto");
    Editor& ed = openProj(name);
    saveProj(ed);
    int files = 0;
    std::string out = g_root + "/" + name + ".zip";
    size_t size = writeZip(ed.dir(), out, files);
    Json r = Json::object();
    r["zip"] = out;
    r["arquivos"] = files;
    r["bytes"] = (double)size;
    r["proximoPasso"] = "faça commit e push do .zip (git add " + out + "); no tablet: Projetos > Baixar do Claude";
    return r;
}

Json toolReceber(const Json& a) {
    std::string name = a.getStr("projeto");
    std::string zip = a.getStr("zip", g_root + "/" + name + ".zip");
    std::string dir = projDir(name);
    if (!fs::exists(zip)) fail("não achei " + zip + " (o tablet envia para projetos/<nome>.zip; faça git pull antes)");
    std::string tmp = g_root + "/.recebendo-" + name;
    fs::remove_all(tmp);
    int files = extractZip(zip, tmp);
    Json p;
    std::string err;
    if (!loadProject(tmp, p, err)) { fs::remove_all(tmp); fail("o zip não tem um projeto válido: " + err); }
    g_open.erase(name);
    fs::remove_all(dir);
    fs::rename(tmp, dir);
    Json r = Json::object();
    r["projeto"] = name;
    r["arquivos"] = files;
    r["resumo"] = summary(openProj(name).project());
    return r;
}

// ------------------------------------------------------------------ definições (tools/list)

Json schemaProp(const char* type, const char* desc) {
    Json p = Json::object();
    p["type"] = type;
    p["description"] = desc;
    return p;
}

struct ToolDef { const char* name; const char* desc; std::vector<std::pair<const char*, Json>> props; std::vector<const char*> required; };

std::vector<ToolDef> toolDefs() {
    Json proj = schemaProp("string", "pasta do projeto (veja listar_projetos)");
    Json fase = schemaProp("string", "fase: id, nome ou índice (vazio = fase inicial)");
    Json camada = Json::object();
    camada["description"] = "camada: id, nome ou índice (vazio = primeira do tipo certo)";
    Json anyVal = Json::object();
    anyVal["description"] = "qualquer valor JSON";
    Json strArr = schemaProp("array", "lista de textos");
    strArr["items"] = schemaProp("string", "");
    Json objArr = schemaProp("array", "");
    objArr["items"] = Json::object();
    objArr["items"]["type"] = "object";
    Json numArr = schemaProp("array", "");
    numArr["items"] = schemaProp("number", "");
    auto withDesc = [](Json j, const char* d) { j["description"] = d; return j; };
    return {
        {"listar_projetos", "Lista os projetos da pasta de projetos (os que o editor do tablet pode baixar).", {}, {}},
        {"assistente",
         "Cria um jogo inteiro a partir de uma frase em português, sem internet (o mesmo assistente do app). Ex.: 'Quero "
         "criar uma fase em uma floresta com zumbis à noite', 'fps no deserto com 8 esqueletos', 'plataforma 2D na neve'. "
         "Entende estilo (2D, 2,5D/vista de cima, 3D, primeira pessoa), cenário (floresta, caverna, castelo, neve, deserto, "
         "cemitério), inimigos e quantidade, dia/pôr do sol/noite, neblina, água, baú, tamanho e dificuldade.",
         {{"frase", schemaProp("string", "o pedido")}, {"nome", schemaProp("string", "nome do jogo")},
          {"pasta", schemaProp("string", "pasta (padrão: derivada do nome)")},
          {"estilo", schemaProp("string", "estilo se a frase não disser: platform, topdown, 3d ou fps")}},
         {"frase"}},
        {"criar_projeto",
         "Cria um projeto novo. tipo 'vazio' (uma fase 40x12 sem nada), 'exemplo' (o projeto de demonstração com 5 fases, "
         "herói, slimes, moedas) ou um modelo pronto: 'plataforma' (2D), 'visto_de_cima' (2,5D), '3d' ou 'fps' (tiro em "
         "primeira pessoa). arte_de_exemplo=true copia as imagens e sons do exemplo para usar no vazio.",
         {{"nome", schemaProp("string", "nome do jogo")}, {"pasta", schemaProp("string", "nome da pasta (padrão: derivado do nome)")},
          {"tipo", schemaProp("string", "'vazio', 'exemplo', 'plataforma', 'visto_de_cima', '3d' ou 'fps'")}, {"arte_de_exemplo", schemaProp("boolean", "")}},
         {"nome"}},
        {"resumo", "Resumo do projeto: fases (tamanho, camadas, objetos), tipos de objeto, sheets e contagens.",
         {{"projeto", proj}}, {"projeto"}},
        {"ler",
         "Lê uma parte do project.json (sem os tiles; use ver_mapa). caminho com '/', e em listas cada parte pode ser índice, "
         "id, nome ou uid. Ex.: 'objectTypes/Herói', 'scenes/Fase 1/instances', 'settings', 'events/0'. Vazio = projeto inteiro.",
         {{"projeto", proj}, {"caminho", schemaProp("string", "")}}, {"projeto"}},
        {"alterar",
         "Muda o project.json com uma lista de operações (tudo ou nada; o projeto é normalizado e salvo, e entra no desfazer). "
         "op: 'definir' (troca o valor), 'mesclar' (junta campos num objeto), 'adicionar' (coloca no fim de uma lista, ou na "
         "'posicao' dada; cria id se faltar), 'remover'. Camadas são desenhadas na ordem da lista (a primeira fica atrás). Os tiles não aparecem aqui: use pintar. Veja catalogo para comportamentos, gatilhos e ações.",
         {{"projeto", proj},
          {"operacoes", withDesc(objArr, "[{op, caminho, valor, posicao?}]")}},
         {"projeto", "operacoes"}},
        {"ver_mapa",
         "Mostra uma camada de tiles como texto: cada caractere é um tile (legenda caractere -> índice do quadro na sheet; '.' = vazio).",
         {{"projeto", proj}, {"fase", fase}, {"camada", camada}, {"x", schemaProp("integer", "coluna inicial")},
          {"y", schemaProp("integer", "linha inicial")}, {"largura", schemaProp("integer", "")}, {"altura", schemaProp("integer", "")}},
         {"projeto"}},
        {"pintar",
         "Pinta tiles numa camada de tiles. 'linhas' + 'legenda' desenham a partir de (x, y): cada caractere da legenda vira o "
         "tile indicado ('.' apaga, -1); caracteres fora da legenda (ex.: espaço) não mexem. 'retangulos' enche áreas: "
         "[{x, y, largura, altura, tile}]. Coordenadas em tiles (coluna, linha), origem no canto superior esquerdo.",
         {{"projeto", proj}, {"fase", fase}, {"camada", camada}, {"x", schemaProp("integer", "")}, {"y", schemaProp("integer", "")},
          {"linhas", strArr}, {"legenda", schemaProp("object", "caractere -> índice do tile")},
          {"retangulos", objArr}},
         {"projeto"}},
        {"colocar_objetos",
         "Coloca objetos numa fase: [{tipo (id ou nome), coluna, linha | x, y em pixels (pés do objeto), camada?, flip?, z?, giro? "
         "(graus, fases 3D: 0 = frente do modelo para o sul/baixo do mapa, 90 = leste...), vars?}]. "
         "Com coluna/linha o objeto fica em pé sobre a base da célula. Retorna os uids.",
         {{"projeto", proj}, {"fase", fase}, {"objetos", objArr}}, {"projeto", "objetos"}},
        {"remover_objetos", "Remove objetos de uma fase por uid e/ou todos de um tipo.",
         {{"projeto", proj}, {"fase", fase}, {"uids", numArr}, {"tipo", schemaProp("string", "")}}, {"projeto"}},
        {"importar_imagem",
         "Copia uma imagem (PNG/JPG/BMP) para images/ e cria (ou atualiza) a sheet. Tamanho do quadro: informado ou adivinhado "
         "pelos espaços entre os desenhos. Use origem (caminho de arquivo) ou base64.",
         {{"projeto", proj}, {"origem", schemaProp("string", "caminho do arquivo")}, {"base64", schemaProp("string", "")},
          {"arquivo", schemaProp("string", "nome do arquivo em images/")}, {"nome", schemaProp("string", "nome da sheet")},
          {"largura_quadro", schemaProp("integer", "")}, {"altura_quadro", schemaProp("integer", "")}},
         {"projeto"}},
        {"importar_som", "Copia um som (WAV/OGG) para sounds/ e cria o som no projeto.",
         {{"projeto", proj}, {"origem", schemaProp("string", "")}, {"base64", schemaProp("string", "")},
          {"arquivo", schemaProp("string", "")}, {"nome", schemaProp("string", "")}},
         {"projeto"}},
        {"importar_modelo",
         "Copia um modelo 3D (.glb; ou .obj, depois o .mtl e as texturas) para models/ e cria o modelo no projeto. "
         "Para usar num tipo: alterar objectTypes/<tipo> com model=<id>, modelScale (1 = altura da caixa x 1,2) e modelYaw.",
         {{"projeto", proj}, {"origem", schemaProp("string", "")}, {"base64", schemaProp("string", "")},
          {"arquivo", schemaProp("string", "")}, {"nome", schemaProp("string", "")}},
         {"projeto"}},
        {"criar_tipo",
         "Cria um tipo de objeto pronto. modelo: platformPlayer, topdownPlayer, enemy, collectible, solidBlock, decoration.",
         {{"projeto", proj}, {"modelo", schemaProp("string", "")}, {"nome", schemaProp("string", "")},
          {"sheet", schemaProp("string", "id ou nome da sheet")}, {"quadro", schemaProp("integer", "quadro da sheet")}},
         {"projeto", "modelo", "nome"}},
        {"catalogo",
         "Catálogo do motor: grupos behaviors, triggers, conditions, actions (e outros). Sem grupo: nomes de cada grupo. "
         "Com grupo e tipo: os parâmetros e padrões daquela entrada.",
         {{"grupo", schemaProp("string", "")}, {"tipo", schemaProp("string", "")}}, {}},
        {"blueprint",
         "Blueprint (blocos ligados, lógica visual que roda no jogo). acao: blocos (sem categoria: categorias; com "
         "categoria: blocos com params, entradas e saídas), listar (blueprints do projeto, problemas e exemplos), ver (id), "
         "consertar (id: conserta ligações quebradas, blocos desconhecidos...), salvar (blueprint {id?, name, scene?, nodes:[{id,type,params,x?,y?}], links:[{from,fromPin,to,toPin}]}; "
         "substitui pelo id), exemplo (exemplo = id de acao=listar), apagar (id). Tipos de bloco: event:<gatilho>, "
         "action:<ação>, cond:<condição> (saídas true/false/result) e os próprios (branch, sequence, repeat, forEach, "
         "doOnce, delay, function, callFunction, getVar, setVar, math, compare, and, or, not, random, join, object, "
         "findObject, getProp, setProp, distance, count, moveToward, lookAt, getLocal, setLocal, listAdd, listSet, "
         "listRemove, listClear, listGet, listLength, listFind, forEachList...). Pinos exec ligam a ordem; os de dado "
         "(number, bool, text, object, any) viram parâmetros. Listas: scope global (fica entre fases e no save) ou local; "
         "variáveis locais valem só na execução do evento/função (seguem depois de delay).",
         {{"projeto", proj}, {"acao", schemaProp("string", "")}, {"categoria", schemaProp("string", "")},
          {"id", schemaProp("string", "")}, {"exemplo", schemaProp("string", "")},
          {"blueprint", schemaProp("object", "")}},
         {"acao"}},
        {"estudio",
         "Estúdio de Criação (personagens, criaturas, monstros, NPCs, animais, armas, armaduras, árvores, casas, objetos) "
         "em 3D e 2D, gerado no próprio motor (procedural, sem rede e sem custo). acao: plano (texto -> ficha editável: tipo, "
         "cores, proporções, acessórios, material, padrão, estilo lowpoly|cartoon|realista|pixel), gerar (texto ou ficha -> "
         ".glb com esqueleto e animações Idle/Walk/Run/Jump/Attack/Defend/Hit/Die/Special/Climb + imagem; variar=true faz "
         "nova versão), importar (projeto; texto|ficha|modelo .glb -> models/, spritesheet em images/, tipo com animações "
         "por estado; modo 3d|2d, papel jogador|inimigo|npc|item|cenario, quadro, direcoes 1|4|8), autorig (modelo estático "
         "-> esqueleto humanoide|quadrupede|simples + animações), spritesheet (modelo -> PNG; quadro, estilo, quadros, "
         "direcoes, animacoes), exportar (modelo -> gltf|glb|obj em exportado/), historico, catalogo, provedores.",
         {{"projeto", proj}, {"acao", schemaProp("string", "")}, {"texto", schemaProp("string", "pedido em português")},
          {"ficha", schemaProp("object", "")}, {"modo", schemaProp("string", "3d ou 2d")}, {"estilo", schemaProp("string", "")},
          {"papel", schemaProp("string", "")}, {"nome", schemaProp("string", "")}, {"modelo", schemaProp("string", "")},
          {"quadro", schemaProp("integer", "")}, {"quadros", schemaProp("integer", "")}, {"direcoes", schemaProp("integer", "")},
          {"esqueleto", schemaProp("string", "")}, {"formato", schemaProp("string", "")}, {"variar", schemaProp("boolean", "")},
          {"animacao", schemaProp("string", "")}, {"giro", schemaProp("number", "")}, {"animacoes", strArr}},
         {"acao"}},
        {"validar", "Confere o projeto: arquivos faltando, referências quebradas e se cada fase carrega e tem herói.",
         {{"projeto", proj}}, {"projeto"}},
        {"testar",
         "Joga uma fase sem tela. roteiro: [{de, ate (segundos), botoes: [left,right,up,down,jump,attack,action1,action2,"
         "skill1..skill6], girar (graus/s para a direita, 1ª pessoa), olhar_cima (graus/s)}]. Responde onde o herói chegou, vida, itens, variáveis, missões, trocas de fase, mortes, mensagens "
         "e um print do fim (e dos segundos em 'prints'). Diálogos avançam sozinhos (1ª escolha) se avancar_dialogos. "
         "piloto_automatico=true (plataforma): anda para a direita pulando buracos, paredes e inimigos e atacando — bom para "
         "saber se dá para atravessar a fase.",
         {{"projeto", proj}, {"fase", fase}, {"segundos", schemaProp("number", "até 900")}, {"roteiro", objArr},
          {"prints", withDesc(numArr, "segundos em que tirar print")}, {"avancar_dialogos", schemaProp("boolean", "")},
          {"print_final", schemaProp("boolean", "")}, {"piloto_automatico", schemaProp("boolean", "")},
          {"teleportes", withDesc(objArr, "[{t (segundos), x, y (tiles)}]: põe o herói num lugar (para testar conversas e áreas)")},
          {"preferir", withDesc(strArr, "menu de subir de nível: ids de poderes/passivas a escolher quando aparecerem (senão a 1ª carta)")},
          {"vida_infinita", schemaProp("boolean", "o herói não morre (para medir a horda)")}},
         {"projeto"}},
        {"print",
         "Imagem da fase. modo 'fase' (padrão): recorte em tiles x, y, largura, altura (padrão: fase inteira). modo 'jogo': o "
         "que a câmera mostra ao começar (960x540). Fases 3D usam o renderer OpenGL do jogo, com luz e sombras; no modo fase "
         "aceitam giro, inclinacao (graus), distancia (tiles), alvo_x/alvo_y (tiles) e fov.",
         {{"projeto", proj}, {"fase", fase}, {"modo", schemaProp("string", "")}, {"x", schemaProp("number", "")},
          {"y", schemaProp("number", "")}, {"largura", schemaProp("number", "")}, {"altura", schemaProp("number", "")},
          {"escala", schemaProp("number", "pixels de imagem por pixel do mundo (padrão 1)")},
          {"giro", schemaProp("number", "3D: giro da câmera (graus)")}, {"inclinacao", schemaProp("number", "3D: graus acima do horizonte")},
          {"distancia", schemaProp("number", "3D: distância (tiles)")}, {"alvo_x", schemaProp("number", "3D")},
          {"alvo_y", schemaProp("number", "3D")}, {"alvo_z", schemaProp("number", "3D: altura do alvo (tiles)")}, {"fov", schemaProp("number", "3D")},
          {"neblina", schemaProp("boolean", "3D, modo fase: false tira a neblina (visão geral de longe)")}},
         {"projeto"}},
        {"desfazer", "Desfaz as últimas mudanças feitas nesta sessão.", {{"projeto", proj}, {"passos", schemaProp("integer", "")}}, {"projeto"}},
        {"receber",
         "Abre o .zip que o tablet enviou (Enviar ao Claude -> projetos/<projeto>.zip; faça git pull antes) e substitui a pasta "
         "do projeto por ele, para continuar de onde a pessoa parou.",
         {{"projeto", proj}, {"zip", schemaProp("string", "caminho do zip (padrão: <pasta>/<projeto>.zip)")}}, {"projeto"}},
        {"publicar",
         "Gera <pasta>/<projeto>.zip para o editor do tablet baixar (Projetos > Baixar do Claude). Depois faça commit e push.",
         {{"projeto", proj}}, {"projeto"}},
    };
}

Json toolsList() {
    Json tools = Json::array();
    for (auto& d : toolDefs()) {
        Json t = Json::object();
        t["name"] = d.name;
        t["description"] = d.desc;
        Json schema = Json::object();
        schema["type"] = "object";
        Json props = Json::object();
        for (auto& p : d.props) props[p.first] = p.second;
        schema["properties"] = props;
        Json req = Json::array();
        for (auto r : d.required) req.push(r);
        schema["required"] = req;
        t["inputSchema"] = schema;
        tools.push(t);
    }
    Json r = Json::object();
    r["tools"] = tools;
    return r;
}

Json callTool(const std::string& name, const Json& args) {
    Json content = Json::array();
    Json out;
    bool isError = false;
    try {
        if (name == "listar_projetos") out = toolListar(args);
        else if (name == "criar_projeto") out = toolCriar(args);
        else if (name == "assistente") out = toolAssistente(args);
        else if (name == "resumo") out = toolResumo(args);
        else if (name == "ler") out = toolLer(args);
        else if (name == "alterar") out = toolAlterar(args);
        else if (name == "ver_mapa") out = toolVerMapa(args);
        else if (name == "pintar") out = toolPintar(args);
        else if (name == "colocar_objetos") out = toolColocar(args);
        else if (name == "remover_objetos") out = toolRemoverObjetos(args);
        else if (name == "importar_imagem") out = toolImportarImagem(args);
        else if (name == "importar_som") out = toolImportarSom(args);
        else if (name == "criar_tipo") out = toolCriarTipo(args);
        else if (name == "importar_modelo") out = toolImportarModelo(args);
        else if (name == "catalogo") out = toolCatalogo(args);
        else if (name == "validar") out = toolValidar(args);
        else if (name == "blueprint") out = toolBlueprint(args);
        else if (name == "estudio") out = toolEstudio(args, content);
        else if (name == "testar") out = toolTestar(args, content);
        else if (name == "print") out = toolPrint(args, content);
        else if (name == "desfazer") out = toolDesfazer(args);
        else if (name == "publicar") out = toolPublicar(args);
        else if (name == "receber") out = toolReceber(args);
        else fail("ferramenta desconhecida: " + name);
    } catch (const ToolError& e) {
        out = Json(e.msg);
        isError = true;
    } catch (const std::exception& e) {
        out = Json(std::string("erro interno: ") + e.what());
        isError = true;
    }
    Json all = Json::array();
    all.push(textContent(clip(out.isString() ? out.str() : out.dump(1))));
    for (auto& c : content.items()) all.push(c);
    Json r = Json::object();
    r["content"] = all;
    r["isError"] = isError;
    return r;
}

Json handle(const Json& msg, bool& reply) {
    std::string method = msg.getStr("method");
    reply = msg.has("id");
    if (method == "initialize") {
        Json r = Json::object();
        std::string pv = msg.get("params").getStr("protocolVersion", "2025-06-18");
        r["protocolVersion"] = pv;
        r["capabilities"]["tools"] = Json::object();
        r["serverInfo"]["name"] = "motor-grafico";
        r["serverInfo"]["version"] = "1.0";
        r["instructions"] =
            "Servidor do Motor Gráfico: cria e edita projetos de jogo 2D/2.5D/3D usando o núcleo do editor. "
            "Fluxo: listar_projetos/criar_projeto -> resumo -> importar_imagem/criar_tipo/alterar/pintar/colocar_objetos -> "
            "validar/testar/print -> publicar (gera o .zip; faça commit e push para o tablet baixar).";
        return r;
    }
    if (method == "tools/list") return toolsList();
    if (method == "tools/call") return callTool(msg.get("params").getStr("name"), msg.get("params").get("arguments"));
    if (method == "ping") return Json::object();
    if (reply) {
        Json e = Json::object();
        e["__error"] = true;
        e["code"] = -32601;
        e["message"] = "método desconhecido: " + method;
        return e;
    }
    return Json();
}

} // namespace

int main(int argc, char** argv) {
    const char* env = std::getenv("MG_PROJETOS");
    g_root = argc > 1 ? argv[1] : env ? env : "projetos";
    g_root = fs::absolute(g_root).lexically_normal().string();
    if (!g_root.empty() && g_root.back() == '/') g_root.pop_back();
    makeDirs(g_root);
    std::ios::sync_with_stdio(false);
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) continue;
        std::string err;
        Json msg = Json::parse(line, &err);
        Json resp = Json::object();
        resp["jsonrpc"] = "2.0";
        if (!err.empty()) {
            resp["id"] = nullptr;
            resp["error"]["code"] = -32700;
            resp["error"]["message"] = "JSON inválido: " + err;
        } else {
            bool reply = false;
            Json r = handle(msg, reply);
            if (!reply) continue;
            resp["id"] = msg.get("id");
            if (r.isObject() && r.getBool("__error")) {
                resp["error"]["code"] = r.getInt("code");
                resp["error"]["message"] = r.getStr("message");
            } else {
                resp["result"] = r;
            }
        }
        std::string out = resp.dump();
        std::fwrite(out.data(), 1, out.size(), stdout);
        std::fputc('\n', stdout);
        std::fflush(stdout);
    }
    return 0;
}
