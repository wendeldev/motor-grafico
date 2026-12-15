#include "Scene3D.h"

#include <unordered_map>

#include <atomic>
#include <map>

#include <algorithm>
#include <cmath>

#include "../game/Project.h"
#include "Image.h"
#include "Model3D.h"

namespace mg {

View3D makeView3D(Vec3 target, float yawDeg, float pitchDeg, float distance, float fovDeg, int vw, int vh) {
    const float d2r = 3.14159265f / 180.f;
    float yaw = yawDeg * d2r, pitch = pitchDeg * d2r;
    // Direção "para trás" da câmera no chão: yaw 0 = câmera ao sul (Y negativo) olhando para o norte.
    Vec3 back(-std::sin(yaw), -std::cos(yaw), 0);
    View3D v;
    v.target = target;
    v.eye = target + back * (distance * std::cos(pitch)) + Vec3(0, 0, distance * std::sin(pitch));
    Vec3 f = (target - v.eye).normalized();
    v.right = f.cross(Vec3(0, 0, 1)).normalized();
    v.up = v.right.cross(f);
    float aspect = vh > 0 ? (float)vw / (float)vh : 1.f;
    v.tanHalfFov = std::tan(fovDeg * d2r * 0.5f);
    v.aspect = aspect;
    v.vw = std::max(1, vw);
    v.vh = std::max(1, vh);
    float zfar = std::max(4000.f, distance * 20.f);
    v.viewProj = Mat4::perspective(fovDeg * d2r, aspect, std::max(1.f, distance * 0.05f), zfar) *
                 Mat4::lookAt(v.eye, target, Vec3(0, 0, 1));
    return v;
}

View3D makeViewFirstPerson(Vec3 eye, float yawDeg, float lookDeg, float fovDeg, int vw, int vh) {
    const float d2r = 3.14159265f / 180.f;
    float yaw = yawDeg * d2r, look = lookDeg * d2r;
    Vec3 f(std::sin(yaw) * std::cos(look), std::cos(yaw) * std::cos(look), std::sin(look));
    View3D v;
    v.eye = eye;
    // O "alvo" fica alguns metros à frente: sombras, luzes e a distância de desenho se centram ali.
    v.target = eye + f * 96.f;
    v.right = f.cross(Vec3(0, 0, 1)).normalized();
    v.up = v.right.cross(f);
    float aspect = vh > 0 ? (float)vw / (float)vh : 1.f;
    v.tanHalfFov = std::tan(fovDeg * d2r * 0.5f);
    v.aspect = aspect;
    v.vw = std::max(1, vw);
    v.vh = std::max(1, vh);
    v.viewProj = Mat4::perspective(fovDeg * d2r, aspect, 1.5f, 6000.f) * Mat4::lookAt(v.eye, v.target, Vec3(0, 0, 1));
    return v;
}

View3D gameView3D(const World& w, int vw, int vh) {
    if (w.cam3d.firstPerson)
        return makeViewFirstPerson(w.cam3d.target + w.cam3d.shake * 0.35f, w.cam3d.yaw, w.cam3d.look, w.cam3d.fov, vw, vh);
    return makeView3D(w.cam3d.target + w.cam3d.shake, w.cam3d.yaw, w.cam3d.pitch, w.cam3d.distance, w.cam3d.fov, vw, vh);
}

static std::atomic<int> g_quality{2};
void setGraphicsQuality(int q) { g_quality = q < 0 ? 0 : q > 2 ? 2 : q; }
int graphicsQuality() { return g_quality; }

Vec3 View3D::rayDir(float sx, float sy) const {
    float nx = sx / (float)vw * 2.f - 1.f, ny = 1.f - sy / (float)vh * 2.f;
    Vec3 f = (target - eye).normalized();
    return (f + right * (nx * tanHalfFov * aspect) + up * (ny * tanHalfFov)).normalized();
}

bool View3D::toScreen(Vec3 p, float& sx, float& sy, float& depth) const {
    float clip[4];
    viewProj.transform(p, clip);
    if (clip[3] <= 0.001f) return false;
    sx = (clip[0] / clip[3] * 0.5f + 0.5f) * (float)vw;
    sy = (0.5f - clip[1] / clip[3] * 0.5f) * (float)vh;
    depth = clip[3];
    return true;
}

namespace {

int sheetTex(const World& w, DrawList3D& out, int sheet) {
    if (sheet < 0) return -1;
    const SheetRT& s = w.sheets[(size_t)sheet];
    if (s.file.empty()) return -1;
    return out.texture(joinPath(w.dir(), s.file));
}

void frameUV(const SheetRT& s, int frame, float& u0, float& v0, float& u1, float& v1) {
    Rect fr = s.frameRect(frame);
    const float e = 0.01f;
    u0 = (fr.x + e) / s.imgW; u1 = (fr.right() - e) / s.imgW;
    v0 = (fr.y + e) / s.imgH; v1 = (fr.bottom() - e) / s.imgH;
}


// Oclusão de ambiente dos blocos ("estilo blocos"): para cada canto de face, três pontos logo à frente dele
// (os dois lados e a diagonal); cada um dentro de um bloco (ou abaixo do chão) escurece o canto.
struct AoGrid {
    const World& w;
    float ts;
    std::vector<std::vector<std::pair<float, float>>> cells;   // intervalos [base, topo) sólidos por célula
    explicit AoGrid(const World& world) : w(world), ts((float)world.tileSize), cells((size_t)(world.cols * world.rows)) {
        for (const LayerRT& l : w.layers) {
            if (l.kind != LayerKind::Tiles || !l.visible || l.height3d <= 0 || l.water || l.opacity < 0.99f) continue;
            for (int i = 0; i < w.cols * w.rows; ++i)
                if (l.tiles[(size_t)i] >= 0) cells[(size_t)i].push_back({l.elevation3d, l.elevation3d + l.height3d});
        }
    }
    bool solid(float x, float y, float z) const {
        if (z < 0) return true;   // abaixo do chão
        int c = (int)std::floor(x / ts), r = (int)std::floor(y / ts);
        if (c < 0 || r < 0 || c >= w.cols || r >= w.rows) return false;
        for (auto& iv : cells[(size_t)(r * w.cols + c)]) if (z >= iv.first && z < iv.second) return true;
        return false;
    }
    // Canto v (mapa: x leste, y sul, z cima) de uma face com normal n e centro m.
    float at(Vec3 v, Vec3 n, Vec3 m, float strength) const {
        if (strength <= 0) return 1;
        const float e = 3.f;
        Vec3 t1 = std::fabs(n.x) > 0.5f ? Vec3(0, 1, 0) : Vec3(1, 0, 0);
        Vec3 t2 = std::fabs(n.z) > 0.5f ? Vec3(0, 1, 0) : Vec3(0, 0, 1);
        if (std::fabs(n.z) > 0.5f) t1 = Vec3(1, 0, 0);
        float s1 = (v - m).dot(t1) >= 0 ? 1.f : -1.f, s2 = (v - m).dot(t2) >= 0 ? 1.f : -1.f;
        Vec3 f = v + n * e;
        Vec3 p1 = f + t1 * (s1 * e) - t2 * (s2 * e), p2 = f - t1 * (s1 * e) + t2 * (s2 * e), pc = f + t1 * (s1 * e) + t2 * (s2 * e);
        bool a = solid(p1.x, p1.y, p1.z), b = solid(p2.x, p2.y, p2.z), c = solid(pc.x, pc.y, pc.z);
        int k = (a && b) ? 3 : (int)a + (int)b + (int)c;
        return 1.f - strength * 0.25f * (float)k;
    }
};

// Água: por célula, a altura da superfície (ou -1) e a distância até a margem (em tiles, até 4).
struct WaterInfo {
    std::vector<float> surface, dist;
    float caustics = 0;   // força das cáusticas (0 = desligadas)
    explicit WaterInfo(const World& w, bool allowCaustics) {
        size_t n = (size_t)(w.cols * w.rows);
        surface.assign(n, -1.f);
        dist.assign(n, 0.f);
        for (const LayerRT& l : w.layers) {
            if (l.kind != LayerKind::Tiles || !l.water || !l.visible) continue;
            for (size_t i = 0; i < n; ++i)
                if (l.tiles[i] >= 0) surface[i] = std::max(surface[i], l.elevation3d + std::max(0.f, l.height3d));
            if (allowCaustics && l.caustics) caustics = 1;
        }
        // Distância até a margem: 1 na borda, cresce para dentro (busca em largura, até 4).
        std::vector<size_t> frontier;
        for (int r = 0; r < w.rows; ++r)
            for (int c = 0; c < w.cols; ++c) {
                size_t i = (size_t)(r * w.cols + c);
                if (surface[i] < 0) continue;
                bool edge = false;
                for (int k = 0; k < 4; ++k) {
                    int cc = c + (k == 0) - (k == 1), rr = r + (k == 2) - (k == 3);
                    if (cc < 0 || rr < 0 || cc >= w.cols || rr >= w.rows || surface[(size_t)(rr * w.cols + cc)] < 0) edge = true;
                }
                if (edge) { dist[i] = 1; frontier.push_back(i); }
            }
        for (int step = 2; step <= 4 && !frontier.empty(); ++step) {
            std::vector<size_t> next;
            for (size_t i : frontier) {
                int c = (int)i % w.cols, r = (int)i / w.cols;
                for (int k = 0; k < 4; ++k) {
                    int cc = c + (k == 0) - (k == 1), rr = r + (k == 2) - (k == 3);
                    if (cc < 0 || rr < 0 || cc >= w.cols || rr >= w.rows) continue;
                    size_t j = (size_t)(rr * w.cols + cc);
                    if (surface[j] >= 0 && dist[j] == 0) { dist[j] = (float)step; next.push_back(j); }
                }
            }
            frontier.swap(next);
        }
        for (size_t i = 0; i < n; ++i) if (surface[i] >= 0 && dist[i] == 0) dist[i] = 5;
    }
    // Distância (tiles) num canto do mapa (x, y em px): a menor das 4 células em volta (fora da água = 0).
    float cornerDist(const World& w, float x, float y) const {
        int c = (int)std::lround(x / w.tileSize), r = (int)std::lround(y / w.tileSize);
        float m = 99;
        for (int dr = -1; dr <= 0; ++dr)
            for (int dc = -1; dc <= 0; ++dc) {
                int cc = c + dc, rr = r + dr;
                float v = (cc < 0 || rr < 0 || cc >= w.cols || rr >= w.rows) ? 0.f : (surface[(size_t)(rr * w.cols + cc)] < 0 ? 0.f : dist[(size_t)(rr * w.cols + cc)]);
                m = std::min(m, v);
            }
        return m;
    }
};

void buildTiles(const World& w, const LayerRT& l, const AoGrid& ao, float aoStrength, const WaterInfo& water, DrawList3D& out) {
    int tex = sheetTex(w, out, l.sheet);
    const SheetRT* sh = l.sheet >= 0 ? &w.sheets[(size_t)l.sheet] : nullptr;
    const float ts = (float)w.tileSize;
    const float z0 = l.elevation3d, h = l.height3d;
    auto at = [&](int c, int r) { return (c < 0 || r < 0 || c >= w.cols || r >= w.rows) ? -1 : l.tiles[(size_t)(r * w.cols + c)]; };
    // Face com os cantos em coordenadas do mapa (x, y, z), normal do mapa (y para o sul) e oclusão por canto.
    // Camada transparente (opacidade < 1) ou de água: lote translúcido iluminado, sem sombra projetada.
    bool see = l.water || l.opacity < 0.99f;
    Material3D tmat;
    if (see) {
        tmat.blend = true;
        if (l.water) {
            tmat.pbr = true;          // reflete o céu/cenário com Fresnel
            tmat.metallic = 0;
            tmat.roughness = 0.06f;
            tmat.waves = 1;
            tmat.refract = 1;          // o fundo aparece distorcido pelas ondas
        }
    }
    // Fundo de água (chão embaixo da superfície): cáusticas.
    Material3D bedMat;
    bedMat.caustics = water.caustics;
    auto face = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 nMap, float u0, float v0, float u1, float v1, Color col) {
        Vec3 m = (a + b + c + d) * 0.25f;
        float o[4] = {ao.at(a, nMap, m, aoStrength), ao.at(b, nMap, m, aoStrength), ao.at(c, nMap, m, aoStrength),
                      ao.at(d, nMap, m, aoStrength)};
        auto P = [](Vec3 p) { return World::to3D(p.x, p.y, p.z); };
        const Material3D* mat = see ? &tmat : nullptr;
        if (!see && water.caustics > 0 && nMap.z > 0.5f) {
            int cc = (int)std::floor(m.x / w.tileSize), rr = (int)std::floor(m.y / w.tileSize);
            if (cc >= 0 && rr >= 0 && cc < w.cols && rr < w.rows && water.surface[(size_t)(rr * w.cols + cc)] > m.z) mat = &bedMat;
        }
        out.quad(tex, see, P(a), P(b), P(c), P(d), u0, v0, u1, v1, col, Vec3(nMap.x, -nMap.y, nMap.z), !see, false, o, mat);
        if (l.water && nMap.z > 0.5f) {
            // Profundidade: absorção da luz (Beer-Lambert) pela distância até a margem: rasa e clara na margem,
            // funda, opaca e com a cor da água funda no meio.
            Batch3D& b = out.batch(tex, true, false, &tmat);
            for (size_t k = b.verts.size() - 6; k < b.verts.size(); ++k) {
                Vertex3D& vx = b.verts[k];
                float dd = l.waterDepth * clampf(water.cornerDist(w, vx.x, -vx.y) / 2.f, 0.f, 1.f);
                float absorb = 1.f - std::exp(-1.1f * dd);
                vx.r *= 1.f + (l.waterColor.r - 1.f) * absorb;
                vx.g *= 1.f + (l.waterColor.g - 1.f) * absorb;
                vx.b *= 1.f + (l.waterColor.b - 1.f) * absorb;
                vx.a = clampf(l.opacity * 0.35f + 0.6f * absorb, 0.08f, 0.96f);
            }
        }
    };
    // Relevo: cada tile vira um quadrado inclinado pelas alturas dos 4 cantos, com normais suaves.
    if (l.terrain) {
        auto H = [&](int c, int r) { return w.terrainCorner(c, r); };
        auto normalAt = [&](int c, int r) {
            float dx = (H(c + 1, r) - H(c - 1, r)) / (2 * ts), dy = (H(c, r + 1) - H(c, r - 1)) / (2 * ts);
            Vec3 n = Vec3(-dx, -dy, 1).normalized();   // mapa (y para o sul)
            return Vec3(n.x, -n.y, n.z);              // 3D
        };
        Batch3D& b = out.batch(tex, false, true);
        for (int r = 0; r < w.rows; ++r)
            for (int c = 0; c < w.cols; ++c) {
                int v = at(c, r);
                if (v < 0) continue;
                float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
                if (sh && tex >= 0) frameUV(*sh, sh->animatedTile(v, w.time), u0, v0, u1, v1);
                Color base = tex >= 0 ? Color(1, 1, 1, l.opacity) : Color(0.8f, 0.2f, 0.8f, l.opacity);
                auto vert = [&](int cc, int rr, float u, float vv) {
                    Vec3 p = World::to3D(cc * ts, rr * ts, l.elevation3d + H(cc, rr));
                    Vec3 n = normalAt(cc, rr);
                    return Vertex3D{p.x, p.y, p.z, u, vv, base.r, base.g, base.b, base.a, n.x, n.y, n.z};
                };
                Vertex3D a = vert(c, r + 1, u0, v1), bb = vert(c + 1, r + 1, u1, v1), cc2 = vert(c + 1, r, u1, v0), d = vert(c, r, u0, v0);
                // Diagonal que acompanha melhor a curva (a mais "reta" entre os cantos opostos).
                if (std::fabs(a.z - cc2.z) <= std::fabs(bb.z - d.z)) b.verts.insert(b.verts.end(), {a, bb, cc2, a, cc2, d});
                else b.verts.insert(b.verts.end(), {a, bb, d, bb, cc2, d});
            }
        return;
    }
    for (int r = 0; r < w.rows; ++r) {
        for (int c = 0; c < w.cols; ++c) {
            int v = at(c, r);
            if (v < 0) continue;
            float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
            if (sh && tex >= 0) frameUV(*sh, sh->animatedTile(v, w.time), u0, v0, u1, v1);
            Color base = tex >= 0 ? Color(1, 1, 1, l.opacity) : Color(0.8f, 0.2f, 0.8f, l.opacity);
            float x0 = c * ts, x1 = (c + 1) * ts, y0 = r * ts, y1 = (r + 1) * ts;
            // Topo (ou chão plano). Vértices em sentido anti-horário visto de cima.
            float zt = z0 + h;
            face(Vec3(x0, y1, zt), Vec3(x1, y1, zt), Vec3(x1, y0, zt), Vec3(x0, y0, zt), Vec3(0, 0, 1), u0, v0, u1, v1, base);
            if (h <= 0) continue;
            // Laterais: só as que não encostam num bloco vizinho da mesma camada; normal do mapa (y = sul).
            if (at(c, r + 1) < 0)  // sul
                face(Vec3(x0, y1, z0), Vec3(x1, y1, z0), Vec3(x1, y1, zt), Vec3(x0, y1, zt), Vec3(0, 1, 0), u0, v0, u1, v1, base);
            if (at(c, r - 1) < 0)  // norte
                face(Vec3(x1, y0, z0), Vec3(x0, y0, z0), Vec3(x0, y0, zt), Vec3(x1, y0, zt), Vec3(0, -1, 0), u0, v0, u1, v1, base);
            if (at(c + 1, r) < 0)  // leste
                face(Vec3(x1, y1, z0), Vec3(x1, y0, z0), Vec3(x1, y0, zt), Vec3(x1, y1, zt), Vec3(1, 0, 0), u0, v0, u1, v1, base);
            if (at(c - 1, r) < 0)  // oeste
                face(Vec3(x0, y0, z0), Vec3(x0, y1, z0), Vec3(x0, y1, zt), Vec3(x0, y0, zt), Vec3(-1, 0, 0), u0, v0, u1, v1, base);
        }
    }
}

// Poses já calculadas, por (modelo, animação, instante arredondado a 1/30 s): muitos objetos com o mesmo modelo
// e a mesma animação (uma horda andando) reaproveitam a mesma pose em vez de recalcular e copiar.
struct PoseKey {
    uint64_t serial;
    int anim;
    int frame;
    bool loop;
    bool operator==(const PoseKey& o) const { return serial == o.serial && anim == o.anim && frame == o.frame && loop == o.loop; }
};
struct PoseKeyHash {
    size_t operator()(const PoseKey& k) const {
        return std::hash<uint64_t>()(k.serial * 1000003u ^ (uint64_t)(k.anim + 7) * 9176u ^ (uint64_t)k.frame * 31u ^ k.loop);
    }
};
const std::vector<ModelPart>& cachedPose(const Model3D& m, int anim, float time, bool loop) {
    static thread_local std::unordered_map<PoseKey, std::vector<ModelPart>, PoseKeyHash> cache;
    static thread_local size_t cachedVerts = 0;
    const float fps = 30.f;
    PoseKey k{m.serial, anim, (int)std::lround(time * fps), loop};
    auto it = cache.find(k);
    if (it != cache.end()) return it->second;
    if (cachedVerts > 4000000) { cache.clear(); cachedVerts = 0; }   // ~4 milhões de vértices: recomeça
    std::vector<ModelPart>& dst = cache[k];
    m.pose(anim, k.frame / fps, loop, dst, nullptr);
    for (auto& p : dst) cachedVerts += p.verts.size();
    return dst;
}

// Modelo 3D no lugar do objeto: altura ajustada à caixa de colisão (× escala do tipo), base no chão,
// girado para a direção do movimento. Luz fixa calculada pelas normais (vem do sudeste, de cima).
void drawModel(const World& w, const Model3D& m, const TypeRT& t, const Instance& in, float baseZ, DrawList3D& out) {
    // Animação do estado atual (ou repouso). Parado/andando/escada repetem; pulo, ataque e dano tocam uma vez.
    const std::vector<ModelPart>* parts = &m.parts;
    static thread_local std::vector<ModelPart> posed;
    // Deformações pedidas pelas regras (morph targets), por nome.
    static thread_local std::map<std::string, float> morphs;
    morphs.clear();
    for (auto& kv : in.morphs) morphs[kv.first] = kv.second.value;
    const std::map<std::string, float>* mo = morphs.empty() ? nullptr : &morphs;
    if (mo && m.hasMorphs()) {
        m.pose(-1, 0, false, posed, mo);
        parts = &posed;
    }
    int manual = in.manualActive && !w.previewClock ? m.findAnimation(in.manualModelAnim) : -1;
    if (manual >= 0) {
        m.pose(manual, in.manualTime, in.manualLoop, posed, mo);   // animação manual por cima da automática
        parts = &posed;
    } else if (!m.animations.empty()) {
        std::string state = w.previewClock ? "idle" : animStateName(in.state);
        auto ch = t.modelAnims.find(state);
        int anim = m.animationForState(state, ch == t.modelAnims.end() ? "" : ch->second);
        auto loops = [](const std::string& st) { return st == "idle" || st == "walk" || st == "climb"; };
        if (anim >= 0) {
            if (!mo && m.serial) {
                parts = &cachedPose(m, anim, w.previewClock ? w.time : in.stateTime, loops(state));
            } else {
                m.pose(anim, w.previewClock ? w.time : in.stateTime, loops(state), posed, mo);
                parts = &posed;
            }
            // Transição suave: nos primeiros instantes do estado novo, mistura com a animação anterior.
            if (!w.previewClock && t.modelBlend > 0 && in.blendTime < t.modelBlend && in.prevState != in.state) {
                std::string prev = animStateName(in.prevState);
                auto pc = t.modelAnims.find(prev);
                int pa = m.animationForState(prev, pc == t.modelAnims.end() ? "" : pc->second);
                if (pa >= 0 && pa != anim) {
                    static thread_local std::vector<ModelPart> from, mixed;
                    m.pose(pa, in.prevStateTime + in.blendTime, loops(prev), from, mo);
                    blendPoses(from, *parts, in.blendTime / t.modelBlend, mixed);
                    parts = &mixed;
                }
            }
        }
    }
    float mh = std::max(1e-4f, m.max.y - m.min.y);
    float s = t.h * 1.2f / mh * t.modelScale * std::max(0.f, in.look);
    float cx = (m.min.x + m.max.x) * 0.5f, cz = (m.min.z + m.max.z) * 0.5f;
    float th = (in.heading + t.modelYaw + in.rot) * 3.14159265f / 180.f;
    const float fadeA = clampf(in.alpha, 0.f, 1.f);   // opacidade animada: abaixo de 1 vira transparente
    float c = std::cos(th), sn = std::sin(th);
    // Vento: o modelo balança como uma haste presa no chão (deslocamento cresce com o quadrado da altura).
    // Cada objeto tem a sua fase (pela posição), e rajadas lentas passam pelo mapa como ondas.
    float windX = 0, windY = 0, windH = 1;
    if (t.wind > 0) {
        float tm = w.time;
        float ph = in.x * 0.013f + in.y * 0.009f;
        float gust = 0.6f + 0.4f * std::sin(tm * 0.35f + in.x * 0.004f - in.y * 0.002f);
        float sway = (std::sin(tm * 1.9f + ph) * 0.75f + std::sin(tm * 3.7f + ph * 1.7f) * 0.25f) * gust;
        windH = std::max(1.f, mh * s);
        float amp = t.wind * 0.16f * windH;
        windX = (0.35f + sway) * amp;   // o vento sopra para o leste, com vaivém
        windY = std::sin(tm * 1.3f + ph * 0.7f) * 0.3f * amp;
    }
    for (const ModelPart& p : *parts) {
        int tex = p.texture.empty() ? -1 : out.texture(p.texture);
        Material3D mat;
        mat.pbr = p.mat.pbr;
        mat.metallic = p.mat.metallic;
        mat.roughness = p.mat.roughness;
        mat.normalScale = p.mat.normalScale;
        mat.emissive = p.mat.emissive;
        mat.normalTex = p.mat.normalTexture.empty() ? -1 : out.texture(p.mat.normalTexture);
        mat.mrTex = p.mat.mrTexture.empty() ? -1 : out.texture(p.mat.mrTexture);
        mat.emissiveTex = p.mat.emissiveTexture.empty() ? -1 : out.texture(p.mat.emissiveTexture);
        mat.aoTex = p.mat.occlusionTexture.empty() ? -1 : out.texture(p.mat.occlusionTexture);
        mat.aoStrength = p.mat.occlusionStrength;
        // Transparência do glTF: OPAQUE ignora o alfa; MASK recorta; BLEND mistura (sem projetar sombra).
        bool blendPart = p.mat.pbr ? p.mat.alphaMode == 2 : p.color.a < 0.99f;
        if (p.mat.pbr) mat.cutoff = p.mat.alphaMode == 1 ? p.mat.alphaCutoff : 0.f;
        if (p.mat.transmission > 0) {   // vidro físico (KHR_materials_transmission): transparente e refrata
            blendPart = true;
            mat.refract = 1;
        }
        if (fadeA < 0.99f) blendPart = true;
        mat.blend = blendPart;
        if (blendPart) mat.cutoff = -1;
        // Muitas luzes na cena: o modelo já vai para o lote do seu pedaço do mapa (evita dividir e copiar depois).
        int region = -1;
        if (out.lighting.lights.size() > kMaxBatchLights && !blendPart) {
            float chunk = kLightChunkTiles * w.tileSize;
            region = (int)std::floor(in.y / chunk) * 4096 + (int)std::floor(in.x / chunk) + 2048;
        }
        Batch3D& b = out.batch(tex, blendPart, !blendPart, &mat, false, region);
        // Cresce dobrando (reservar o tamanho exato a cada peça copiava a lista inteira toda vez: custo quadrático).
        if (b.verts.capacity() < b.verts.size() + p.verts.size())
            b.verts.reserve(std::max(b.verts.size() + p.verts.size(), b.verts.capacity() * 2));
        // Arquivo: Y para cima, frente em +Z. Mapa: x leste, y sul (frente do modelo), z para cima.
        // Direções (normal, tangente) giram com o modelo; no espaço 3D o y do mapa é invertido.
        auto dir = [&](const Vec3& d) { return Vec3(d.x * c + d.z * sn, -(-d.x * sn + d.z * c), d.y); };
        for (const ModelVertex& v : p.verts) {
            float lx = (v.pos.x - cx) * s, ly = (v.pos.z - cz) * s, lz = (v.pos.y - m.min.y) * s;
            float x = lx * c + ly * sn, y = -lx * sn + ly * c;
            Vec3 n = dir(v.normal), tg = dir(v.tangent);
            if (t.wind > 0) {
                float k = lz / windH;
                k *= k;
                x += windX * k;
                y += windY * k;
            }
            Vec3 pos = World::to3D(in.x + x, in.y + y, baseZ + lz);
            // As duas trocas de eixo (y<->z do arquivo e y -> -y do 3D) se anulam: o sinal da bitangente fica.
            b.verts.push_back(Vertex3D{pos.x, pos.y, pos.z, v.u, v.v, p.color.r, p.color.g, p.color.b, p.color.a * fadeA, n.x, n.y, n.z,
                                       tg.x, tg.y, tg.z, v.tw});
        }
    }
}

// Efeitos de poder em 3D, em camadas com brilho somado (aditivo) e texturas geradas pela engine (círculo mágico,
// onda de choque, estrela, fumaça de energia, meia-lua, raio, faísca). A cor vem do poder; o miolo puxa para o branco
// (parece quente). Os avisos dos chefes são selos vermelhos que enchem até o golpe.
namespace {
float fxRand(uint32_t seed, int i) {
    uint32_t h = seed * 2654435761u + (uint32_t)i * 2246822519u;
    h = (h ^ (h >> 15)) * 2246822519u;
    return ((h ^ (h >> 13)) & 0xFFFF) / 65535.f;
}
float easeOut(float k) { return 1 - (1 - k) * (1 - k); }
}  // namespace

void buildSkillFx3D(const World& w, const View3D& view, DrawList3D& out) {
    if (w.skillFx.empty()) return;
    const int glowTex = out.texture(kBuiltinParticle), circleTex = out.texture(kFxCircle), shockTex = out.texture(kFxShock),
              flareTex = out.texture(kFxFlare), wispTex = out.texture(kFxWisp), slashTex = out.texture(kFxSlash),
              boltTex = out.texture(kFxBolt), sparkTex = out.texture(kFxSpark);
    const bool rico = graphicsQuality() >= 1;   // qualidade baixa: menos camadas e faíscas
    Material3D glow;
    glow.additive = true;
    Material3D blend;
    const float t = w.time;
    auto hot = [](Color c, float a, float k = 0.55f) {
        return Color(c.r + (1 - c.r) * k, c.g + (1 - c.g) * k, c.b + (1 - c.b) * k, a);
    };
    // Quadrado deitado no chão, girado (ang em radianos).
    auto ground = [&](float x, float y, float r, float ang, int tex, Color c, bool add = true, float lift = 1.5f) {
        if (c.a <= 0.01f || r <= 0.5f) return;
        float z = w.cellTopAt(x, y) + lift;
        float cs = std::cos(ang) * r, sn = std::sin(ang) * r;
        auto P = [&](float a, float b) { return World::to3D(x + a * cs - b * sn, y + a * sn + b * cs, z); };
        out.quad(tex, true, P(-1, 1), P(1, 1), P(1, -1), P(-1, -1), 0, 0, 1, 1, c, Vec3(0, 0, 1), false, false, nullptr,
                 add ? &glow : &blend);
    };
    // De frente para a câmera, girado no plano da tela.
    auto bill = [&](float x, float y, float z, float size, float ang, int tex, Color c) {
        if (c.a <= 0.01f || size <= 0.5f) return;
        Vec3 c3 = World::to3D(x, y, z);
        float cs = std::cos(ang) * size * 0.5f, sn = std::sin(ang) * size * 0.5f;
        Vec3 r = view.right * cs + view.up * sn, u = view.up * cs - view.right * sn;
        out.quad(tex, true, c3 - r - u, c3 + r - u, c3 + r + u, c3 - r + u, 0, 0, 1, 1, c, Vec3(0, 0, 1), false, false,
                 nullptr, &glow);
    };
    // Faixa entre dois pontos virada para a câmera (raios, colunas de luz).
    auto strip = [&](Vec3 a, Vec3 b, float wdt, int tex, Color c, float u0, float u1) {
        Vec3 dir = b - a, side = dir.cross(view.eye - a);
        if (side.length() < 1e-4f) return;
        side = side.normalized() * (wdt * 0.5f);
        out.quad(tex, true, a - side, b - side, b + side, a + side, u0, 0, u1, 1, c, Vec3(0, 0, 1), false, false, nullptr,
                 &glow);
    };
    // Faíscas que saem do centro e caem (impactos).
    auto burst = [&](const SkillFx& f, float x, float y, float r, float k, Color c, int n) {
        if (!rico) n = n / 2;
        float h0 = w.cellTopAt(x, y);
        for (int i = 0; i < n; ++i) {
            float a = fxRand(f.seed, i) * 6.2831853f, sp = 0.5f + 0.5f * fxRand(f.seed, i + 50);
            float d = r * sp * easeOut(k);
            float z = h0 + 6 + 40 * sp * k * (1.3f - k);
            bill(x + std::cos(a) * d, y + std::sin(a) * d, z, 9 + 6 * sp, a + t * 3, sparkTex, hot(c, (1 - k) * 0.95f, 0.4f));
        }
    };
    for (const SkillFx& f : w.skillFx) {
        if (f.delay > 0 && !f.hostile) continue;
        float k = f.maxLife > 0 ? clampf(1.f - f.life / f.maxLife, 0.f, 1.f) : 1.f;
        Color c = f.hostile ? Color(1, 0.25f, 0.2f, 1) : f.color;
        float fade = 1.f - k * k;
        float hgt = w.cellTopAt(f.x, f.y);
        float spin = fxRand(f.seed, 99) * 6.2831853f;
        if (f.warn) {   // aviso de golpe de chefe: selo vermelho girando, que enche até o golpe
            float pulse = 0.6f + 0.3f * std::sin(t * 14.f);
            Color red(1, 0.15f, 0.08f, 1);
            ground(f.x, f.y, f.radius, t * 1.5f + spin, circleTex, Color(red.r, red.g, red.b, 0.75f * pulse));
            ground(f.x, f.y, f.radius * std::max(0.08f, k), 0, glowTex, Color(1, 0.2f, 0.1f, 0.35f));
            ground(f.x, f.y, f.radius * 1.02f, 0, shockTex, Color(1, 0.3f, 0.15f, 0.5f * pulse));
            continue;
        }
        if (f.beam) {   // raio: linha quebrada que muda de forma, brilho largo por baixo, estrelas nas pontas
            Vec3 a = World::to3D(f.x, f.y, hgt + 22), b = World::to3D(f.x2, f.y2, w.cellTopAt(f.x2, f.y2) + 22);
            int frame = (int)(t * 24);
            const int segs = 4;
            Vec3 prev = a;
            Vec3 d = b - a;
            Vec3 side = d.cross(Vec3(0, 0, 1));
            if (side.length() > 1e-4f) side = side.normalized();
            for (int s2 = 1; s2 <= segs; ++s2) {
                Vec3 p = a + d * (s2 / (float)segs);
                if (s2 < segs) p = p + side * ((fxRand(f.seed + frame, s2) - 0.5f) * 26.f) +
                                   Vec3(0, 0, (fxRand(f.seed + frame, s2 + 9) - 0.5f) * 16.f);
                float u0 = fxRand(f.seed + frame, s2 + 20);
                strip(prev, p, 30, glowTex, Color(c.r, c.g, c.b, 0.45f * fade), 0.5f, 0.5f);
                strip(prev, p, 14, boltTex, hot(c, fade, 0.6f), u0, u0 + 0.5f);
                prev = p;
            }
            float zb = w.cellTopAt(f.x2, f.y2) + 22;
            bill(f.x2, f.y2, zb, 46, t * 5, flareTex, hot(c, fade));
            bill(f.x2, f.y2, zb, 60, 0, glowTex, Color(c.r, c.g, c.b, 0.5f * fade));
            bill(f.x, f.y, hgt + 22, 26, -t * 5, flareTex, hot(c, 0.7f * fade));
            continue;
        }
        if (f.projectile) {   // tiro: halo, estrela girando, miolo branco e rastro de fumaça de energia
            float sz = clampf(f.radius * 2.6f, 20.f, 40.f);
            if (f.hostile) c = Color(0.75f, 0.3f, 1.f, 1);   // sombra roxa
            float z = hgt + 20;
            float sp = std::sqrt(f.vx * f.vx + f.vy * f.vy);
            float dx = sp > 1 ? f.vx / sp : 0, dy = sp > 1 ? f.vy / sp : 0;
            int n = rico ? 6 : 3;
            for (int i = n; i >= 1; --i) {
                float back = i * sz * 0.38f, q = 1 - i / (float)(n + 1);
                bill(f.x - dx * back, f.y - dy * back, z + std::sin(t * 9 + i) * 2, sz * (0.5f + 0.6f * q),
                     spin + t * 2 + i * 1.3f, wispTex, Color(c.r, c.g, c.b, 0.55f * q));
            }
            bill(f.x, f.y, z, sz * 2.8f, 0, glowTex, Color(c.r, c.g, c.b, 0.4f));
            bill(f.x, f.y, z, sz * 2.4f, spin + t * 6, flareTex, hot(c, 0.95f, 0.35f));
            bill(f.x, f.y, z, sz * 0.9f, 0, glowTex, hot(c, 1.f, 0.8f));
            continue;
        }
        if (f.orbit) {   // lâminas girando: estrela afiada, rastro em arco e brilho no chão
            float R = f.orbitR, a0 = f.orbitA, dir = f.orbitW >= 0 ? 1.f : -1.f;
            float cx = f.x - std::cos(a0) * R, cy = f.y - std::sin(a0) * R;
            int n = rico ? 5 : 2;
            for (int i = n; i >= 1; --i) {
                float a = a0 - dir * i * 0.11f, q = 1 - i / (float)(n + 1);
                bill(cx + std::cos(a) * R, cy + std::sin(a) * R, hgt + 18, std::max(14.f, f.radius * 2.f) * (0.6f + 0.4f * q),
                     0, glowTex, Color(c.r, c.g, c.b, 0.45f * q));
            }
            bill(f.x, f.y, hgt + 18, std::max(18.f, f.radius * 2.8f), t * 14 + spin, flareTex, hot(c, 0.95f, 0.4f));
            ground(f.x, f.y, std::max(10.f, f.radius * 1.5f), 0, glowTex, Color(c.r, c.g, c.b, 0.3f));
            continue;
        }
        const SkillKind kind = (SkillKind)f.kind;
        float r = f.radius;
        float in = std::min(1.f, f.life * 3.f);   // some no fim
        if (kind == SkillKind::Aura) {   // aura: dois círculos mágicos girando em sentidos opostos e faíscas subindo
            float pulse = 0.85f + 0.15f * std::sin(t * 5.f);
            ground(f.x, f.y, r, t * 0.6f + spin, circleTex, Color(c.r, c.g, c.b, 0.6f * pulse * in));
            if (rico) ground(f.x, f.y, r * 0.62f, -t * 1.1f, circleTex, hot(c, 0.35f * in, 0.3f));
            ground(f.x, f.y, r * 0.95f, 0, glowTex, Color(c.r, c.g, c.b, 0.14f * in));
            int n = rico ? 8 : 3;
            for (int i = 0; i < n; ++i) {
                float ph = std::fmod(t * (0.5f + 0.3f * fxRand(f.seed, i)) + fxRand(f.seed, i + 30), 1.f);
                float a = fxRand(f.seed, i + 60) * 6.2831853f + t * 0.4f, d = r * (0.3f + 0.6f * fxRand(f.seed, i + 90));
                bill(f.x + std::cos(a) * d, f.y + std::sin(a) * d, hgt + 4 + ph * 46, 9, t * 2 + i, sparkTex,
                     hot(c, (1 - ph) * 0.9f * in, 0.4f));
            }
            continue;
        }
        if (kind == SkillKind::Slash && f.ground) {   // corte: meia-lua virada para onde o herói golpeou
            int pi = w.playerIndex();
            float ang = 0;
            if (pi >= 0) {
                const Instance& pl = w.instances[(size_t)pi];
                const TypeRT& pt = w.types[(size_t)pl.type];
                ang = std::atan2(f.y - (pl.y - pt.h * 0.5f), f.x - pl.x);
            }
            float sw = r * (0.9f + 0.35f * easeOut(k));
            // a textura abre para "cima" (v < 0 no quadro); gira para a frente do golpe, com um giro durante o corte
            float rot = ang + 1.5707963f + (k - 0.5f) * 0.9f;
            ground(f.x, f.y, sw, rot, slashTex, hot(c, fade, 0.45f), true, 8.f);
            if (rico) ground(f.x, f.y, sw * 0.9f, rot - 0.25f, slashTex, Color(c.r, c.g, c.b, 0.5f * fade), true, 7.f);
            burst(f, f.x, f.y, r * 0.9f, k, c, 6);
            continue;
        }
        if (kind == SkillKind::Rain) {   // chuva de luz: coluna caindo do céu e impacto
            float fall = std::min(1.f, k * 3.f);
            float ztop = hgt + 180, zb = hgt + 10 + (1 - fall) * 160;
            strip(World::to3D(f.x, f.y, ztop), World::to3D(f.x, f.y, zb), r * 0.6f, wispTex, Color(c.r, c.g, c.b, 0.55f * fade),
                  0, 1);
            strip(World::to3D(f.x, f.y, ztop), World::to3D(f.x, f.y, zb), r * 0.22f, glowTex, hot(c, 0.9f * fade), 0.5f, 0.5f);
            if (fall >= 1) {
                float kk = (k - 0.34f) / 0.66f;
                ground(f.x, f.y, r * (0.4f + 0.9f * easeOut(kk)), spin, shockTex, hot(c, (1 - kk) * 0.9f, 0.3f));
                bill(f.x, f.y, hgt + 12, r * 1.4f * (1 - kk * 0.5f), t * 3, flareTex, hot(c, (1 - kk)));
                burst(f, f.x, f.y, r, kk, c, 8);
            }
            continue;
        }
        if (kind == SkillKind::Heal || kind == SkillKind::Shield) {   // cura/escudo: selo no chão e brilhos subindo
            float a = (kind == SkillKind::Heal ? fade : in);
            ground(f.x, f.y, r * (0.8f + 0.2f * easeOut(k)), t * 0.8f + spin, circleTex, Color(c.r, c.g, c.b, 0.7f * a));
            ground(f.x, f.y, r, 0, glowTex, Color(c.r, c.g, c.b, 0.2f * a));
            int n = rico ? 10 : 4;
            for (int i = 0; i < n; ++i) {
                float ph = std::fmod(k * 1.6f + fxRand(f.seed, i), 1.f);
                float an = fxRand(f.seed, i + 40) * 6.2831853f, d = r * 0.7f * fxRand(f.seed, i + 80);
                bill(f.x + std::cos(an) * d, f.y + std::sin(an) * d, hgt + 6 + ph * 60, 11, 0, sparkTex,
                     hot(c, (1 - ph) * a, 0.5f));
            }
            if (kind == SkillKind::Shield) ground(f.x, f.y, r * 1.05f, 0, shockTex, hot(c, 0.55f * in, 0.3f));
            continue;
        }
        if (kind == SkillKind::Dash) {   // investida: rastro de fumaça de energia
            bill(f.x, f.y, hgt + 18, r * 2.2f, spin + t * 3, wispTex, Color(c.r, c.g, c.b, 0.55f * fade));
            bill(f.x, f.y, hgt + 18, r * 1.2f, 0, glowTex, hot(c, 0.5f * fade));
            continue;
        }
        // Área, golpe com fúria e o resto: onda de choque que cresce, selo rápido, estrela no meio e faíscas.
        float grow = 0.35f + 0.75f * easeOut(std::min(1.f, k * 1.6f));
        ground(f.x, f.y, r * grow, spin, shockTex, hot(c, 0.95f * fade, 0.3f));
        if (rico) ground(f.x, f.y, r * 0.95f, spin + t * 2, circleTex, Color(c.r, c.g, c.b, 0.55f * (1 - k) * (1 - k)));
        ground(f.x, f.y, r * grow * 0.8f, 0, glowTex, Color(c.r, c.g, c.b, 0.3f * fade));
        bill(f.x, f.y, hgt + 14, r * 1.1f * (1 - 0.5f * k), spin + t * 4, flareTex, hot(c, (1 - k) * 0.9f));
        burst(f, f.x, f.y, r, k, c, 10);
    }
}

// Marcas no chão: quadrados deitados logo acima do chão, girados, com a imagem ou uma mancha redonda.
void buildDecals3D(const World& w, DrawList3D& out) {
    if (w.decals.empty()) return;
    Material3D blend;
    int blob = out.texture(kBuiltinShadow);
    for (const World::Decal& d : w.decals) {
        float z = w.cellTopAt(d.x, d.y) + 0.8f;
        float r = d.size * 0.5f, a = d.rot * 3.14159265f / 180.f, ca = std::cos(a) * r, sa = std::sin(a) * r;
        float fade = d.maxLife > 0 ? clampf(d.life / std::min(1.f, d.maxLife), 0.f, 1.f) : 1.f;
        Color col(d.color.r, d.color.g, d.color.b, d.color.a * fade);
        int tex = sheetTex(w, out, d.sheet);
        float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
        if (tex >= 0) frameUV(w.sheets[(size_t)d.sheet], d.frame, u0, v0, u1, v1);
        else tex = blob;
        auto P = [&](float dx, float dy) { return World::to3D(d.x + dx, d.y + dy, z); };
        out.quad(tex, true, P(-ca + sa, -sa - ca), P(ca + sa, sa - ca), P(ca - sa, sa + ca), P(-ca - sa, -sa + ca), u0, v0, u1, v1,
                 col, Vec3(0, 0, 1), false, false, nullptr, &blend);
    }
}

void buildObjects(const World& w, const View3D& view, int layerIdx, DrawList3D& out) {
    Vec3 right = view.right;
    right.z = 0;
    right = right.normalized();
    int shadowTex = -1;
    const float maxD = w.light3d.drawDistance * w.tileSize;
    const Vec3 tgt = view.target;
    const int quality = graphicsQuality();
    // Primeira pessoa: o próprio jogador não é desenhado (a câmera está dentro dele).
    const int hidden = w.cam3d.firstPerson && !w.previewClock ? w.playerIndex() : -1;
    for (const Instance& in : w.instances) {
        if (in.layer != layerIdx || in.dead) continue;
        if (hidden >= 0 && &in == &w.instances[(size_t)hidden]) continue;
        const TypeRT& t = w.types[(size_t)in.type];
        // Enfeites (grama, flores): nenhum na qualidade baixa, metade na média (o editor mostra todos).
        if (t.detail && !w.previewClock && (quality == 0 || (quality == 1 && (in.uid & 1)))) continue;
        if (maxD > 0) {   // distância de desenho: longe do centro da câmera não é montado
            Vec3 p = World::to3D(in.x, in.y, 0);
            float dx = p.x - tgt.x, dy = p.y - tgt.y;
            if (dx * dx + dy * dy > maxD * maxD) continue;
        }
        float a = (in.invuln > 0 && ((int)(w.time * 16) & 1)) ? 0.35f : 1.f;
        a *= clampf(in.alpha, 0.f, 1.f);
        if (t.invisible) {
            if (!w.previewClock) continue;   // jogo: área invisível; editor: aparece apagada
            a *= 0.35f;
        }
        if (a <= 0.001f) continue;
        // Quem se move tem altura própria (pulo, queda); objetos parados ficam sobre o que há na célula.
        bool mover = t.moves() || t.physics;   // física 3D: altura própria (cai, quica)
        float gz = mover ? w.groundUnder(in.box(t), in.z) : w.cellTopAt(in.x, in.y);
        float baseZ = mover ? in.z : gz + in.z;
        float above = baseZ - gz;
        {   // Fora da tela (com folga para as sombras que entram nela): não monta.
            float hgt = std::max(48.f, t.modelPath.empty() ? t.h * 2.f : t.h * 1.2f * t.modelScale);
            float sx, sy, d, tx, ty, td;
            Vec3 mid = World::to3D(in.x, in.y, baseZ + hgt * 0.5f);
            bool vis = view.toScreen(mid, sx, sy, d);
            if (vis && view.toScreen(mid + Vec3(0, 0, hgt * 0.5f + t.w * 0.5f), tx, ty, td)) {
                float rad = std::max(std::fabs(ty - sy), std::fabs(tx - sx)) + 8.f;
                float mx = view.vw * 0.3f + rad, my = view.vh * 0.3f + rad;
                vis = sx > -mx && sx < view.vw + mx && sy > -my && sy < view.vh + my;
            }
            if (!vis && !w.previewClock) continue;
        }
        // Saque no chão: feixe de luz em pé + anel no chão, na cor da raridade (mais alto nos raros).
        if (auto sv = in.vars.find("saque"); sv != in.vars.end()) {
            auto var = [&](const char* k, double d) { auto it = in.vars.find(k); return it == in.vars.end() ? d : it->second; };
            Color c((float)var("corR", 1), (float)var("corG", 1), (float)var("corB", 1), 1);
            float rar = (float)var("raridade", 0);
            float pulse = 0.75f + 0.25f * std::sin(w.time * 4.f + in.uid);
            int glowT = out.texture(kBuiltinParticle), ringT = out.texture(kBuiltinRing);
            Material3D add;
            add.additive = true;
            float hgt = 70.f + 45.f * rar, wid = 9.f + 3.f * rar;
            Vec3 b0 = World::to3D(in.x, in.y, gz + 2), side = right * (wid * 0.5f);
            Vec3 up(0, 0, hgt);
            out.quad(glowT, true, b0 - side, b0 + side, b0 + side + up, b0 - side + up, 0.f, 0.5f, 1.f, 0.5f,
                     Color(c.r, c.g, c.b, 0.55f * pulse), Vec3(0, 0, 1), false, false, nullptr, &add);
            float rr = 14.f + 4.f * rar;
            float z = gz + 1.2f;
            out.quad(ringT, true, World::to3D(in.x - rr, in.y + rr, z), World::to3D(in.x + rr, in.y + rr, z),
                     World::to3D(in.x + rr, in.y - rr, z), World::to3D(in.x - rr, in.y - rr, z), 0, 0, 1, 1,
                     Color(c.r, c.g, c.b, 0.8f * pulse), Vec3(0, 0, 1), false, false, nullptr, &add);
        }
        // Com sombras reais, modelos e sprites projetam a própria sombra: sem a sombra redonda.
        bool realShadow = out.lighting.shadows || !out.lighting.shadowLights.empty();
        // Sombra de contato: com sombras reais, uma mancha pequena e suave logo embaixo (o objeto "pisa" no
        // chão mesmo com o sol de lado). Some quando o objeto sobe (pulo).
        if (realShadow && !t.detail && out.lighting.aoStrength > 0 && above < t.h * 0.6f + 4.f) {
            if (shadowTex < 0) shadowTex = out.texture(kBuiltinShadow);
            float fade = 1.f - clampf(above / (t.h * 0.6f + 4.f), 0.f, 1.f);
            float hx = std::max(6.f, t.w * 0.6f), hy = hx * 0.7f, z = gz + 0.5f;   // pegada = caixa de colisão
            out.quad(shadowTex, true, World::to3D(in.x - hx, in.y + hy, z), World::to3D(in.x + hx, in.y + hy, z),
                     World::to3D(in.x + hx, in.y - hy, z), World::to3D(in.x - hx, in.y - hy, z), 0, 0, 1, 1,
                     Color(0, 0, 0, 0.55f * out.lighting.aoStrength * fade));
        }
        if (t.shadow && !realShadow) {
            if (shadowTex < 0) shadowTex = out.texture(kBuiltinShadow);
            float sw = std::max(8.f, t.w * 1.4f) * t.shadowScale / (1.f + std::max(0.f, above) / 48.f);
            float hx = sw * 0.5f, hy = sw * 0.35f, z = gz + 0.6f;
            out.quad(shadowTex, true, World::to3D(in.x - hx, in.y + hy, z), World::to3D(in.x + hx, in.y + hy, z),
                     World::to3D(in.x + hx, in.y - hy, z), World::to3D(in.x - hx, in.y - hy, z), 0, 0, 1, 1, Color(0, 0, 0, 0.4f));
        }
        if (!t.modelPath.empty()) {
            std::shared_ptr<const Model3D> m = loadModel(t.modelPath);
            if (m->ok()) {
                drawModel(w, *m, t, in, baseZ, out);
                continue;
            }
        }
        int sheet = -1;
        int frame = w.currentFrame(in, &sheet);
        int tex = sheetTex(w, out, sheet);
        float sw = t.w * std::max(0.f, in.look), shh = t.h * std::max(0.f, in.look), u0 = 0, v0 = 0, u1 = 1, v1 = 1;
        Color col(1, 1, 1, a);
        if (tex >= 0) {
            const SheetRT& sh = w.sheets[(size_t)sheet];
            sw = sh.frameW * t.scale * std::max(0.f, in.look);
            shh = sh.frameH * t.scale * std::max(0.f, in.look);
            frameUV(sh, frame, u0, v0, u1, v1);
            if (in.facingLeft) std::swap(u0, u1);
        } else {
            col = Color(0.95f, 0.6f, 0.3f, a);
        }
        // Sprite em pé no ponto dos pés, virado para a câmera (gira só em torno do eixo vertical).
        Vec3 base = World::to3D(in.x, in.y, baseZ);
        Vec3 l = base - right * (sw * 0.5f), r = base + right * (sw * 0.5f);
        Vec3 up(0, 0, shh);
        if (in.rot != 0) {   // giro no plano do sprite, em volta do centro
            float ra = -in.rot * 3.14159265f / 180.f, rc = std::cos(ra), rs = std::sin(ra);
            Vec3 ctr = base + Vec3(0, 0, shh * 0.5f);
            Vec3 hx = right * (sw * 0.5f), hy(0, 0, shh * 0.5f);
            Vec3 ax = hx * rc + hy * rs, ay = hy * rc - hx * rs;
            out.quad(tex, false, ctr - ax - ay, ctr + ax - ay, ctr + ax + ay, ctr - ax + ay, u0, v0, u1, v1, col, Vec3(0, 0, 1), false);
            continue;
        }
        // Sprite em pé: iluminado como o chão (normal para cima). A sombra real vem de uma cópia do recorte
        // virada para o sol, que só existe no mapa de sombras; o sprite visível consulta a sombra um pouco
        // deslocado para o sol, para não ficar dentro da própria silhueta.
        out.quad(tex, false, l, r, r + up, l + up, u0, v0, u1, v1, col, Vec3(0, 0, 1), false);
        if (realShadow) {
            Batch3D& vis = out.batch(tex, false, false);
            vis.shadowPush = std::max(vis.shadowPush, sw * 0.55f + 2.f);
            // Silhueta virada para o sol; sem sol com sombra, para a luz com sombra mais próxima.
            Vec3 sh(out.lighting.sunDir.x, out.lighting.sunDir.y, 0);
            if (!out.lighting.shadows) {
                float best = 1e30f;
                for (int li : out.lighting.shadowLights) {
                    Vec3 d = out.lighting.lights[(size_t)li].pos - base;
                    d.z = 0;
                    if (d.length() < best) { best = d.length(); sh = d; }
                }
            }
            Vec3 across = sh.length() > 0.05f ? Vec3(-sh.y, sh.x, 0).normalized() : right;
            Vec3 sl = base - across * (sw * 0.5f), sr = base + across * (sw * 0.5f);
            out.quad(tex, false, sl, sr, sr + up, sl + up, u0, v0, u1, v1, col, Vec3(0, 0, 1), true, true);
        }
    }
}

// Resumo (FNV-1a de 64 bits) de tudo o que a geometria dos tiles usa. Custa microssegundos (só lê inteiros),
// bem menos que montar milhares de faces com oclusão a cada quadro.
struct KeyHash {
    uint64_t h = 1469598103934665603ull;
    void bytes(const void* p, size_t n) {
        const unsigned char* c = (const unsigned char*)p;
        for (size_t i = 0; i < n; ++i) { h ^= c[i]; h *= 1099511628211ull; }
    }
    template <class T> void pod(const T& v) { bytes(&v, sizeof v); }
    void str(const std::string& s) { pod(s.size()); bytes(s.data(), s.size()); }
};

uint64_t staticGeometryKey(const World& w, float aoStrength, bool caustics) {
    KeyHash k;
    k.pod(w.tileSize); k.pod(w.cols); k.pod(w.rows); k.pod(aoStrength); k.pod(caustics);
    k.str(w.dir());
    std::vector<char> sheetUsed(w.sheets.size(), 0);
    for (const LayerRT& l : w.layers) {
        k.pod((int)l.kind); k.pod(l.visible);
        if (l.kind != LayerKind::Tiles || !l.visible) continue;
        k.pod(l.sheet); k.pod(l.opacity); k.pod(l.height3d); k.pod(l.elevation3d); k.pod(l.water); k.pod(l.terrain);
        k.pod(l.waterDepth); k.pod(l.waterColor); k.pod(l.caustics);
        k.pod(l.tiles.size());
        if (!l.tiles.empty()) k.bytes(l.tiles.data(), l.tiles.size() * sizeof(int));
        if (l.sheet >= 0 && (size_t)l.sheet < sheetUsed.size()) sheetUsed[(size_t)l.sheet] = 1;
    }
    k.pod(w.terrainH.size());
    if (!w.terrainH.empty()) k.bytes(w.terrainH.data(), w.terrainH.size() * sizeof(float));
    for (size_t i = 0; i < w.sheets.size(); ++i) {
        if (!sheetUsed[i]) continue;
        const SheetRT& s = w.sheets[i];
        k.str(s.file); k.pod(s.imgW); k.pod(s.imgH); k.pod(s.frameW); k.pod(s.frameH); k.pod(s.cols); k.pod(s.rows);
        // Tiles animados: o quadro atual de cada animação (a geometria muda só quando o quadro troca).
        for (const auto& a : s.tileAnims) { k.pod(a.first); k.pod(s.animatedTile(a.first, w.time)); }
    }
    return k.h;
}

} // namespace

