// StudioBake.cpp - spritesheets (rasterizador na CPU), pré-visualização, exportação OBJ, auto-rig de modelos
// estáticos e importação no projeto. Ver AssetStudio.h.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <map>
#include <memory>
#include <sys/stat.h>

#include "AssetStudio.h"
#include "StudioInternal.h"
#include "../game/Project.h"
#include "../render/Model3D.h"

namespace mg {
using namespace studio;

namespace {

const float kPi = 3.14159265358979f;

bool readBytes(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}
bool writeBytes(const std::string& path, const std::vector<uint8_t>& data) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write((const char*)data.data(), (std::streamsize)data.size());
    return (bool)f;
}
bool exists(const std::string& p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0;
}

std::string slugify(const std::string& s) {
    static const char* from[] = {"á", "à", "â", "ã", "é", "ê", "í", "ó", "ô", "õ", "ú", "ü", "ç", "Á", "É", "Í", "Ó", "Ú", "Ç", "Ã", "Õ", "Â", "Ê", "Ô"};
    static const char to[] = "aaaaeeiooouucAEIOUCAOAEO";
    std::string out;
    for (size_t i = 0; i < s.size();) {
        bool done = false;
        if ((unsigned char)s[i] >= 0x80)
            for (size_t k = 0; k < sizeof(from) / sizeof(from[0]); ++k) {
                size_t L = std::strlen(from[k]);
                if (s.compare(i, L, from[k]) == 0) { out += (char)std::tolower((unsigned char)to[k]); i += L; done = true; break; }
            }
        if (done) continue;
        unsigned char c = (unsigned char)s[i++];
        if (std::isalnum(c)) out += (char)std::tolower(c);
        else if (!out.empty() && out.back() != '_') out += '_';
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    if (out.empty()) out = "modelo";
    if (out.size() > 40) out.resize(40);
    return out;
}

// ------------------------------------------------------------------ rasterizador

struct View {
    float yaw = 90, elev = 12;    // graus: yaw 90 = frente do modelo (+Z) virada para a direita da tela
    float cy = 0, sy = 1, ce = 1, se = 0;
    void setup() {
        float a = yaw * kPi / 180, e = elev * kPi / 180;
        cy = std::cos(a); sy = std::sin(a); ce = std::cos(e); se = std::sin(e);
    }
    Vec3 apply(Vec3 p) const {   // gira em Y (yaw) e depois inclina em X (câmera um pouco de cima)
        float x = p.x * cy + p.z * sy, z = -p.x * sy + p.z * cy, y = p.y;
        return Vec3(x, y * ce - z * se, y * se + z * ce);
    }
};

struct Shade {
    std::string style = "cartoon";
    bool toon() const { return style == "cartoon" || style == "pixel"; }
};

struct TexCache {
    std::map<std::string, std::shared_ptr<Image>> imgs;
    const Image* get(const std::string& path) {
        if (path.empty()) return nullptr;
        auto it = imgs.find(path);
        if (it != imgs.end()) return it->second->ok() ? it->second.get() : nullptr;
        auto img = std::make_shared<Image>();
        if (!loadImage(path, *img)) img->w = img->h = 0;
        imgs[path] = img;
        return img->ok() ? img.get() : nullptr;
    }
};

struct Canvas {
    int W = 0, H = 0;
    std::vector<float> z;
    std::vector<float> col;   // r g b a (0..1)
    void init(int w, int h) { W = w; H = h; z.assign((size_t)w * h, -1e30f); col.assign((size_t)w * h * 4, 0.f); }
};

void rasterParts(Canvas& cv, const std::vector<ModelPart>& parts, const View& view, float scale, float ox, float oy,
                 const Shade& sh, TexCache& tex) {
    Vec3 Ld = Vec3(-0.35f, 0.75f, 0.6f).normalized();
    Vec3 Hh = (Ld + Vec3(0, 0, 1)).normalized();
    for (auto& part : parts) {
        const Image* img = tex.get(part.texture);
        const ModelMaterial& mt = part.mat;
        bool mask = mt.alphaMode == 1;
        for (size_t i = 0; i + 2 < part.verts.size(); i += 3) {
            Vec3 P[3], N[3];
            float U[3], V[3], X[3], Y[3];
            for (int k = 0; k < 3; ++k) {
                const ModelVertex& v = part.verts[i + (size_t)k];
                P[k] = view.apply(v.pos);
                N[k] = view.apply(v.normal);
                U[k] = v.u; V[k] = v.v;
                X[k] = ox + P[k].x * scale;
                Y[k] = oy - P[k].y * scale;
            }
            float area = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]);
            if (std::fabs(area) < 1e-8f) continue;
            int x0 = std::max(0, (int)std::floor(std::min({X[0], X[1], X[2]}))), x1 = std::min(cv.W - 1, (int)std::ceil(std::max({X[0], X[1], X[2]})));
            int y0 = std::max(0, (int)std::floor(std::min({Y[0], Y[1], Y[2]}))), y1 = std::min(cv.H - 1, (int)std::ceil(std::max({Y[0], Y[1], Y[2]})));
            float inv = 1.f / area;
            for (int py = y0; py <= y1; ++py)
                for (int px = x0; px <= x1; ++px) {
                    float sx = px + 0.5f, syy = py + 0.5f;
                    float w0 = ((X[1] - sx) * (Y[2] - syy) - (X[2] - sx) * (Y[1] - syy)) * inv;
                    float w1 = ((X[2] - sx) * (Y[0] - syy) - (X[0] - sx) * (Y[2] - syy)) * inv;
                    float w2 = 1 - w0 - w1;
                    if (w0 < -1e-5f || w1 < -1e-5f || w2 < -1e-5f) continue;
                    float depth = w0 * P[0].z + w1 * P[1].z + w2 * P[2].z;
                    size_t idx = (size_t)py * cv.W + px;
                    if (depth <= cv.z[idx]) continue;
                    Color c = part.color;
                    if (img) {
                        float u = w0 * U[0] + w1 * U[1] + w2 * U[2], v = w0 * V[0] + w1 * V[1] + w2 * V[2];
                        u -= std::floor(u); v -= std::floor(v);
                        int tx = std::min(img->w - 1, (int)(u * img->w)), ty = std::min(img->h - 1, (int)(v * img->h));
                        const uint8_t* t = &img->rgba[((size_t)ty * img->w + tx) * 4];
                        c.r *= t[0] / 255.f; c.g *= t[1] / 255.f; c.b *= t[2] / 255.f; c.a *= t[3] / 255.f;
                    }
                    if (c.a < (mask ? mt.alphaCutoff : 0.35f)) continue;
                    cv.z[idx] = depth;
                    Vec3 n = (N[0] * w0 + N[1] * w1 + N[2] * w2).normalized();
                    if (n.z < 0) n = n * -1.f;
                    float lam = std::max(0.f, n.dot(Ld));
                    if (sh.toon()) lam = lam > 0.55f ? 1.f : lam > 0.2f ? 0.62f : 0.38f;
                    float metal = mt.pbr ? mt.metallic : 0, rough = mt.pbr ? mt.roughness : 0.9f;
                    float diff = 0.42f + 0.66f * lam;
                    float spec = std::pow(std::max(0.f, n.dot(Hh)), 6 + (1 - rough) * 60) * (0.12f + 0.7f * metal) * (1 - rough * 0.85f);
                    if (sh.toon()) spec = spec > 0.25f ? 0.35f : 0.f;
                    float k = diff * (1 - 0.12f * metal) + 0.12f * metal;
                    float* o = &cv.col[idx * 4];
                    o[0] = std::min(1.f, c.r * k + spec + mt.emissive.r);
                    o[1] = std::min(1.f, c.g * k + spec + mt.emissive.g);
                    o[2] = std::min(1.f, c.b * k + spec + mt.emissive.b);
                    o[3] = 1;
                }
        }
    }
}

