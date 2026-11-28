#include "Model3D.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <sstream>

#include "../core/Json.h"

namespace mg {

size_t Model3D::triangles() const {
    size_t n = 0;
    for (auto& p : parts) n += p.verts.size() / 3;
    return n;
}

namespace {

std::mutex g_mutex;
std::map<std::string, std::shared_ptr<const Model3D>> g_cache;
// Imagens embutidas: "model:<arquivo>#<n>" -> bytes
std::map<std::string, std::vector<unsigned char>> g_images;

bool readFile(const std::string& path, std::vector<unsigned char>& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    out.clear();
    unsigned char buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.insert(out.end(), buf, buf + n);
    std::fclose(f);
    return true;
}

std::string dirOf(const std::string& path) {
    size_t s = path.find_last_of('/');
    return s == std::string::npos ? std::string() : path.substr(0, s + 1);
}

std::string lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

bool decodeBase64(const std::string& in, std::vector<unsigned char>& out) {
    auto val = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+' || c == '-') return 62;
        if (c == '/' || c == '_') return 63;
        return -1;
    };
    out.clear();
    unsigned acc = 0;
    int bits = 0;
    for (char c : in) {
        if (c == '=') break;
        int v = val(c);
        if (v < 0) continue;
        acc = (acc << 6) | (unsigned)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back((unsigned char)((acc >> bits) & 0xFF));
        }
    }
    return true;
}

void finish(Model3D& m) {
    bool first = true;
    for (auto& p : m.parts) {
        // Normais ausentes (zero): normal da face.
        for (size_t i = 0; i + 2 < p.verts.size(); i += 3) {
            ModelVertex* v = &p.verts[i];
            if (v[0].normal.length() > 0.001f && v[1].normal.length() > 0.001f && v[2].normal.length() > 0.001f) continue;
            Vec3 n = (v[1].pos - v[0].pos).cross(v[2].pos - v[0].pos).normalized();
            for (int k = 0; k < 3; ++k) if (v[k].normal.length() <= 0.001f) v[k].normal = n;
        }
        for (auto& v : p.verts) {
            if (first) { m.min = m.max = v.pos; first = false; }
            m.min = Vec3(std::min(m.min.x, v.pos.x), std::min(m.min.y, v.pos.y), std::min(m.min.z, v.pos.z));
            m.max = Vec3(std::max(m.max.x, v.pos.x), std::max(m.max.y, v.pos.y), std::max(m.max.z, v.pos.z));
        }
    }
    m.parts.erase(std::remove_if(m.parts.begin(), m.parts.end(), [](const ModelPart& p) { return p.verts.empty(); }),
                  m.parts.end());
    if (m.error.empty() && m.parts.empty()) m.error = "o modelo não tem triângulos";
}

// ------------------------------------------------------------------ OBJ

struct ObjMaterial {
    Color color{1, 1, 1, 1};
    std::string texture;
};

void loadMtl(const std::string& path, std::map<std::string, ObjMaterial>& mats) {
    std::string text;
    if (!readTextFile(path, text)) return;
    std::istringstream in(text);
    std::string line, cur;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream ls(line);
        std::string key;
        ls >> key;
        if (key == "newmtl") {
            ls >> cur;
            mats[cur] = ObjMaterial();
        } else if (key == "Kd" && !cur.empty()) {
            ls >> mats[cur].color.r >> mats[cur].color.g >> mats[cur].color.b;
        } else if (key == "d" && !cur.empty()) {
            ls >> mats[cur].color.a;
        } else if (key == "map_Kd" && !cur.empty()) {
            // O nome do arquivo é o último campo (pode haver opções antes).
            std::string tok, last;
            while (ls >> tok) last = tok;
            std::replace(last.begin(), last.end(), '\\', '/');
            mats[cur].texture = dirOf(path) + last.substr(last.find_last_of('/') == std::string::npos ? 0 : last.find_last_of('/') + 1);
        }
    }
}