void buildScene3D(const World& w, const View3D& view, DrawList3D& out) {
    out.clearAll();
    // A lista é reaproveitada entre quadros (o app usa sempre a mesma): as luzes do quadro anterior saem. Sem isto
    // elas se acumulavam a cada quadro (centenas de luzes repetidas em poucos segundos: o jogo ia a poucos FPS).
    out.lighting.lights.clear();
    out.lighting.shadowLights.clear();
    out.clear = w.bgColor;
    out.viewProj = view.viewProj;
    out.post = w.post;
    // Iluminação: sol (direção a partir de yaw/pitch), ambiente, sombras e luzes pontuais.
    const World::Light3D& L = w.light3d;
    Lighting3D& lt = out.lighting;
    const float d2r = 3.14159265f / 180.f;
    float yaw = L.sunYaw * d2r, pitch = L.sunPitch * d2r;
    lt.sunDir = Vec3(std::cos(pitch) * std::sin(yaw), std::cos(pitch) * std::cos(yaw), std::sin(pitch)).normalized();
    lt.sun = Color(L.sunColor.r * L.sunIntensity, L.sunColor.g * L.sunIntensity, L.sunColor.b * L.sunIntensity, 1);
    lt.ambient = Color(L.ambientColor.r * L.ambient, L.ambientColor.g * L.ambient, L.ambientColor.b * L.ambient, 1);
    lt.ambientGround = Color(-1, -1, -1, 1);   // sem luz do chão: igual à ambiente
    if (L.hemisphere) {
        // Céu: a cor do topo do céu (ou a do ambiente) por cima; chão: a cor escolhida, mais fraca, por baixo.
        Color top = L.sky ? L.skyTop : L.ambientColor;
        float k = L.ambient * 1.15f;
        lt.ambient = Color((top.r * 0.5f + L.ambientColor.r * 0.5f) * k, (top.g * 0.5f + L.ambientColor.g * 0.5f) * k,
                           (top.b * 0.5f + L.ambientColor.b * 0.5f) * k, 1);
        lt.ambientGround = Color(L.groundColor.r * L.ambient * 0.75f, L.groundColor.g * L.ambient * 0.75f,
                                 L.groundColor.b * L.ambient * 0.75f, 1);
    }
    const int quality = graphicsQuality();
    lt.shadows = L.shadows && L.sunIntensity > 0 && quality >= 1;
    lt.refraction = quality >= 1;
    lt.eye = view.eye;
    lt.sky = L.sky;
    lt.skyTop = L.skyTop;
    lt.skyHorizon = L.skyHorizon;
    // A neblina tem a cor do horizonte (ou do fundo sem céu): objetos distantes "somem" no céu.
    lt.fog = L.sky ? L.skyHorizon : w.bgColor;
    {
        // Horizonte: ponto bem distante à frente, na altura dos olhos.
        Vec3 f = view.target - view.eye;
        f.z = 0;
        float sx, sy, dd;
        if (f.length() < 1e-4f) lt.horizonY = -1.f;   // olhando reto para baixo: céu fora da tela
        else if (view.toScreen(view.eye + f.normalized() * 1e5f, sx, sy, dd)) lt.horizonY = sy / (float)view.vh;
        else lt.horizonY = -1.f;
    }
    lt.reflections = L.reflections && quality >= 2;
    // Raios de sol: só com o sol na frente da câmera (perto da tela) e na qualidade média ou alta.
    out.post.godRays = 0;
    if (L.godRays > 0 && quality >= 1 && L.sunIntensity > 0) {
        float sx, sy, dd;
        if (view.toScreen(view.eye + lt.sunDir * 1e5f, sx, sy, dd)) {
            float ux = sx / (float)view.vw, uy = 1.f - sy / (float)view.vh;
            float out_ = std::max(std::max(-ux, ux - 1.f), std::max(-uy, uy - 1.f));   // quanto passa da borda
            float k = 1.f - clampf(out_ / 0.8f, 0.f, 1.f);
            if (k > 0) {
                out.post.godRays = L.godRays * k;
                out.post.sunX = ux;
                out.post.sunY = uy;
                out.post.sunColor = L.sunColor;
            }
        }
    }
    lt.probe = view.target + Vec3(0, 0, 1.5f * w.tileSize);   // altura de quem anda pela fase
    lt.fogStart = L.fogStart * w.tileSize;
    lt.fogEnd = L.fogEnd * w.tileSize;
    {
        // Câmera do sol: ortográfica, centrada no alvo da câmera, cobrindo a área visível.
        float R = clampf((view.eye - view.target).length() * 1.8f, 256.f, 3000.f);
        Vec3 upv = std::fabs(lt.sunDir.z) > 0.98f ? Vec3(0, 1, 0) : Vec3(0, 0, 1);
        Mat4 lv = Mat4::lookAt(view.target + lt.sunDir * (R * 2.f), view.target, upv);
        lt.lightViewProj = Mat4::ortho(-R, R, -R, R, R * 0.5f, R * 4.f) * lv;
    }
    std::vector<std::pair<float, PointLight3D>> lights;
    for (const Instance& in : w.instances) {
        const TypeRT& t = w.types[(size_t)in.type];
        if (in.dead || !t.light) continue;
        float base = t.moves() ? in.z : w.cellTopAt(in.x, in.y) + in.z;
        PointLight3D pl;
        pl.pos = World::to3D(in.x, in.y - 0.01f, base + t.h * 0.8f);
        float k = t.lightIntensity;
        if (t.lightFlicker) k *= 0.85f + 0.15f * std::sin(w.time * 13.f + in.uid * 1.7f) * std::sin(w.time * 7.3f + in.uid);
        pl.color = Color(t.lightColor.r * k, t.lightColor.g * k, t.lightColor.b * k, 1);
        pl.radius = t.lightRadius;
        pl.shadow = t.lightShadows && w.light3d.pointShadows;
        lights.push_back({(pl.pos - view.target).length(), pl});
    }
    std::sort(lights.begin(), lights.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < lights.size() && i < kMaxSceneLights; ++i) {
        lt.lights.push_back(lights[i].second);
        size_t maxShadow = quality >= 2 ? kMaxShadowLights : quality == 1 ? 1 : 0;
        if (lights[i].second.shadow && lt.shadowLights.size() < maxShadow) lt.shadowLights.push_back((int)i);
    }
    const float aoStrength = quality >= 1 ? L.ao : 0.f;
    lt.aoStrength = aoStrength;
    lt.time = w.time;
    // Tiles (blocos, chão, água, relevo): geometria estática guardada entre quadros; só é refeita quando algo que
    // ela usa muda (tiles, camadas, relevo, quadro dos tiles animados, qualidade). Os lotes dos tiles vêm primeiro;
    // objetos com a mesma textura e material continuam no mesmo lote (opacos: a ordem não muda o resultado).
    DrawList3D::StaticCache& sc = out.staticCache;
    const uint64_t key = staticGeometryKey(w, aoStrength, quality >= 1);
    if (!sc.valid || sc.key != key) {
        DrawList3D tmp;
        AoGrid aoGrid(w);
        WaterInfo waterInfo(w, quality >= 1);
        for (const LayerRT& l : w.layers)
            if (l.visible && l.kind == LayerKind::Tiles) buildTiles(w, l, aoGrid, aoStrength, waterInfo, tmp);
        sc.textures = std::move(tmp.textures);
        sc.batches = std::move(tmp.batches);
        sc.key = key;
        sc.valid = true;
        ++sc.rebuilds;
    }
    out.textures = sc.textures;
    for (const Batch3D& b : sc.batches) out.appendCopy(b);
    for (size_t i = 0; i < w.layers.size(); ++i) {
        const LayerRT& l = w.layers[i];
        if (l.visible && l.kind == LayerKind::Objects) {
            int pi = w.playerIndex();
            if ((pi >= 0 && w.instances[(size_t)pi].layer == (int)i) || (pi < 0 && (int)i == 0)) buildDecals3D(w, out);
            buildObjects(w, view, (int)i, out);
        }
    }
    // Partículas: quadrados virados para a câmera (chuva: riscos em pé), translúcidas, sem luz.
    if (!w.particles.empty()) {
        int ptex = out.texture(kBuiltinParticle);
        Material3D glow;
        glow.additive = true;
        for (const Particle& p : w.particles) {
            float k = p.life > 0 ? std::min(1.f, p.age / p.life) : 1.f;
            float size = p.size0 + (p.size1 - p.size0) * k;
            Color col(p.c0.r + (p.c1.r - p.c0.r) * k, p.c0.g + (p.c1.g - p.c0.g) * k, p.c0.b + (p.c1.b - p.c0.b) * k,
                      p.c0.a + (p.c1.a - p.c0.a) * k);
            Vec3 c3 = World::to3D(p.x, p.y, p.z);
            Vec3 r = view.right * (size * 0.5f);
            Vec3 u = p.streak ? Vec3(0, 0, size * 3.f) : view.up * (size * 0.5f);
            out.quad(ptex, true, c3 - r - u, c3 + r - u, c3 + r + u, c3 - r + u, 0, 0, 1, 1, col, Vec3(0, 0, 1), false, false,
                     nullptr, p.additive ? &glow : nullptr);
        }
    }
    buildSkillFx3D(w, view, out);
    assignLights(out, kLightChunkTiles * w.tileSize);
    sortTranslucent(out, view.eye);
}