// Reduz (super-amostragem) e escreve RGBA 8 bits na imagem destino em (dx, dy).
void resolve(const Canvas& cv, int ss, Image& dst, int dx, int dy, int w, int h, bool pixel) {
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float r = 0, g = 0, b = 0, a = 0;
            for (int j = 0; j < ss; ++j)
                for (int i = 0; i < ss; ++i) {
                    const float* c = &cv.col[((size_t)(y * ss + j) * cv.W + (x * ss + i)) * 4];
                    r += c[0] * c[3]; g += c[1] * c[3]; b += c[2] * c[3]; a += c[3];
                }
            uint8_t* o = &dst.rgba[((size_t)(dy + y) * dst.w + dx + x) * 4];
            if (a <= 0) { o[0] = o[1] = o[2] = o[3] = 0; continue; }
            r /= a; g /= a; b /= a;
            float al = a / (ss * ss);
            if (pixel) {   // poucos tons por canal e sem meio-transparente
                auto q = [](float v) { return std::round(v * 7.f) / 7.f; };
                r = q(r); g = q(g); b = q(b);
                al = al >= 0.5f ? 1.f : 0.f;
                if (al == 0) { o[0] = o[1] = o[2] = o[3] = 0; continue; }
            }
            o[0] = (uint8_t)(r * 255 + 0.5f); o[1] = (uint8_t)(g * 255 + 0.5f); o[2] = (uint8_t)(b * 255 + 0.5f);
            o[3] = (uint8_t)(al * 255 + 0.5f);
        }
}

// Contorno escuro de 1 pixel ao redor do desenho (estilos cartoon e pixel).
void outline(Image& img, int dx, int dy, int w, int h) {
    std::vector<uint8_t> src(img.rgba);
    auto A = [&](int x, int y) -> int { if (x < 0 || y < 0 || x >= w || y >= h) return 0; return src[((size_t)(dy + y) * img.w + dx + x) * 4 + 3]; };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (A(x, y) >= 128) continue;
            int bx = -1, by = -1;
            const int nb[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (auto& d : nb) if (A(x + d[0], y + d[1]) >= 128) { bx = x + d[0]; by = y + d[1]; break; }
            if (bx < 0) continue;
            const uint8_t* s = &src[((size_t)(dy + by) * img.w + dx + bx) * 4];
            uint8_t* o = &img.rgba[((size_t)(dy + y) * img.w + dx + x) * 4];
            o[0] = (uint8_t)(s[0] * 0.25f); o[1] = (uint8_t)(s[1] * 0.25f); o[2] = (uint8_t)(s[2] * 0.25f); o[3] = 255;
        }
}

struct FrameJob {
    int anim = -1;
    float time = 0;
    float yaw = 90;
    bool loop = true;
};

struct Bounds {
    float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
    void add(float x, float y) { minX = std::min(minX, x); maxX = std::max(maxX, x); minY = std::min(minY, y); maxY = std::max(maxY, y); }
    bool ok() const { return maxX >= minX && maxY >= minY; }
};

void projectBounds(const std::vector<ModelPart>& parts, const View& v, Bounds& b) {
    for (auto& p : parts) for (auto& vt : p.verts) { Vec3 q = v.apply(vt.pos); b.add(q.x, q.y); }
}