void loadObj(const std::string& path, Model3D& m) {
    std::string text;
    if (!readTextFile(path, text)) { m.error = "não foi possível ler " + path; return; }
    std::vector<Vec3> pos, nrm;
    std::vector<std::pair<float, float>> uv;
    std::map<std::string, ObjMaterial> mats;
    std::map<std::string, size_t> partOf;
    size_t cur = 0;
    m.parts.push_back(ModelPart());
    std::istringstream in(text);
    std::string line;
    auto idx = [](int i, size_t n) -> int { return i > 0 ? i - 1 : (i < 0 ? (int)n + i : -1); };
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream ls(line);
        std::string key;
        ls >> key;
        if (key == "v") { Vec3 p; ls >> p.x >> p.y >> p.z; pos.push_back(p); }
        else if (key == "vn") { Vec3 p; ls >> p.x >> p.y >> p.z; nrm.push_back(p.normalized()); }
        else if (key == "vt") { float u = 0, v = 0; ls >> u >> v; uv.push_back({u, 1.f - v}); }
        else if (key == "mtllib") {
            std::string f;
            std::getline(ls, f);
            f.erase(0, f.find_first_not_of(' '));
            loadMtl(dirOf(path) + f, mats);
        } else if (key == "usemtl") {
            std::string name;
            ls >> name;
            auto it = partOf.find(name);
            if (it == partOf.end()) {
                ModelPart p;
                if (mats.count(name)) { p.color = mats[name].color; p.texture = mats[name].texture; }
                m.parts.push_back(p);
                cur = m.parts.size() - 1;
                partOf[name] = cur;
            } else {
                cur = it->second;
            }
        } else if (key == "f") {
            std::vector<ModelVertex> face;
            std::string tok;
            while (ls >> tok) {
                int vi = 0, ti = 0, ni = 0;
                // v, v/t, v//n, v/t/n
                const char* s = tok.c_str();
                vi = std::atoi(s);
                const char* a = std::strchr(s, '/');
                if (a) {
                    if (a[1] != '/') ti = std::atoi(a + 1);
                    const char* b = std::strchr(a + 1, '/');
                    if (b) ni = std::atoi(b + 1);
                }
                ModelVertex v;
                int pi = idx(vi, pos.size()), t = idx(ti, uv.size()), n = idx(ni, nrm.size());
                if (pi < 0 || pi >= (int)pos.size()) continue;
                v.pos = pos[(size_t)pi];
                if (t >= 0 && t < (int)uv.size()) { v.u = uv[(size_t)t].first; v.v = uv[(size_t)t].second; }
                if (n >= 0 && n < (int)nrm.size()) v.normal = nrm[(size_t)n];
                face.push_back(v);
            }
            // Polígono -> leque de triângulos.
            for (size_t k = 1; k + 1 < face.size(); ++k) {
                m.parts[cur].verts.push_back(face[0]);
                m.parts[cur].verts.push_back(face[k]);
                m.parts[cur].verts.push_back(face[k + 1]);
            }
        }
    }
}

// ------------------------------------------------------------------ glTF

Mat4 nodeMatrix(const Json& node) {
    const Json& mm = node.get("matrix");
    if (mm.isArray() && mm.size() == 16) {
        Mat4 r{};
        for (int i = 0; i < 16; ++i) r.m[i] = (float)mm[(size_t)i].num();
        return r;
    }
    Mat4 t = Mat4::identity(), rot = Mat4::identity(), s = Mat4::identity();
    const Json& tr = node.get("translation");
    if (tr.size() == 3) { t.m[12] = (float)tr[0].num(); t.m[13] = (float)tr[1].num(); t.m[14] = (float)tr[2].num(); }
    const Json& q = node.get("rotation");
    if (q.size() == 4) {
        float x = (float)q[0].num(), y = (float)q[1].num(), z = (float)q[2].num(), w = (float)q[3].num();
        rot.m[0] = 1 - 2 * (y * y + z * z); rot.m[1] = 2 * (x * y + z * w);     rot.m[2] = 2 * (x * z - y * w);
        rot.m[4] = 2 * (x * y - z * w);     rot.m[5] = 1 - 2 * (x * x + z * z); rot.m[6] = 2 * (y * z + x * w);
        rot.m[8] = 2 * (x * z + y * w);     rot.m[9] = 2 * (y * z - x * w);     rot.m[10] = 1 - 2 * (x * x + y * y);
    }
    const Json& sc = node.get("scale");
    if (sc.size() == 3) { s.m[0] = (float)sc[0].num(); s.m[5] = (float)sc[1].num(); s.m[10] = (float)sc[2].num(); }
    return t * rot * s;
}