void sortTranslucent(DrawList3D& out, Vec3 eye) {
    // Transparentes iluminados (vidro, água): triângulos do mais longe para o mais perto, e os lotes também,
    // para a mistura sair certa. Sombras redondas (não iluminadas, no chão) vão antes de todos.
    auto dist = [&](const Vertex3D* t) {
        Vec3 c((t[0].x + t[1].x + t[2].x) / 3.f, (t[0].y + t[1].y + t[2].y) / 3.f, (t[0].z + t[1].z + t[2].z) / 3.f);
        return (c - eye).length();
    };
    std::vector<std::pair<float, size_t>> order;
    for (size_t i = 0; i < out.batches.size(); ++i) {
        Batch3D& b = out.batches[i];
        if (!b.translucent || !b.mat.blend || b.verts.size() < 3) continue;
        size_t n = b.verts.size() / 3;
        std::vector<std::pair<float, size_t>> tris(n);
        for (size_t k = 0; k < n; ++k) tris[k] = {dist(&b.verts[k * 3]), k};
        std::sort(tris.begin(), tris.end(), [](const auto& a, const auto& c) { return a.first > c.first; });
        std::vector<Vertex3D> sorted;
        sorted.reserve(b.verts.size());
        for (auto& t : tris) sorted.insert(sorted.end(), b.verts.begin() + (long)(t.second * 3), b.verts.begin() + (long)(t.second * 3 + 3));
        b.verts.swap(sorted);
        order.push_back({tris.front().first, i});
    }
    if (order.empty()) return;
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& c) { return a.first > c.first; });
    std::vector<Batch3D> res;
    res.reserve(out.batches.size());
    for (Batch3D& b : out.batches) if (!(b.translucent && b.mat.blend)) res.push_back(std::move(b));
    for (auto& o : order) res.push_back(std::move(out.batches[o.second]));
    out.batches = std::move(res);
}