// Desenha uma lista de quadros com o mesmo enquadramento (escala e chão iguais em todos).
// autoWidth: a largura do quadro (igual para todos) cresce até caber o movimento mais largo sem encolher o desenho.
bool renderFrames(const Model3D& model, const std::vector<FrameJob>& jobs, int& fw, int fh, bool autoWidth, float elev,
                  const std::string& style, bool contour, std::vector<Image>& frames, Json& info) {
    Shade sh; sh.style = style;
    bool pixel = style == "pixel";
    int ps = pixel ? std::max(1, fh / 48) : 1;   // pixel art: desenha pequeno e amplia
    int ss = pixel ? 1 : 3;
    std::vector<ModelPart> parts;
    Bounds all, rest;
    for (auto& j : jobs) {
        View v; v.yaw = j.yaw; v.elev = elev; v.setup();
        model.pose(j.anim, j.time, j.loop, parts);
        projectBounds(parts, v, all);
    }
    {
        View v; v.yaw = jobs.empty() ? 90 : jobs[0].yaw; v.elev = elev; v.setup();
        projectBounds(model.parts, v, rest);
    }
    if (!all.ok() || !rest.ok()) return false;
    float cx = (rest.minX + rest.maxX) / 2;
    float halfW = std::max(1e-4f, std::max(cx - all.minX, all.maxX - cx));
    float spanY = std::max(1e-4f, all.maxY - all.minY);
    int rh = fh / ps;
    int margin = std::max(1, rh / 24);
    float scaleH = (rh - 2.f * margin) / spanY;
    if (autoWidth) {
        int need = (int)std::ceil(2 * halfW * scaleH + 2 * margin) * ps;
        need = (need + 3) / 4 * 4;
        fw = std::max(fw, std::min(need, fh * 3));
    }
    int rw = fw / ps;
    float scale = std::min((rw - 2.f * margin) / (2 * halfW), scaleH);
    float ox = rw / 2.f - cx * scale, oy = rh - margin + all.minY * scale;   // ponto mais baixo encostado na base
    TexCache tex;
    Image small;
    small.w = rw; small.h = rh;
    frames.clear();
    for (size_t f = 0; f < jobs.size(); ++f) {
        View v; v.yaw = jobs[f].yaw; v.elev = elev; v.setup();
        model.pose(jobs[f].anim, jobs[f].time, jobs[f].loop, parts);
        Canvas cv;
        cv.init(rw * ss, rh * ss);
        rasterParts(cv, parts, v, scale * ss, ox * ss, oy * ss, sh, tex);
        small.rgba.assign((size_t)rw * rh * 4, 0);
        resolve(cv, ss, small, 0, 0, rw, rh, pixel);
        if (contour) outline(small, 0, 0, rw, rh);
        Image fr;
        fr.w = fw; fr.h = fh;
        fr.rgba.assign((size_t)fw * fh * 4, 0);
        for (int y = 0; y < rh * ps && y < fh; ++y)
            for (int x = 0; x < rw * ps && x < fw; ++x)
                std::memcpy(&fr.rgba[((size_t)y * fw + x) * 4], &small.rgba[((size_t)(y / ps) * rw + (x / ps)) * 4], 4);
        frames.push_back(std::move(fr));
    }
    info["escala"] = scale * ps;
    info["base"] = (int)std::lround((oy - rest.minY * scale) * ps);   // linha do chão (pés em repouso), em pixels do quadro
    info["alturaConteudo"] = (int)std::lround((rest.maxY - rest.minY) * scale * ps);
    info["larguraConteudo"] = (int)std::lround((rest.maxX - rest.minX) * scale * ps);
    return true;
}

bool loopingAnim(const std::string& n) {
    return n == "Idle" || n == "Walk" || n == "Run" || n == "Climb" || n == "Defend";
}

// ------------------------------------------------------------------ auto-rig

float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

struct Weights { int b[2] = {0, 0}; float w[2] = {1, 0}; };

Weights blend(int a, int b, float d, float band) {   // d: distância já dentro de b (negativa = ainda em a)
    Weights r;
    float t = clamp01(0.5f + d / (2 * band));
    r.b[0] = a; r.b[1] = b; r.w[0] = 1 - t; r.w[1] = t;
    return r;
}

std::string mimeOf(const std::vector<uint8_t>& b) {
    if (b.size() > 3 && b[0] == 0xFF && b[1] == 0xD8) return "image/jpeg";
    return "image/png";
}

} // namespace

// ------------------------------------------------------------------ API pública