struct Gltf {
    Json doc;
    std::vector<std::vector<unsigned char>> buffers;
    std::string path, dir;
    std::string err;

    // Lê um acessor como floats (n componentes por elemento) ou como índices.
    bool accessor(int index, std::vector<float>& out, int& comps) {
        const Json& acc = doc.get("accessors")[(size_t)index];
        static const std::map<std::string, int> kComps = {{"SCALAR", 1}, {"VEC2", 2}, {"VEC3", 3}, {"VEC4", 4}};
        auto it = kComps.find(acc.getStr("type"));
        if (it == kComps.end()) { err = "tipo de acessor não suportado: " + acc.getStr("type"); return false; }
        comps = it->second;
        int count = acc.getInt("count");
        int ct = acc.getInt("componentType");
        bool normalized = acc.getBool("normalized", false);
        int csize = ct == 5126 || ct == 5125 ? 4 : ct == 5123 || ct == 5122 ? 2 : 1;
        out.assign((size_t)count * comps, 0.f);
        if (!acc.has("bufferView")) return true;  // acessor esparso/vazio: zeros
        const Json& view = doc.get("bufferViews")[(size_t)acc.getInt("bufferView")];
        size_t b = (size_t)view.getInt("buffer");
        if (b >= buffers.size()) { err = "buffer inexistente"; return false; }
        const std::vector<unsigned char>& buf = buffers[b];
        size_t base = (size_t)view.getInt("byteOffset") + (size_t)acc.getInt("byteOffset");
        size_t stride = (size_t)view.getInt("byteStride", 0);
        if (!stride) stride = (size_t)(csize * comps);
        for (int i = 0; i < count; ++i) {
            for (int c = 0; c < comps; ++c) {
                size_t o = base + (size_t)i * stride + (size_t)(c * csize);
                if (o + (size_t)csize > buf.size()) { err = "dados do modelo incompletos"; return false; }
                float v = 0;
                switch (ct) {
                    case 5126: std::memcpy(&v, &buf[o], 4); break;
                    case 5125: { uint32_t x; std::memcpy(&x, &buf[o], 4); v = (float)x; break; }
                    case 5123: { uint16_t x; std::memcpy(&x, &buf[o], 2); v = normalized ? x / 65535.f : (float)x; break; }
                    case 5122: { int16_t x; std::memcpy(&x, &buf[o], 2); v = normalized ? std::max(x / 32767.f, -1.f) : (float)x; break; }
                    case 5121: v = normalized ? buf[o] / 255.f : (float)buf[o]; break;
                    case 5120: v = normalized ? std::max((signed char)buf[o] / 127.f, -1.f) : (float)(signed char)buf[o]; break;
                    default: err = "tipo numérico não suportado"; return false;
                }
                out[(size_t)i * comps + c] = v;
            }
        }
        return true;
    }

    std::string imagePath(int imageIndex) {
        const Json& img = doc.get("images")[(size_t)imageIndex];
        std::string uri = img.getStr("uri");
        std::string key = "model:" + path + "#" + std::to_string(imageIndex);
        if (!uri.empty() && uri.compare(0, 5, "data:") != 0) return dir + uri;   // arquivo ao lado
        std::vector<unsigned char> bytes;
        if (!uri.empty()) {
            size_t comma = uri.find(',');
            if (comma != std::string::npos) decodeBase64(uri.substr(comma + 1), bytes);
        } else if (img.has("bufferView")) {
            const Json& view = doc.get("bufferViews")[(size_t)img.getInt("bufferView")];
            size_t b = (size_t)view.getInt("buffer");
            if (b < buffers.size()) {
                size_t off = (size_t)view.getInt("byteOffset"), len = (size_t)view.getInt("byteLength");
                if (off + len <= buffers[b].size()) bytes.assign(buffers[b].begin() + (long)off, buffers[b].begin() + (long)(off + len));
            }
        }
        if (bytes.empty()) return "";
        g_images[key] = std::move(bytes);
        return key;
    }