void assignLights(DrawList3D& out, float chunk) {
    const std::vector<PointLight3D>& L = out.lighting.lights;
    struct Box { Vec3 lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f}; };
    auto grow = [](Box& b, const Vertex3D& v) {
        b.lo = Vec3(std::min(b.lo.x, v.x), std::min(b.lo.y, v.y), std::min(b.lo.z, v.z));
        b.hi = Vec3(std::max(b.hi.x, v.x), std::max(b.hi.y, v.y), std::max(b.hi.z, v.z));
    };
    auto bounds = [&](const std::vector<Vertex3D>& vs) {
        Box b;
        for (const Vertex3D& v : vs) grow(b, v);
        return b;
    };
    // Distância de uma luz até a caixa do lote, relativa ao alcance (< 1 = alcança). Comparada ao quadrado: sem raiz.
    auto reach2 = [](const PointLight3D& p, const Box& b) {
        Vec3 q(clampf(p.pos.x, b.lo.x, b.hi.x), clampf(p.pos.y, b.lo.y, b.hi.y), clampf(p.pos.z, b.lo.z, b.hi.z));
        Vec3 d = q - p.pos;
        float r = std::max(1.f, p.radius);
        return d.dot(d) / (r * r);
    };
    auto needs = [&](const Batch3D& b) { return (!b.translucent || b.mat.blend) && !b.shadowOnly && !b.verts.empty(); };
    // Caixa de cada lote: calculada uma só vez (antes eram 3 passadas por todos os vértices).
    std::vector<Box> box(out.batches.size());
    for (size_t i = 0; i < out.batches.size(); ++i)
        if (needs(out.batches[i])) box[i] = bounds(out.batches[i].verts);
    // Mais de 8 luzes alcançando um lote: divide-o em pedaços do mapa (chunk × chunk px), cada um com as suas.
    if (L.size() > kMaxBatchLights) {
        std::vector<Batch3D> res;
        std::vector<Box> resBox;
        res.reserve(out.batches.size());
        resBox.reserve(out.batches.size());
        for (size_t bi = 0; bi < out.batches.size(); ++bi) {
            Batch3D& b = out.batches[bi];
            int nl = 0;
            if (needs(b) && b.region < 0)
                for (const PointLight3D& p : L) nl += reach2(p, box[bi]) < 1.f;
            if (nl <= (int)kMaxBatchLights) {
                res.push_back(std::move(b));
                resBox.push_back(box[bi]);
                continue;
            }
            // Os vértices saem do lote antes: cada pedaço novo copia só a configuração (material, textura),
            // não a lista inteira de vértices (era o que deixava cenas com muitas luzes lentas).
            std::vector<Vertex3D> src = std::move(b.verts);
            b.verts.clear();
            // Pedaços numa grade simples sobre a caixa do lote (sem mapa por triângulo).
            const Box& bb = box[bi];
            int x0 = (int)std::floor(bb.lo.x / chunk), y0 = (int)std::floor(bb.lo.y / chunk);
            int nx = (int)std::floor(bb.hi.x / chunk) - x0 + 1, ny = (int)std::floor(bb.hi.y / chunk) - y0 + 1;
            // 1) pedaço de cada triângulo e quantos cabem em cada um; 2) reserva; 3) copia de 3 em 3 vértices.
            const size_t ntri = src.size() / 3;
            std::vector<int> cell(ntri);
            std::vector<size_t> perCell((size_t)std::max(1, nx * ny), 0);
            for (size_t t = 0; t < ntri; ++t) {
                const Vertex3D* v = &src[t * 3];
                float cx = (v[0].x + v[1].x + v[2].x) / 3.f, cy = (v[0].y + v[1].y + v[2].y) / 3.f;
                int gx = std::min(nx - 1, std::max(0, (int)std::floor(cx / chunk) - x0));
                int gy = std::min(ny - 1, std::max(0, (int)std::floor(cy / chunk) - y0));
                cell[t] = gy * nx + gx;
                ++perCell[(size_t)cell[t]];
            }
            std::vector<int> where(perCell.size(), -1);
            for (size_t t = 0; t < ntri; ++t) {
                int& slot = where[(size_t)cell[t]];
                if (slot < 0) {
                    res.push_back(b);
                    res.back().verts = out.takeSpare();
                    res.back().verts.reserve(perCell[(size_t)cell[t]] * 3);
                    resBox.push_back(Box());
                    slot = (int)res.size() - 1;
                }
                std::vector<Vertex3D>& dst = res[(size_t)slot].verts;
                Box& db = resBox[(size_t)slot];
                const Vertex3D* v = &src[t * 3];
                dst.insert(dst.end(), v, v + 3);
                grow(db, v[0]);
                grow(db, v[1]);
                grow(db, v[2]);
            }
            out.recycle(std::move(src));
        }
        out.batches = std::move(res);
        box = std::move(resBox);
    }
    // Cada pixel soma as luzes do seu lote: na qualidade baixa só as 3 mais perto (média 6, alta 8).
    const int q = graphicsQuality();
    const size_t maxL = q <= 0 ? 3 : q == 1 ? 6 : kMaxBatchLights;
    std::vector<std::pair<float, int>> cand;
    for (size_t bi = 0; bi < out.batches.size(); ++bi) {
        Batch3D& b = out.batches[bi];
        b.lights.clear();
        b.lightsAssigned = true;
        if (!needs(b) || L.empty()) continue;
        cand.clear();
        for (size_t i = 0; i < L.size(); ++i) {
            float r = reach2(L[i], box[bi]);
            if (r < 1.f) cand.push_back({r, (int)i});
        }
        std::sort(cand.begin(), cand.end());
        for (size_t i = 0; i < cand.size() && i < maxL; ++i) b.lights.push_back(cand[i].second);
    }
}

} // namespace mg