bool studioBakeSheet(const std::string& modelPath, const Json& opts, Image& sheet, Json& meta, std::string& err) {
    auto model = loadModel(modelPath);
    if (!model->ok()) { err = "não abriu o modelo: " + model->error; return false; }
    int fsz = std::max(16, std::min(512, opts.getInt("quadro", 96)));
    int fw = std::max(16, std::min(512, opts.getInt("largura", fsz))), fh = std::max(16, std::min(512, opts.getInt("altura", fsz)));
    std::string style = opts.getStr("estilo", "cartoon");
    int per = std::max(1, std::min(16, opts.getInt("quadros", 6)));
    int dirs = opts.getInt("direcoes", 1);
    if (dirs != 4 && dirs != 8) dirs = 1;
    float elev = (float)opts.getNum("elevacao", dirs == 1 ? 10 : 30);
    bool contour = opts.getBool("contorno", style == "cartoon" || style == "pixel");
    std::vector<std::string> names;
    if (opts.get("animacoes").isArray())
        for (auto& a : opts.get("animacoes").items()) names.push_back(a.str(""));
    else
        for (auto& a : model->animations) names.push_back(a.name);
    std::vector<int> anims;
    for (auto& n : names) { int i = model->findAnimation(n); if (i >= 0) anims.push_back(i); }
    if (anims.empty()) anims.push_back(-1);   // sem animação: um quadro parado
    struct Dir { const char* name; float yaw; };
    std::vector<Dir> dlist;
    if (dirs == 1) dlist = {{"direita", 90}};
    else if (dirs == 4) dlist = {{"baixo", 0}, {"esquerda", -90}, {"direita", 90}, {"cima", 180}};
    else dlist = {{"baixo", 0}, {"baixo-esquerda", -45}, {"esquerda", -90}, {"cima-esquerda", -135}, {"cima", 180},
                  {"cima-direita", 135}, {"direita", 90}, {"baixo-direita", 45}};
    std::vector<FrameJob> jobs;
    Json list = Json::array();
    int cols = 0;
    for (int a : anims) {
        const ModelAnimation* an = a >= 0 ? &model->animations[(size_t)a] : nullptr;
        int n = an ? per : 1;
        cols = std::max(cols, n);
    }
    // completa as linhas: cada (animação, direção) ocupa uma linha
    for (auto& d : dlist)
        for (int a : anims) {
            const ModelAnimation* an = a >= 0 ? &model->animations[(size_t)a] : nullptr;
            int n = an ? per : 1;
            bool loop = an && loopingAnim(an->name);
            float dur = an ? std::max(0.05f, an->duration) : 0;
            Json e = Json::object();
            e["nome"] = an ? an->name : std::string("Parado");
            e["direcao"] = d.name;
            Json fr = Json::array();
            while (jobs.size() % (size_t)cols) jobs.push_back({-2, 0, d.yaw, true});   // cada animação começa numa linha
            int rowIdx = (int)(jobs.size() / (size_t)cols);
            for (int k = 0; k < n; ++k) {
                float t = !an ? 0 : loop ? dur * k / n : (n > 1 ? dur * k / (n - 1) : 0);
                jobs.push_back({a, t, d.yaw, loop});
                fr.push(rowIdx * cols + k);
            }
            e["quadros"] = fr;
            e["repete"] = loop;
            e["fps"] = an ? std::max(4.0, std::min(24.0, std::round((loop ? n : n - 1) / (double)dur))) : 1.0;
            list.push(e);
        }
    while (jobs.size() % (size_t)cols) jobs.push_back({-2, 0, 90, true});
    int rows = (int)(jobs.size() / (size_t)cols);
    // quadros vazios (-2) ficam transparentes: só os outros são desenhados
    std::vector<FrameJob> draw;
    std::vector<int> where;
    for (size_t i = 0; i < jobs.size(); ++i) if (jobs[i].anim != -2) { draw.push_back(jobs[i]); where.push_back((int)i); }
    std::vector<Image> frames;
    Json info = Json::object();
    bool autoW = !opts.has("largura");
    if (!renderFrames(*model, draw, fw, fh, autoW, elev, style, contour, frames, info)) { err = "modelo vazio"; return false; }
    if ((long)cols * fw > 8192 || (long)rows * fh > 8192) { err = "spritesheet grande demais: use quadros menores ou menos animações"; return false; }
    sheet.w = cols * fw; sheet.h = rows * fh;
    sheet.rgba.assign((size_t)sheet.w * sheet.h * 4, 0);
    for (size_t k = 0; k < frames.size(); ++k) {
        int col = where[k] % cols, row = where[k] / cols;
        for (int y = 0; y < fh; ++y)
            std::memcpy(&sheet.rgba[((size_t)(row * fh + y) * sheet.w + col * fw) * 4], &frames[k].rgba[(size_t)y * fw * 4], (size_t)fw * 4);
    }
    meta = Json::object();
    meta["frameW"] = fw; meta["frameH"] = fh;
    meta["imgW"] = sheet.w; meta["imgH"] = sheet.h;
    meta["colunas"] = cols; meta["linhas"] = rows;
    meta["animacoes"] = list;
    meta["estilo"] = style;
    meta["direcoes"] = dirs;
    for (auto& m : info.members()) meta[m.first] = m.second;
    return true;
}

bool studioRenderFrame(const std::string& modelPath, const Json& opts, Image& out, std::string& err) {
    auto model = loadModel(modelPath);
    if (!model->ok()) { err = "não abriu o modelo: " + model->error; return false; }
    int w = std::max(16, std::min(1024, opts.getInt("largura", 256))), h = std::max(16, std::min(1024, opts.getInt("altura", 256)));
    int anim = opts.getStr("animacao").empty() ? -1 : model->findAnimation(opts.getStr("animacao"));
    FrameJob j{anim, (float)opts.getNum("tempo", 0), (float)opts.getNum("giro", 30), true};
    std::vector<Image> frames;
    Json info = Json::object();
    std::string style = opts.getStr("estilo", "lowpoly");
    if (!renderFrames(*model, {j}, w, h, false, (float)opts.getNum("elevacao", 15), style, opts.getBool("contorno", style == "cartoon"), frames, info) || frames.empty()) {
        err = "modelo vazio";
        return false;
    }
    out = std::move(frames[0]);
    return true;
}

bool studioExportObj(const std::string& modelPath, const std::string& outDir, const std::string& baseName, Json& report, std::string& err) {
    auto model = loadModel(modelPath);
    if (!model->ok()) { err = "não abriu o modelo: " + model->error; return false; }
    makeDirs(outDir);
    std::string base = slugify(baseName.empty() ? "modelo" : baseName);
    std::string obj = "# Motor Grafico - Estudio de Criacao (pose de repouso)\nmtllib " + base + ".mtl\n";
    std::string mtl = "# materiais\n";
    size_t vi = 1;
    char buf[160];
    Json files = Json::array();
    for (size_t p = 0; p < model->parts.size(); ++p) {
        const ModelPart& part = model->parts[p];
        std::string mn = "mat" + std::to_string(p);
        std::snprintf(buf, sizeof buf, "newmtl %s\nKd %.4f %.4f %.4f\nd %.4f\n", mn.c_str(), part.color.r, part.color.g, part.color.b, part.color.a);
        mtl += buf;
        if (!part.texture.empty()) {
            Image img;
            if (loadImage(part.texture, img) && img.ok()) {
                std::string tn = base + "_tex" + std::to_string(p) + ".png";
                if (writePng(joinPath(outDir, tn), img.w, img.h, img.rgba.data())) { mtl += "map_Kd " + tn + "\n"; files.push(tn); }
            }
        }
        obj += "o parte" + std::to_string(p) + "\nusemtl " + mn + "\n";
        for (auto& v : part.verts) { std::snprintf(buf, sizeof buf, "v %.5f %.5f %.5f\n", v.pos.x, v.pos.y, v.pos.z); obj += buf; }
        for (auto& v : part.verts) { std::snprintf(buf, sizeof buf, "vt %.5f %.5f\n", v.u, 1 - v.v); obj += buf; }
        for (auto& v : part.verts) { std::snprintf(buf, sizeof buf, "vn %.4f %.4f %.4f\n", v.normal.x, v.normal.y, v.normal.z); obj += buf; }
        for (size_t i = 0; i + 2 < part.verts.size(); i += 3) {
            size_t a = vi + i;
            std::snprintf(buf, sizeof buf, "f %zu/%zu/%zu %zu/%zu/%zu %zu/%zu/%zu\n", a, a, a, a + 1, a + 1, a + 1, a + 2, a + 2, a + 2);
            obj += buf;
        }
        vi += part.verts.size();
    }
    if (!writeTextFile(joinPath(outDir, base + ".obj"), obj) || !writeTextFile(joinPath(outDir, base + ".mtl"), mtl)) {
        err = "não gravou em " + outDir;
        return false;
    }
    files.insert(0, base + ".mtl");
    files.insert(0, base + ".obj");
    report = Json::object();
    report["arquivos"] = files;
    report["triangulos"] = (int64_t)model->triangles();
    report["aviso"] = "OBJ guarda só a pose de repouso (sem esqueleto nem animações). Para animações use GLB/glTF.";
    return true;
}