    void addNode(int ni, const Mat4& parent, Model3D& m, int depth) {
        if (depth > 64) return;
        const Json& node = doc.get("nodes")[(size_t)ni];
        Mat4 world = parent * nodeMatrix(node);
        if (node.has("mesh")) addMesh(node.getInt("mesh"), world, m);
        for (auto& c : node.get("children").items()) addNode(c.integer(), world, m, depth + 1);
    }

    void addMesh(int mi, const Mat4& world, Model3D& m) {
        const Json& mesh = doc.get("meshes")[(size_t)mi];
        for (auto& prim : mesh.get("primitives").items()) {
            if (prim.getInt("mode", 4) != 4) continue;   // só triângulos
            const Json& attrs = prim.get("attributes");
            if (!attrs.has("POSITION")) continue;
            std::vector<float> P, N, T, I;
            int pc = 0, nc = 0, tc = 0, ic = 0;
            if (!accessor(attrs.getInt("POSITION"), P, pc) || pc != 3) return;
            if (attrs.has("NORMAL") && !accessor(attrs.getInt("NORMAL"), N, nc)) return;
            if (attrs.has("TEXCOORD_0") && !accessor(attrs.getInt("TEXCOORD_0"), T, tc)) return;
            if (prim.has("indices") && !accessor(prim.getInt("indices"), I, ic)) return;
            ModelPart part;
            if (prim.has("material")) {
                const Json& mat = doc.get("materials")[(size_t)prim.getInt("material")];
                const Json& pbr = mat.get("pbrMetallicRoughness");
                const Json& bc = pbr.get("baseColorFactor");
                if (bc.size() == 4) part.color = Color((float)bc[0].num(), (float)bc[1].num(), (float)bc[2].num(), (float)bc[3].num());
                if (pbr.get("baseColorTexture").has("index")) {
                    const Json& tex = doc.get("textures")[(size_t)pbr.get("baseColorTexture").getInt("index")];
                    if (tex.has("source")) part.texture = imagePath(tex.getInt("source"));
                }
            }
            size_t nverts = P.size() / 3;
            auto vertex = [&](size_t k) {
                ModelVertex v;
                float o[4];
                world.transform(Vec3(P[k * 3], P[k * 3 + 1], P[k * 3 + 2]), o);
                v.pos = Vec3(o[0], o[1], o[2]);
                if (nc == 3 && k * 3 + 2 < N.size()) {
                    Vec3 n(N[k * 3], N[k * 3 + 1], N[k * 3 + 2]);
                    // Só a rotação/escala (sem translação): matriz sem a última coluna.
                    v.normal = Vec3(world.m[0] * n.x + world.m[4] * n.y + world.m[8] * n.z,
                                    world.m[1] * n.x + world.m[5] * n.y + world.m[9] * n.z,
                                    world.m[2] * n.x + world.m[6] * n.y + world.m[10] * n.z).normalized();
                }
                if (tc >= 2 && k * tc + 1 < T.size()) { v.u = T[k * tc]; v.v = T[k * tc + 1]; }
                return v;
            };
            if (!I.empty()) {
                for (size_t i = 0; i + 2 < I.size(); i += 3)
                    for (int c = 0; c < 3; ++c) {
                        size_t k = (size_t)I[i + (size_t)c];
                        if (k < nverts) part.verts.push_back(vertex(k));
                    }
            } else {
                for (size_t k = 0; k + 2 < nverts + 2 && k < nverts; ++k) part.verts.push_back(vertex(k));
                part.verts.resize(part.verts.size() / 3 * 3);
            }
            m.parts.push_back(std::move(part));
        }
    }
};

