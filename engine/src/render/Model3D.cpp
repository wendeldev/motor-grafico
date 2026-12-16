#include "Model3D.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <array>
#include <map>
#include <mutex>
#include <condition_variable>
#include <set>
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
std::set<std::string> g_loading;              // modelos sendo lidos agora
std::condition_variable g_loadingCv;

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
    // Normais ausentes (zero) nos dados do arquivo: normal da face.
    for (auto& rp : m.raw) {
        auto& vs = rp.part.verts;
        for (size_t i = 0; i + 2 < vs.size(); i += 3) {
            ModelVertex* v = &vs[i];
            if (v[0].normal.length() > 0.001f && v[1].normal.length() > 0.001f && v[2].normal.length() > 0.001f) continue;
            Vec3 n = (v[1].pos - v[0].pos).cross(v[2].pos - v[0].pos).normalized();
            for (int k = 0; k < 3; ++k) if (v[k].normal.length() <= 0.001f) v[k].normal = n;
        }
    }
    // Tangentes (para o mapa de normais): pelas coordenadas de textura de cada triângulo, se o arquivo não trouxe.
    for (auto& rp : m.raw) {
        if (rp.hasTangents) continue;
        auto& vs = rp.part.verts;
        for (size_t i = 0; i + 2 < vs.size(); i += 3) {
            ModelVertex* v = &vs[i];
            Vec3 e1 = v[1].pos - v[0].pos, e2 = v[2].pos - v[0].pos;
            float du1 = v[1].u - v[0].u, dv1 = v[1].v - v[0].v, du2 = v[2].u - v[0].u, dv2 = v[2].v - v[0].v;
            float det = du1 * dv2 - du2 * dv1;
            Vec3 t = std::fabs(det) > 1e-12f ? (e1 * dv2 - e2 * dv1) * (1.f / det) : e1;
            Vec3 b = std::fabs(det) > 1e-12f ? (e2 * du1 - e1 * du2) * (1.f / det) : e2;
            for (int k = 0; k < 3; ++k) {
                Vec3 n = v[k].normal;
                Vec3 tk = (t - n * n.dot(t));
                if (tk.length() < 1e-8f) tk = std::fabs(n.x) < 0.9f ? Vec3(1, 0, 0).cross(n) : Vec3(0, 1, 0).cross(n);
                v[k].tangent = tk.normalized();
                // Convenção do glTF: verde do mapa de normais = "para cima" na imagem (v diminuindo).
                v[k].tw = n.cross(v[k].tangent).dot(b) > 0 ? -1.f : 1.f;
            }
        }
    }
    m.pose(-1, 0, false, m.parts);   // pose de repouso
    bool first = true;
    for (auto& p : m.parts) {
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

void loadObjParts(const std::string& path, Model3D& m);

void loadObj(const std::string& path, Model3D& m) {
    loadObjParts(path, m);
    for (auto& p : m.parts) {
        ModelRawPart rp;
        rp.part = std::move(p);
        m.raw.push_back(std::move(rp));
    }
    m.parts.clear();
}

void loadObjParts(const std::string& path, Model3D& m) {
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

// ------------------------------------------------------------------ pose

Mat4 trs(const Vec3& t, const float q[4], const Vec3& sc) {
    Mat4 m = Mat4::identity();
    float x = q[0], y = q[1], z = q[2], w = q[3];
    m.m[0] = (1 - 2 * (y * y + z * z)) * sc.x; m.m[1] = 2 * (x * y + z * w) * sc.x;       m.m[2] = 2 * (x * z - y * w) * sc.x;
    m.m[4] = 2 * (x * y - z * w) * sc.y;       m.m[5] = (1 - 2 * (x * x + z * z)) * sc.y; m.m[6] = 2 * (y * z + x * w) * sc.y;
    m.m[8] = 2 * (x * z + y * w) * sc.z;       m.m[9] = 2 * (y * z - x * w) * sc.z;       m.m[10] = (1 - 2 * (x * x + y * y)) * sc.z;
    m.m[12] = t.x; m.m[13] = t.y; m.m[14] = t.z;
    return m;
}

void slerp(const float* a, const float* b, float t, float* out) {
    float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    float bb[4] = {b[0], b[1], b[2], b[3]};
    if (d < 0) { d = -d; for (float& v : bb) v = -v; }
    float k0 = 1 - t, k1 = t;
    if (d < 0.9995f) {
        float th = std::acos(std::min(1.f, d)), sn = std::sin(th);
        k0 = std::sin((1 - t) * th) / sn;
        k1 = std::sin(t * th) / sn;
    }
    float l = 0;
    for (int i = 0; i < 4; ++i) { out[i] = a[i] * k0 + bb[i] * k1; l += out[i] * out[i]; }
    l = std::sqrt(l);
    if (l > 0) for (int i = 0; i < 4; ++i) out[i] /= l;
}

// Valor do canal no instante t (3 componentes; 4 para rotação).
void sampleChannel(const ModelAnimChannel& c, float t, float* out) {
    int n = c.comps;
    size_t keys = c.times.size();
    if (!keys) return;
    // Cúbica: os valores vêm em trincas (tangente de entrada, valor, tangente de saída); usamos o valor.
    int stride = c.interp == 2 ? 3 : 1, mid = c.interp == 2 ? 1 : 0;
    if (c.values.size() < keys * (size_t)stride * (size_t)n) return;
    auto val = [&](size_t k, int i) { return c.values[(k * (size_t)stride + (size_t)mid) * (size_t)n + (size_t)i]; };
    if (t <= c.times[0] || keys == 1) { for (int i = 0; i < n; ++i) out[i] = val(0, i); return; }
    if (t >= c.times[keys - 1]) { for (int i = 0; i < n; ++i) out[i] = val(keys - 1, i); return; }
    size_t k = (size_t)(std::upper_bound(c.times.begin(), c.times.end(), t) - c.times.begin()) - 1;
    float t0 = c.times[k], t1 = c.times[k + 1];
    float f = t1 > t0 ? (t - t0) / (t1 - t0) : 0;
    if (c.interp == 1) f = 0;   // degrau
    float a[4] = {0, 0, 0, 1}, b[4] = {0, 0, 0, 1};
    if (c.path == 1) for (int i = 0; i < 4; ++i) { a[i] = val(k, i); b[i] = val(k + 1, i); }
    if (c.path == 1) { slerp(a, b, f, out); return; }
    for (int i = 0; i < n; ++i) out[i] = val(k, i) + (val(k + 1, i) - val(k, i)) * f;
}

} // namespace

int Model3D::findAnimation(const std::string& name) const {
    for (size_t i = 0; i < animations.size(); ++i) if (animations[i].name == name) return (int)i;
    return -1;
}

int Model3D::animationForState(const std::string& state, const std::string& chosen) const {
    if (!chosen.empty()) return findAnimation(chosen);
    static const std::map<std::string, std::vector<std::string>> words = {
        {"idle", {"idle", "parado", "stand"}}, {"walk", {"walk", "run", "anda", "corr", "caminh"}},
        {"jump", {"jump", "pulo", "pula", "pular", "salt"}}, {"fall", {"fall", "jump", "cai", "pul"}},
        {"attack", {"attack", "punch", "sword", "slash", "ataq", "atac", "golpe"}},
        {"hurt", {"hit", "hurt", "damage", "dano", "ferid"}}, {"climb", {"climb", "subi", "escada"}}};
    auto it = words.find(state);
    if (it == words.end()) return -1;
    for (auto& w : it->second)
        for (size_t i = 0; i < animations.size(); ++i)
            if (lower(animations[i].name).find(w) != std::string::npos) return (int)i;
    // Parado sem nome reconhecível: se o modelo tem uma única animação (ex.: moeda girando), usa ela.
    if (state == "idle") return animations.size() == 1 ? 0 : -1;
    if (state == "walk") return -1;
    return animationForState("idle", "");   // sem animação própria: usa a de parado
}

bool Model3D::hasMorphs() const {
    for (auto& rp : raw) if (!rp.morphPos.empty()) return true;
    return false;
}

std::vector<std::string> Model3D::morphTargetNames() const {
    std::vector<std::string> names;
    for (auto& rp : raw)
        for (size_t k = 0; k < rp.morphPos.size(); ++k) {
            std::string n = k < rp.morphNames.size() && !rp.morphNames[k].empty() ? rp.morphNames[k] : "alvo " + std::to_string(k + 1);
            if (std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
        }
    return names;
}

void Model3D::pose(int anim, float time, bool loop, std::vector<ModelPart>& out, const std::map<std::string, float>* morphs) const {
    // 1) Transformações locais (com a animação aplicada) e globais de cada nó.
    std::vector<Vec3> T(nodes.size()), S(nodes.size());
    std::vector<std::array<float, 4>> R(nodes.size());
    for (size_t i = 0; i < nodes.size(); ++i) {
        T[i] = nodes[i].t;
        S[i] = nodes[i].s;
        for (int k = 0; k < 4; ++k) R[i][(size_t)k] = nodes[i].r[k];
    }
    std::vector<char> animated(nodes.size(), 0);
    std::vector<std::vector<float>> MW(nodes.size());   // pesos de morph por nó
    for (size_t i = 0; i < nodes.size(); ++i) MW[i] = nodes[i].weights;
    if (anim >= 0 && anim < (int)animations.size()) {
        const ModelAnimation& a = animations[(size_t)anim];
        float t = time;
        if (a.duration > 0) t = loop ? std::fmod(std::max(0.f, time), a.duration) : std::min(std::max(0.f, time), a.duration);
        for (const ModelAnimChannel& c : a.channels) {
            if (c.node < 0 || c.node >= (int)nodes.size()) continue;
            size_t n = (size_t)c.node;
            if (c.path == 3) {
                MW[n].assign((size_t)c.comps, 0.f);
                sampleChannel(c, t, MW[n].data());
                continue;
            }
            float v[4] = {0, 0, 0, 1};
            sampleChannel(c, t, v);
            if (c.path == 0) T[n] = Vec3(v[0], v[1], v[2]);
            else if (c.path == 1) for (int k = 0; k < 4; ++k) R[n][(size_t)k] = v[k];
            else S[n] = Vec3(v[0], v[1], v[2]);
            animated[n] = 1;
        }
    }
    std::vector<Mat4> world(nodes.size(), Mat4::identity());
    std::vector<char> done(nodes.size(), 0);
    // Pais antes dos filhos (a ordem do arquivo nem sempre garante isso).
    for (size_t pass = 0; pass <= nodes.size(); ++pass) {
        bool pending = false;
        for (size_t i = 0; i < nodes.size(); ++i) {
            if (done[i]) continue;
            int p = nodes[i].parent;
            if (p >= 0 && !done[(size_t)p]) { pending = true; continue; }
            Mat4 local = nodes[i].useMatrix && !animated[i] ? nodes[i].matrix : trs(T[i], R[i].data(), S[i]);
            world[i] = p >= 0 ? world[(size_t)p] * local : local;
            done[i] = 1;
        }
        if (!pending) break;
    }
    // 2) Vértices: esqueleto (soma ponderada das juntas) ou transformação do nó.
    out.resize(raw.size());
    for (size_t pi = 0; pi < raw.size(); ++pi) {
        const ModelRawPart& rp = raw[pi];
        ModelPart& dst = out[pi];
        dst.color = rp.part.color;
        dst.texture = rp.part.texture;
        dst.mat = rp.part.mat;
        dst.verts.resize(rp.part.verts.size());
        std::vector<Mat4> jm;
        const ModelSkin* sk = rp.skin >= 0 && rp.skin < (int)skins.size() ? &skins[(size_t)rp.skin] : nullptr;
        if (sk) {
            jm.resize(sk->joints.size());
            for (size_t j = 0; j < sk->joints.size(); ++j) {
                int jn = sk->joints[j];
                Mat4 jw = jn >= 0 && jn < (int)world.size() ? world[(size_t)jn] : Mat4::identity();
                jm[j] = j < sk->inverseBind.size() ? jw * sk->inverseBind[j] : jw;
            }
        }
        Mat4 nodeM = rp.node >= 0 && rp.node < (int)world.size() ? world[(size_t)rp.node] : Mat4::identity();
        // Pesos de morph desta malha: animação/nó > padrão da malha; os nomeados em "morphs" substituem.
        std::vector<float> mw;
        if (!rp.morphPos.empty()) {
            mw = rp.morphDefault;
            if (rp.node >= 0 && rp.node < (int)MW.size() && MW[(size_t)rp.node].size() == rp.morphPos.size()) mw = MW[(size_t)rp.node];
            mw.resize(rp.morphPos.size(), 0.f);
            if (morphs)
                for (size_t k = 0; k < rp.morphNames.size() && k < mw.size(); ++k) {
                    auto it = morphs->find(rp.morphNames[k]);
                    if (it != morphs->end()) mw[k] = it->second;
                }
        }
        bool anyMorph = false;
        for (float x : mw) anyMorph = anyMorph || x != 0;
        for (size_t v = 0; v < rp.part.verts.size(); ++v) {
            ModelVertex morphed;
            if (anyMorph) {
                morphed = rp.part.verts[v];
                Vec3 dn(0, 0, 0);
                for (size_t k = 0; k < mw.size(); ++k) {
                    if (mw[k] == 0) continue;
                    if (v < rp.morphPos[k].size()) morphed.pos = morphed.pos + rp.morphPos[k][v] * mw[k];
                    if (k < rp.morphNrm.size() && v < rp.morphNrm[k].size()) dn = dn + rp.morphNrm[k][v] * mw[k];
                }
                if (dn.length() > 0) morphed.normal = (morphed.normal + dn).normalized();
            }
            const ModelVertex& src = anyMorph ? morphed : rp.part.verts[v];
            Mat4 M = nodeM;
            if (sk && rp.joints.size() >= (v + 1) * 4) {
                Mat4 acc{};
                float wsum = 0;
                for (int k = 0; k < 4; ++k) {
                    float w = rp.weights[v * 4 + (size_t)k];
                    int j = rp.joints[v * 4 + (size_t)k];
                    if (w <= 0 || j < 0 || j >= (int)jm.size()) continue;
                    for (int e = 0; e < 16; ++e) acc.m[e] += jm[(size_t)j].m[e] * w;
                    wsum += w;
                }
                if (wsum > 0) M = acc;
            }
            float o[4];
            M.transform(src.pos, o);
            ModelVertex& d = dst.verts[v];
            d = src;
            d.pos = Vec3(o[0], o[1], o[2]);
            const Vec3& n = src.normal;
            d.normal = Vec3(M.m[0] * n.x + M.m[4] * n.y + M.m[8] * n.z, M.m[1] * n.x + M.m[5] * n.y + M.m[9] * n.z,
                            M.m[2] * n.x + M.m[6] * n.y + M.m[10] * n.z).normalized();
            const Vec3& tg = src.tangent;
            d.tangent = Vec3(M.m[0] * tg.x + M.m[4] * tg.y + M.m[8] * tg.z, M.m[1] * tg.x + M.m[5] * tg.y + M.m[9] * tg.z,
                             M.m[2] * tg.x + M.m[6] * tg.y + M.m[10] * tg.z).normalized();
        }
    }
}

namespace {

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
        static const std::map<std::string, int> kComps = {{"SCALAR", 1}, {"VEC2", 2}, {"VEC3", 3}, {"VEC4", 4}, {"MAT4", 16}};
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
        std::lock_guard<std::mutex> l(g_mutex);   // o modelo pode estar sendo lido em segundo plano
        g_images[key] = std::move(bytes);
        return key;
    }

    void addNode(int ni, const Mat4& parent, Model3D& m, int depth) {
        if (depth > 64) return;
        const Json& node = doc.get("nodes")[(size_t)ni];
        if (node.has("mesh")) addMesh(node.getInt("mesh"), Mat4::identity(), m, ni, node.getInt("skin", -1));
        for (auto& c : node.get("children").items()) addNode(c.integer(), parent, m, depth + 1);
    }

    // Nós, esqueletos e animações (a malha é guardada no espaço do nó e posada depois).
    void readStructure(Model3D& m) {
        const Json& nodes = doc.get("nodes");
        m.nodes.resize(nodes.size());
        for (size_t i = 0; i < nodes.size(); ++i) {
            const Json& n = nodes[i];
            ModelNode& d = m.nodes[i];
            if (n.get("matrix").size() == 16) { d.useMatrix = true; d.matrix = nodeMatrix(n); }
            const Json& t = n.get("translation");
            if (t.size() == 3) d.t = Vec3((float)t[0].num(), (float)t[1].num(), (float)t[2].num());
            const Json& r = n.get("rotation");
            if (r.size() == 4) for (int k = 0; k < 4; ++k) d.r[k] = (float)r[(size_t)k].num();
            const Json& sc = n.get("scale");
            if (sc.size() == 3) d.s = Vec3((float)sc[0].num(), (float)sc[1].num(), (float)sc[2].num());
            for (auto& wv : n.get("weights").items()) d.weights.push_back((float)wv.num());
        }
        for (size_t i = 0; i < nodes.size(); ++i)
            for (auto& c : nodes[i].get("children").items())
                if (c.integer() >= 0 && c.integer() < (int)m.nodes.size()) m.nodes[(size_t)c.integer()].parent = (int)i;
        for (auto& sk : doc.get("skins").items()) {
            ModelSkin s;
            for (auto& j : sk.get("joints").items()) s.joints.push_back(j.integer());
            if (sk.has("inverseBindMatrices")) {
                std::vector<float> ib;
                int c = 0;
                if (accessor(sk.getInt("inverseBindMatrices"), ib, c) && c == 16) {
                    for (size_t k = 0; k + 16 <= ib.size(); k += 16) {
                        Mat4 mm{};
                        for (int e = 0; e < 16; ++e) mm.m[e] = ib[k + (size_t)e];
                        s.inverseBind.push_back(mm);
                    }
                }
            }
            m.skins.push_back(s);
        }
        int idx = 0;
        for (auto& an : doc.get("animations").items()) {
            ModelAnimation a;
            a.name = an.getStr("name", "animação " + std::to_string(idx + 1));
            ++idx;
            const Json& samplers = an.get("samplers");
            for (auto& ch : an.get("channels").items()) {
                const Json& target = ch.get("target");
                std::string path = target.getStr("path");
                if (path != "translation" && path != "rotation" && path != "scale" && path != "weights") continue;
                int si = ch.getInt("sampler", -1);
                if (si < 0 || si >= (int)samplers.size()) continue;
                const Json& smp = samplers[(size_t)si];
                ModelAnimChannel c;
                c.node = target.getInt("node", -1);
                c.path = path == "translation" ? 0 : path == "rotation" ? 1 : path == "scale" ? 2 : 3;
                std::string in = smp.getStr("interpolation", "LINEAR");
                c.interp = in == "STEP" ? 1 : in == "CUBICSPLINE" ? 2 : 0;
                int n1 = 0, n2 = 0;
                if (!accessor(smp.getInt("input"), c.times, n1) || !accessor(smp.getInt("output"), c.values, n2)) continue;
                c.comps = c.path == 1 ? 4 : 3;
                if (c.path == 3) {
                    size_t stride = c.interp == 2 ? 3 : 1;
                    if (c.times.empty() || c.values.size() % (c.times.size() * stride) != 0) continue;
                    c.comps = (int)(c.values.size() / (c.times.size() * stride));
                    if (c.comps <= 0) continue;
                }
                if (!c.times.empty()) a.duration = std::max(a.duration, c.times.back());
                a.channels.push_back(std::move(c));
            }
            m.animations.push_back(std::move(a));
        }
        err.clear();   // falhas em partes opcionais (ex.: uma animação) não impedem o modelo de abrir
    }

    void addMesh(int mi, const Mat4& world, Model3D& m, int nodeIndex = -1, int skin = -1) {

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
            std::vector<float> TG;
            int tgc = 0;
            if (attrs.has("TANGENT") && (!accessor(attrs.getInt("TANGENT"), TG, tgc) || tgc != 4)) TG.clear();
            std::vector<float> J, W;
            int jc = 0, wc = 0;
            if (skin >= 0 && attrs.has("JOINTS_0") && attrs.has("WEIGHTS_0")) {
                if (!accessor(attrs.getInt("JOINTS_0"), J, jc) || !accessor(attrs.getInt("WEIGHTS_0"), W, wc) || jc != 4 || wc != 4) {
                    J.clear();
                    W.clear();
                }
            }
            ModelRawPart rp;
            rp.node = nodeIndex;
            rp.skin = J.empty() ? -1 : skin;
            // Morph targets: deslocamentos (no espaço da malha) de posição e normal por alvo.
            std::vector<std::vector<float>> TP, TN;
            for (auto& tg : prim.get("targets").items()) {
                std::vector<float> dp, dn;
                int c1 = 0, c2 = 0;
                if (tg.has("POSITION") && (!accessor(tg.getInt("POSITION"), dp, c1) || c1 != 3)) dp.clear();
                if (tg.has("NORMAL") && (!accessor(tg.getInt("NORMAL"), dn, c2) || c2 != 3)) dn.clear();
                dp.resize(P.size(), 0.f);
                if (!dn.empty()) dn.resize(P.size(), 0.f);
                TP.push_back(std::move(dp));
                TN.push_back(std::move(dn));
            }
            err.clear();
            rp.morphPos.resize(TP.size());
            rp.morphNrm.resize(TP.size());
            for (auto& wv : mesh.get("weights").items()) rp.morphDefault.push_back((float)wv.num());
            rp.morphDefault.resize(TP.size(), 0.f);
            for (auto& nm : mesh.get("extras").get("targetNames").items()) rp.morphNames.push_back(nm.str());
            for (size_t k = rp.morphNames.size(); k < TP.size(); ++k) rp.morphNames.push_back("alvo " + std::to_string(k + 1));
            rp.morphNames.resize(TP.size());
            ModelPart part;
            part.mat.pbr = true;
            if (prim.has("material")) {
                const Json& mat = doc.get("materials")[(size_t)prim.getInt("material")];
                const Json& pbr = mat.get("pbrMetallicRoughness");
                const Json& bc = pbr.get("baseColorFactor");
                if (bc.size() == 4) part.color = Color((float)bc[0].num(), (float)bc[1].num(), (float)bc[2].num(), (float)bc[3].num());
                auto texOf = [&](const Json& ref) -> std::string {
                    if (!ref.has("index")) return "";
                    int ti = ref.getInt("index");
                    if (ti < 0 || ti >= (int)doc.get("textures").size()) return "";
                    const Json& tex = doc.get("textures")[(size_t)ti];
                    return tex.has("source") ? imagePath(tex.getInt("source")) : "";
                };
                part.texture = texOf(pbr.get("baseColorTexture"));
                ModelMaterial& mt = part.mat;
                mt.metallic = (float)pbr.getNum("metallicFactor", 1);
                mt.roughness = (float)pbr.getNum("roughnessFactor", 1);
                mt.mrTexture = texOf(pbr.get("metallicRoughnessTexture"));
                mt.normalTexture = texOf(mat.get("normalTexture"));
                mt.normalScale = (float)mat.get("normalTexture").getNum("scale", 1);
                mt.emissiveTexture = texOf(mat.get("emissiveTexture"));
                mt.occlusionTexture = texOf(mat.get("occlusionTexture"));
                mt.occlusionStrength = (float)mat.get("occlusionTexture").getNum("strength", 1);
                std::string am = mat.getStr("alphaMode", "OPAQUE");
                mt.alphaMode = am == "BLEND" ? 2 : am == "MASK" ? 1 : 0;
                mt.alphaCutoff = (float)mat.getNum("alphaCutoff", 0.5);
                mt.transmission = (float)mat.get("extensions").get("KHR_materials_transmission").getNum("transmissionFactor", 0);
                // Transmissão: a cor base vira o "tom" do vidro; a opacidade cai com a transmissão.
                if (mt.transmission > 0) part.color.a = std::min(part.color.a, 1.f - 0.9f * std::min(1.f, mt.transmission));
                const Json& ef = mat.get("emissiveFactor");
                if (ef.size() == 3) mt.emissive = Color((float)ef[0].num(), (float)ef[1].num(), (float)ef[2].num(), 1);
                else if (!mt.emissiveTexture.empty()) mt.emissive = Color(0, 0, 0, 1);   // spec: fator padrão 0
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
                if (!TG.empty() && k * 4 + 3 < TG.size()) {
                    Vec3 t(TG[k * 4], TG[k * 4 + 1], TG[k * 4 + 2]);
                    v.tangent = Vec3(world.m[0] * t.x + world.m[4] * t.y + world.m[8] * t.z,
                                     world.m[1] * t.x + world.m[5] * t.y + world.m[9] * t.z,
                                     world.m[2] * t.x + world.m[6] * t.y + world.m[10] * t.z).normalized();
                    v.tw = TG[k * 4 + 3] < 0 ? -1.f : 1.f;
                }
                return v;
            };
            auto emit = [&](size_t k) {
                part.verts.push_back(vertex(k));
                for (size_t t = 0; t < TP.size(); ++t) {
                    // Deslocamentos são direções: só a parte de rotação/escala da matriz.
                    auto dir = [&](const std::vector<float>& src) {
                        Vec3 d(src[k * 3], src[k * 3 + 1], src[k * 3 + 2]);
                        return Vec3(world.m[0] * d.x + world.m[4] * d.y + world.m[8] * d.z,
                                    world.m[1] * d.x + world.m[5] * d.y + world.m[9] * d.z,
                                    world.m[2] * d.x + world.m[6] * d.y + world.m[10] * d.z);
                    };
                    rp.morphPos[t].push_back(dir(TP[t]));
                    if (!TN[t].empty()) rp.morphNrm[t].push_back(dir(TN[t]));
                }
                if (!J.empty())
                    for (int e = 0; e < 4; ++e) {
                        rp.joints.push_back((int)J[k * 4 + (size_t)e]);
                        rp.weights.push_back(W[k * 4 + (size_t)e]);
                    }
            };
            if (!I.empty()) {
                for (size_t i = 0; i + 2 < I.size(); i += 3) {
                    size_t a = (size_t)I[i], b = (size_t)I[i + 1], c = (size_t)I[i + 2];
                    if (a < nverts && b < nverts && c < nverts) { emit(a); emit(b); emit(c); }
                }
            } else {
                for (size_t k = 0; k + 2 < nverts; k += 3) { emit(k); emit(k + 1); emit(k + 2); }
            }
            rp.hasTangents = !TG.empty();
            rp.part = std::move(part);
            m.raw.push_back(std::move(rp));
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
    {
        // Extensões que o motor entende; outras exigidas pelo arquivo (ex.: compressão Draco) impedem abrir.
        static const char* known[] = {"KHR_materials_transmission", "KHR_materials_ior", "KHR_materials_emissive_strength"};
        std::string missing;
        for (auto& e : g.doc.get("extensionsRequired").items()) {
            bool ok = false;
            for (const char* k : known) ok = ok || e.str() == k;
            if (!ok) missing += (missing.empty() ? "" : ", ") + e.str();
        }
        if (!missing.empty()) m.error = "o modelo exige extensões não suportadas (ex.: compressão Draco): " + missing;
    }
    if (!m.error.empty()) return;
    for (auto& b : g.doc.get("buffers").items()) {
        std::vector<unsigned char> bytes;
        std::string uri = b.getStr("uri");
        if (uri.empty()) bytes = bin;   // buffer 0 do .glb
        else if (uri.compare(0, 5, "data:") == 0) decodeBase64(uri.substr(uri.find(',') + 1), bytes);
        else if (!readFile(g.dir + uri, bytes)) { m.error = "arquivo de dados não encontrado: " + uri; return; }
        g.buffers.push_back(std::move(bytes));
    }
    g.readStructure(m);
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

void blendPoses(const std::vector<ModelPart>& a, const std::vector<ModelPart>& b, float k, std::vector<ModelPart>& out) {
    out = b;
    if (a.size() != b.size()) return;
    for (size_t p = 0; p < b.size() && p < a.size(); ++p) {
        if (a[p].verts.size() != b[p].verts.size()) continue;
        for (size_t v = 0; v < b[p].verts.size(); ++v) {
            const ModelVertex& va = a[p].verts[v];
            const ModelVertex& vb = b[p].verts[v];
            ModelVertex& o = out[p].verts[v];
            o.pos = va.pos + (vb.pos - va.pos) * k;
            o.normal = (va.normal + (vb.normal - va.normal) * k).normalized();
            o.tangent = (va.tangent + (vb.tangent - va.tangent) * k).normalized();
        }
    }
}

// Lê o arquivo sem segurar a trava (o carregamento em segundo plano e o jogo podem ler modelos diferentes ao
// mesmo tempo); quem pede um modelo que já está sendo lido espera ele ficar pronto.
std::shared_ptr<const Model3D> loadModel(const std::string& path) {
    std::unique_lock<std::mutex> l(g_mutex);
    for (;;) {
        auto it = g_cache.find(path);
        if (it != g_cache.end()) return it->second;
        if (!g_loading.count(path)) break;
        g_loadingCv.wait(l);
    }
    g_loading.insert(path);
    l.unlock();
    auto m = std::make_shared<Model3D>();
    std::string ext = lower(path.substr(path.find_last_of('.') == std::string::npos ? path.size() : path.find_last_of('.')));
    if (ext == ".obj") loadObj(path, *m);
    else if (ext == ".glb" || ext == ".gltf") loadGltf(path, *m);
    else m->error = "formato não suportado (use .glb, .gltf ou .obj): " + path;
    finish(*m);
    l.lock();
    static uint64_t serials = 0;
    m->serial = ++serials;
    g_cache[path] = m;
    g_loading.erase(path);
    g_loadingCv.notify_all();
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