bool studioAutoRig(const std::string& modelPath, const Json& opts, std::vector<uint8_t>& glb, Json& report, std::string& err) {
    auto model = loadModel(modelPath);
    if (!model->ok()) { err = "não abriu o modelo: " + model->error; return false; }
    Vec3 mn(1e9f, 1e9f, 1e9f), mx(-1e9f, -1e9f, -1e9f);
    size_t nv = 0;
    for (auto& p : model->parts)
        for (auto& v : p.verts) {
            mn = Vec3(std::min(mn.x, v.pos.x), std::min(mn.y, v.pos.y), std::min(mn.z, v.pos.z));
            mx = Vec3(std::max(mx.x, v.pos.x), std::max(mx.y, v.pos.y), std::max(mx.z, v.pos.z));
            ++nv;
        }
    if (!nv) { err = "modelo sem triângulos"; return false; }
    float Hh = mx.y - mn.y, Wd = mx.x - mn.x, Dp = mx.z - mn.z;
    float cx = (mn.x + mx.x) / 2, cz = (mn.z + mx.z) / 2, y0 = mn.y;
    std::string kind = opts.getStr("esqueleto", "auto");
    if (kind == "auto") kind = Hh > Dp * 1.3f && Hh > Wd * 0.75f ? "humanoide" : Dp > Hh * 1.1f ? "quadrupede" : "simples";
    if (kind != "humanoide" && kind != "quadrupede") kind = "simples";
    SModel m;
    m.name = opts.getStr("nome", "Modelo animado");
    Json warnings = Json::array();
    if (!model->skins.empty()) warnings.push("O modelo já tinha esqueleto; ele foi trocado pelo esqueleto padrão do Estúdio.");
    // materiais (cor, metal/rugosidade, emissivo e textura base preservados)
    std::map<std::string, int> texMat;
    for (auto& p : model->parts) {
        SMat s;
        s.name = "material" + std::to_string(m.mats.size());
        s.color = p.color;
        s.metallic = p.mat.pbr ? p.mat.metallic : 0;
        s.roughness = p.mat.pbr ? p.mat.roughness : 0.85f;
        s.emissive = p.mat.emissive;
        if (!p.texture.empty()) {
            std::vector<uint8_t> bytes;
            bool ok = p.texture.compare(0, 6, "model:") == 0 ? modelEmbeddedImage(p.texture, bytes) : readBytes(p.texture, bytes);
            if (ok && !bytes.empty()) { s.image = bytes; s.mime = mimeOf(bytes); }
            else warnings.push("Textura não encontrada: " + p.texture);
        }
        if (!p.mat.normalTexture.empty() || !p.mat.mrTexture.empty()) warnings.push("Mapas de normal/rugosidade não são copiados (só cor e textura base).");
        m.mats.push_back(s);
    }
    std::vector<Weights> W;
    std::string family;
    if (kind == "humanoide") {
        family = "humanoide";
        float hipY = y0 + 0.5f * Hh, spineY = y0 + 0.57f * Hh, chestY = y0 + 0.68f * Hh, neckY = y0 + 0.83f * Hh;
        float kneeY = y0 + 0.27f * Hh, shY = y0 + 0.8f * Hh;
        // largura do quadril -> separa braços do tronco
        std::vector<float> hipD;
        for (auto& p : model->parts) for (auto& v : p.verts) if (v.pos.y > y0 + 0.44f * Hh && v.pos.y < y0 + 0.54f * Hh) hipD.push_back(std::fabs(v.pos.x - cx));
        std::sort(hipD.begin(), hipD.end());
        float hipHalf = hipD.empty() ? Wd * 0.2f : hipD[(size_t)(hipD.size() * 0.9)];
        hipHalf = std::max(hipHalf, 0.06f * Hh);
        float armIn = hipHalf * 1.15f;
        float reach = 0, armLow = shY;
        for (auto& p : model->parts)
            for (auto& v : p.verts) {
                float d = std::fabs(v.pos.x - cx);
                if (v.pos.y > y0 + 0.4f * Hh && v.pos.y < neckY && d > armIn) { reach = std::max(reach, d); armLow = std::min(armLow, v.pos.y); }
            }
        bool tpose = reach > 0.33f * Hh;
        float shX = std::max(hipHalf * 1.1f, 0.1f * Hh);
        float armLen = tpose ? std::max(0.1f * Hh, reach - shX) : std::max(0.1f * Hh, shY - armLow);
        float legX = hipHalf * 0.5f;
        auto bone = [&](const char* n, int par, Vec3 w) { SBone b; b.name = n; b.parent = par; b.world = w; m.bones.push_back(b); return (int)m.bones.size() - 1; };
        int hips = bone("Hips", -1, {cx, hipY, cz});
        int spine = bone("Spine", hips, {cx, spineY, cz});
        int chest = bone("Chest", spine, {cx, chestY, cz});
        int head = bone("Head", chest, {cx, neckY, cz});
        int ua[2], la[2], ul[2], ll[2];
        for (int s = 0; s < 2; ++s) {
            float sg = s == 0 ? 1.f : -1.f;
            ua[s] = bone(s == 0 ? "UpperArm.L" : "UpperArm.R", chest, {cx + sg * shX, shY, cz});
            Vec3 el = tpose ? Vec3(cx + sg * (shX + armLen / 2), shY, cz) : Vec3(cx + sg * shX, shY - armLen / 2, cz);
            la[s] = bone(s == 0 ? "LowerArm.L" : "LowerArm.R", ua[s], el);
            if (tpose) {   // braço aberto: repouso girado; as animações (que contam com o braço para baixo) o abaixam
                quatFromEuler(0, 0, sg * 90, m.bones[(size_t)ua[s]].rest);
            }
        }
        for (int s = 0; s < 2; ++s) {
            float sg = s == 0 ? 1.f : -1.f;
            ul[s] = bone(s == 0 ? "UpperLeg.L" : "UpperLeg.R", hips, {cx + sg * legX, hipY - 0.02f * Hh, cz});
            ll[s] = bone(s == 0 ? "LowerLeg.L" : "LowerLeg.R", ul[s], {cx + sg * legX, kneeY, cz});
        }
        float band = 0.035f * Hh;
        for (auto& p : model->parts)
            for (auto& v : p.verts) {
                float x = v.pos.x, y = v.pos.y, d = std::fabs(x - cx);
                int s = x >= cx ? 0 : 1;
                Weights w;
                bool arm = y > y0 + 0.4f * Hh && y < neckY + 0.02f * Hh && d > armIn;
                float legTop = hipY - 0.04f * Hh;
                if (arm) {
                    float along = tpose ? d - shX : shY - y;
                    if (along < band) w = blend(chest, ua[s], along, band);
                    else w = blend(ua[s], la[s], along - armLen / 2, band);
                } else if (y >= neckY - band) {
                    w = blend(chest, head, y - neckY, band);
                } else if (y < legTop) {
                    if (y > legTop - band) w = blend(hips, ul[s], legTop - y, band);
                    else w = blend(ul[s], ll[s], kneeY - y, band);
                } else if (y < spineY) {
                    w = blend(hips, spine, y - spineY, band);
                } else {
                    w = blend(spine, chest, y - chestY, band);
                }
                W.push_back(w);
            }
    } else if (kind == "quadrupede") {
        family = "quadrupede";
        float legTop = y0 + 0.42f * Hh, bodyY = y0 + 0.62f * Hh;
        float zF = mx.z, zB = mn.z;
        auto bone = [&](const char* n, int par, Vec3 w) { SBone b; b.name = n; b.parent = par; b.world = w; m.bones.push_back(b); return (int)m.bones.size() - 1; };
        int root = bone("Root", -1, {cx, bodyY, cz});
        int spine = bone("Spine", root, {cx, bodyY, cz + Dp * 0.2f});
        int head = bone("Head", spine, {cx, bodyY + 0.1f * Hh, zF - 0.22f * Dp});
        int tail = bone("Tail", root, {cx, bodyY, zB + 0.1f * Dp});
        int legs[4];
        const char* names[4] = {"Leg.FL", "Leg.FR", "Leg.BL", "Leg.BR"};
        for (int i = 0; i < 4; ++i) {
            float sg = i % 2 == 0 ? 1.f : -1.f;
            float z = i < 2 ? cz + Dp * 0.28f : cz - Dp * 0.28f;
            legs[i] = bone(names[i], i < 2 ? spine : root, {cx + sg * Wd * 0.25f, legTop, z});
        }
        float band = 0.05f * Dp;
        for (auto& p : model->parts)
            for (auto& v : p.verts) {
                Weights w;
                float x = v.pos.x, y = v.pos.y, z = v.pos.z;
                if (y < legTop) {
                    int i = (z >= cz ? 0 : 2) + (x >= cx ? 0 : 1);
                    w = blend(z >= cz ? spine : root, legs[i], legTop - y, 0.04f * Hh);
                } else if (z > zF - 0.3f * Dp && y > bodyY - 0.05f * Hh) w = blend(spine, head, z - (zF - 0.3f * Dp), band);
                else if (z < zB + 0.15f * Dp) w = blend(root, tail, (zB + 0.15f * Dp) - z, band);
                else w = blend(root, spine, z - cz, band);
                W.push_back(w);
            }
    } else {
        family = "gosma";
        SBone r; r.name = "Root"; r.world = Vec3(cx, y0, cz); m.bones.push_back(r);
        SBone b; b.name = "Body"; b.parent = 0; b.world = Vec3(cx, y0, cz); m.bones.push_back(b);
        for (size_t i = 0; i < nv; ++i) { Weights w; w.b[0] = 1; W.push_back(w); }
    }
    size_t k = 0;
    for (size_t pi = 0; pi < model->parts.size(); ++pi) {
        const ModelPart& p = model->parts[pi];
        SPrim pr;
        pr.mat = (int)pi;
        for (auto& v : p.verts) {
            Weights w = W[k++];
            if (w.w[0] < 1e-4f) { w.b[0] = w.b[1]; w.w[0] = w.w[1]; w.w[1] = 0; }   // peso zero: índice 0 (regra do glTF)
            if (w.w[1] < 1e-4f || w.b[1] == w.b[0]) { w.w[0] += w.b[1] == w.b[0] ? w.w[1] : 0; w.w[1] = 0; w.b[1] = 0; }
            pr.p.push_back(v.pos); pr.n.push_back(v.normal);
            pr.uv.push_back(v.u); pr.uv.push_back(v.v);
            float s = w.w[0] + w.w[1];
            if (s <= 0) s = 1;
            pr.j.push_back((uint8_t)w.b[0]); pr.j.push_back((uint8_t)w.b[1]); pr.j.push_back(0); pr.j.push_back(0);
            pr.w.push_back(w.w[0] / s); pr.w.push_back(w.w[1] / s); pr.w.push_back(0); pr.w.push_back(0);
        }
        m.prims.push_back(pr);
    }
    addLibraryAnims(m, family, {});
    // braços abertos (pose T): toda animação define os braços (senão ficariam abertos nela)
    for (auto& a : m.anims)
        for (const char* bn : {"UpperArm.L", "UpperArm.R"}) {
            int b = m.findBone(bn);
            if (b < 0 || std::fabs(m.bones[(size_t)b].rest[3] - 1) < 1e-4f) continue;
            bool has = false;
            for (auto& c : a.ch) if (c.bone == b && c.path == 1) has = true;
            if (!has) { SChan c; c.bone = b; c.path = 1; c.times = {0, 1}; c.values = {0, 0, 0, 1, 0, 0, 0, 1}; a.ch.push_back(c); }
        }
    glb = writeGlb(m);
    report = Json::object();
    report["esqueleto"] = kind;
    Json bn = Json::array();
    for (auto& b : m.bones) bn.push(b.name);
    report["ossos"] = bn;
    Json an = Json::array();
    for (auto& a : m.anims) an.push(a.name);
    report["animacoes"] = an;
    report["triangulos"] = (int64_t)m.triangles();
    report["avisos"] = warnings;
    report["bytes"] = (int64_t)glb.size();
    return true;
}