void loadGltf(const std::string& path, Model3D& m) {
    std::vector<unsigned char> data;
    if (!readFile(path, data)) { m.error = "não foi possível ler " + path; return; }
    Gltf g;
    g.path = path;
    g.dir = dirOf(path);
    std::string jsonText;
    std::vector<unsigned char> bin;
    if (data.size() >= 12 && std::memcmp(data.data(), "glTF", 4) == 0) {
        uint32_t version = 0;
        std::memcpy(&version, &data[4], 4);
        if (version != 2) { m.error = "só glTF 2.0 é suportado"; return; }
        size_t pos = 12;
        while (pos + 8 <= data.size()) {
            uint32_t len = 0, type = 0;
            std::memcpy(&len, &data[pos], 4);
            std::memcpy(&type, &data[pos + 4], 4);
            if (pos + 8 + len > data.size()) break;
            if (type == 0x4E4F534A) jsonText.assign((const char*)&data[pos + 8], len);
            else if (type == 0x004E4942) bin.assign(data.begin() + (long)(pos + 8), data.begin() + (long)(pos + 8 + len));
            pos += 8 + len;
        }
    } else {
        jsonText.assign((const char*)data.data(), data.size());
    }
    std::string perr;
    g.doc = Json::parse(jsonText, &perr);
    if (!perr.empty() || !g.doc.isObject()) { m.error = "JSON do glTF inválido: " + perr; return; }
    if (g.doc.get("extensionsRequired").size() > 0)
        m.error = "o modelo exige extensões não suportadas (ex.: compressão Draco): " + g.doc.get("extensionsRequired").dump();
    if (!m.error.empty()) return;
    for (auto& b : g.doc.get("buffers").items()) {
        std::vector<unsigned char> bytes;
        std::string uri = b.getStr("uri");
        if (uri.empty()) bytes = bin;   // buffer 0 do .glb
        else if (uri.compare(0, 5, "data:") == 0) decodeBase64(uri.substr(uri.find(',') + 1), bytes);
        else if (!readFile(g.dir + uri, bytes)) { m.error = "arquivo de dados não encontrado: " + uri; return; }
        g.buffers.push_back(std::move(bytes));
    }
    int scene = g.doc.getInt("scene", 0);
    const Json& scenes = g.doc.get("scenes");
    Mat4 id = Mat4::identity();
    if (scenes.size() > 0) {
        for (auto& n : scenes[(size_t)std::min(scene, (int)scenes.size() - 1)].get("nodes").items()) g.addNode(n.integer(), id, m, 0);
    } else {
        for (size_t i = 0; i < g.doc.get("meshes").size(); ++i) g.addMesh((int)i, id, m);
    }
    if (!g.err.empty()) m.error = g.err;
}

} // namespace

std::shared_ptr<const Model3D> loadModel(const std::string& path) {
    std::lock_guard<std::mutex> l(g_mutex);
    auto it = g_cache.find(path);
    if (it != g_cache.end()) return it->second;
    auto m = std::make_shared<Model3D>();
    std::string ext = lower(path.substr(path.find_last_of('.') == std::string::npos ? path.size() : path.find_last_of('.')));
    if (ext == ".obj") loadObj(path, *m);
    else if (ext == ".glb" || ext == ".gltf") loadGltf(path, *m);
    else m->error = "formato não suportado (use .glb, .gltf ou .obj): " + path;
    finish(*m);
    g_cache[path] = m;
    return m;
}

void clearModelCache() {
    std::lock_guard<std::mutex> l(g_mutex);
    g_cache.clear();
    g_images.clear();
}

bool modelEmbeddedImage(const std::string& key, std::vector<unsigned char>& bytes) {
    std::lock_guard<std::mutex> l(g_mutex);
    auto it = g_images.find(key);
    if (it == g_images.end()) return false;
    bytes = it->second;
    return true;
}

} // namespace mg