Json studioHistory(const std::string& projectDir) {
    Json out = Json::array();
    std::string root = joinPath(projectDir, "studio");
    DIR* d = opendir(root.c_str());
    if (!d) return out;
    std::vector<std::string> folders;
    while (dirent* e = readdir(d)) if (e->d_name[0] != '.') folders.push_back(e->d_name);
    closedir(d);
    std::sort(folders.begin(), folders.end());
    for (auto& f : folders) {
        DIR* d2 = opendir(joinPath(root, f).c_str());
        if (!d2) continue;
        std::vector<int> versions;
        while (dirent* e = readdir(d2)) {
            std::string n = e->d_name;
            if (n.size() > 6 && n[0] == 'v' && n.compare(n.size() - 5, 5, ".json") == 0) versions.push_back(std::atoi(n.c_str() + 1));
        }
        closedir(d2);
        std::sort(versions.begin(), versions.end());
        for (int v : versions) {
            std::string txt;
            std::string base = "studio/" + f + "/v" + std::to_string(v);
            if (!readTextFile(joinPath(projectDir, base + ".json"), txt)) continue;
            Json e = Json::object();
            Json spec = Json::parse(txt);
            e["pasta"] = f;
            e["versao"] = v;
            e["nome"] = spec.getStr("nome", f);
            e["ficha"] = base + ".json";
            if (exists(joinPath(projectDir, base + ".glb"))) e["modelo"] = base + ".glb";
            if (exists(joinPath(projectDir, base + ".png"))) e["imagem"] = base + ".png";
            out.push(e);
        }
    }
    return out;
}

bool studioImport(Json& project, const std::string& dir, const Json& req, Json& result, std::string& err) {
    result = Json::object();
    Json spec;
    bool fromSpec = req.get("ficha").isObject();
    std::vector<uint8_t> glb;
    Json report;
    std::string name = req.getStr("nome");
    std::string role = req.getStr("papel");
    std::string family;
    if (fromSpec) {
        spec = studioNormalize(req.get("ficha"));
        if (!studioBuild(spec, glb, report, err)) return false;
        if (name.empty()) name = spec.getStr("nome");
        if (role.empty()) role = spec.getStr("papel");
        family = spec.getStr("familia");
    } else {
        std::string src = req.getStr("modelo");
        if (src.empty()) { err = "informe \"ficha\" (gerar) ou \"modelo\" (arquivo .glb)"; return false; }
        std::string path = src[0] == '/' ? src : joinPath(dir, src);
        if (!readBytes(path, glb) && !readBytes(src, glb)) { err = "não li " + src; return false; }
        if (name.empty()) name = "Modelo";
        if (role.empty()) role = "inimigo";
        family = req.getStr("familia");
    }
    std::string mode = req.getStr("modo", fromSpec ? spec.getStr("modo", "3d") : "3d");
    std::string slug = slugify(name);
    // histórico: studio/<slug>/vN.(json|glb|png)
    makeDirs(joinPath(dir, "studio/" + slug));
    int ver = 1;
    while (exists(joinPath(dir, "studio/" + slug + "/v" + std::to_string(ver) + ".glb"))) ++ver;
    std::string hist = "studio/" + slug + "/v" + std::to_string(ver);
    if (!writeBytes(joinPath(dir, hist + ".glb"), glb)) { err = "não gravou " + hist + ".glb"; return false; }
    if (fromSpec) { spec["versao"] = ver; writeTextFile(joinPath(dir, hist + ".json"), spec.dump(1)); }
    else { Json s = Json::object(); s["nome"] = name; s["origem"] = req.getStr("modelo"); writeTextFile(joinPath(dir, hist + ".json"), s.dump(1)); }
    Json files = Json::array();
    files.push(hist + ".glb");
    // arquivo final com nome único
    std::string fileBase = slug;
    for (int n = 2; exists(joinPath(dir, "models/" + fileBase + ".glb")) || exists(joinPath(dir, "images/" + fileBase + ".png")); ++n)
        fileBase = slug + "_" + std::to_string(n);
    std::string modelRel = "models/" + fileBase + ".glb";
    std::string bakeFrom = joinPath(dir, hist + ".glb");
    std::string modelId;
    if (mode == "3d") {
        makeDirs(joinPath(dir, "models"));
        if (!writeBytes(joinPath(dir, modelRel), glb)) { err = "não gravou " + modelRel; return false; }
        files.push(modelRel);
        Json md = Json::object();
        modelId = makeId(project, "model");
        md["id"] = modelId; md["file"] = modelRel; md["name"] = name;
        if (!project.get("models").isArray()) project["models"] = Json::array();
        project["models"].push(md);
    }
    // sprite (2D, e também como imagem do tipo em fases 2D quando o modelo é 3D)
    std::string style = fromSpec ? spec.getStr("estilo") : req.getStr("estilo", "cartoon");
    if (style == "lowpoly" && mode == "2d") style = "cartoon";
    Json bake = Json::object();
    bake["quadro"] = req.getInt("quadro", mode == "2d" ? 96 : 64);
    bake["estilo"] = style;
    bake["quadros"] = req.getInt("quadros", mode == "2d" ? 6 : 4);
    bake["direcoes"] = req.getInt("direcoes", 1);
    if (req.get("animacoes").isArray()) bake["animacoes"] = req.get("animacoes");
    Image sheet;
    Json meta;
    if (!studioBakeSheet(bakeFrom, bake, sheet, meta, err)) return false;
    makeDirs(joinPath(dir, "images"));
    std::string imgRel = "images/" + fileBase + ".png";
    if (!writePng(joinPath(dir, imgRel), sheet.w, sheet.h, sheet.rgba.data())) { err = "não gravou " + imgRel; return false; }
    files.push(imgRel);
    {   // miniatura no histórico
        Image prev;
        std::string e2;
        Json po = Json::object(); po["largura"] = 192; po["altura"] = 192; po["estilo"] = style;
        if (studioRenderFrame(bakeFrom, po, prev, e2)) writePng(joinPath(dir, hist + ".png"), prev.w, prev.h, prev.rgba.data());
    }
    Json sh = Json::object();
    std::string sheetId = makeId(project, "sheet");
    sh["id"] = sheetId; sh["name"] = name; sh["file"] = imgRel;
    sh["imgW"] = sheet.w; sh["imgH"] = sheet.h; sh["frameW"] = meta.getInt("frameW"); sh["frameH"] = meta.getInt("frameH");
    if (!project.get("sheets").isArray()) project["sheets"] = Json::array();
    project["sheets"].push(sh);
    if (!project.get("animations").isArray()) project["animations"] = Json::array();
    std::map<std::string, std::string> animIds;
    int firstFrame = 0;
    for (auto& a : meta.get("animacoes").items()) {
        // outras direções (jogos vistos de cima) também viram animações: "Walk baixo", ...
        Json an = Json::object();
        std::string id = makeId(project, "anim");
        std::string nm = a.getStr("nome");
        bool right = a.getStr("direcao") == "direita";
        an["id"] = id; an["name"] = name + " " + nm + (right ? "" : " " + a.getStr("direcao"));
        an["sheet"] = sheetId; an["fps"] = a.getNum("fps", 8); an["loop"] = a.getBool("repete");
        an["frames"] = a.get("quadros");
        project["animations"].push(an);
        if (right) {
            animIds[nm] = id;
            if (nm == "Idle" && a.get("quadros").size()) firstFrame = a.get("quadros")[0].integer();
        }
    }
    // tipo do objeto: comportamento pelo papel
    std::string kind = fromSpec ? spec.getStr("tipo") : "";
    std::string preset = req.getStr("preset");
    if (preset.empty()) {
        if (role == "jogador") {   // fase vista de cima / 3D: herói de andar livre; senão, de plataforma
            std::string proj;
            const Json& sc = project.get("scenes");
            if (sc.size()) {
                const Json* st = findById(sc, project.get("settings").getStr("startScene"));
                proj = (st ? *st : sc[0]).getStr("projection");
            }
            preset = proj == "3d" || proj == "iso" || proj == "topdown" ? "topdownPlayer" : "platformPlayer";
        }
        else if (role == "inimigo") preset = "enemy";
        else if (role == "item") preset = "collectible";
        else if (role == "cenario" && (kind == "casa" || kind == "pedra" || kind == "bau" || kind == "barril" || kind == "caixa" || kind == "cerca")) preset = "solidBlock";
        else preset = "decoration";
    }
    std::string typeId = addPresetType(project, preset, name, sheetId, firstFrame);
    Json& t = *findById(project["objectTypes"], typeId);
    // tamanho: proporcional ao modelo (personagem de 1,75 m ~ 28 px de altura no jogo)
    auto model = loadModel(bakeFrom);
    float mh = std::max(0.05f, model->max.y - model->min.y), mw = std::max(0.05f, std::max(model->max.x - model->min.x, (model->max.z - model->min.z) * 0.6f));
    if (preset != "platformPlayer" && preset != "topdownPlayer") {
        float h = std::max(10.f, std::min(160.f, 28.f * mh / 1.75f));
        if (preset == "solidBlock") h = std::max(h, 24.f);
        t["h"] = (int)std::lround(h);
        t["w"] = (int)std::lround(std::max(8.f, std::min(200.f, h * mw / mh)));
    }
    int contentH = std::max(1, meta.getInt("alturaConteudo", meta.getInt("frameH")));
    t["scale"] = std::max(0.05, std::min(8.0, t.getNum("h") * 1.15 / contentH));
    const char* stateMap[][2] = {{"idle", "Idle"}, {"walk", "Walk"}, {"jump", "Jump"}, {"fall", "Jump"}, {"attack", "Attack"}, {"hurt", "Hit"}, {"climb", "Climb"}};
    Json anims = Json::object(), mAnims = Json::object();
    for (auto& sm : stateMap) {
        if (animIds.count(sm[1])) anims[sm[0]] = animIds[sm[1]];
        if (model->findAnimation(sm[1]) >= 0) mAnims[sm[0]] = sm[1];
    }
    t["anims"] = anims;
    if (!modelId.empty()) {
        t["model"] = modelId;
        t["modelAnims"] = mAnims;
        t["shadow"] = true;
    }
    if (role == "npc") t["studioRole"] = "npc";
    result["tipo"] = typeId;
    result["nomeTipo"] = name;
    result["sheet"] = sheetId;
    if (!modelId.empty()) result["modelo"] = modelId;
    result["arquivos"] = files;
    result["historico"] = hist;
    result["versao"] = ver;
    result["spritesheet"] = meta;
    if (fromSpec) result["relatorio"] = report;
    result["comportamento"] = preset;
    return true;
}

} // namespace mg
