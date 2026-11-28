#include "Scene3D.h"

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
    float zfar = std::max(4000.f, distance * 20.f);
    v.viewProj = Mat4::perspective(fovDeg * d2r, aspect, std::max(1.f, distance * 0.05f), zfar) *
                 Mat4::lookAt(v.eye, target, Vec3(0, 0, 1));
    return v;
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

Color shade(Color base, float k) { return Color(base.r * k, base.g * k, base.b * k, base.a); }

void buildTiles(const World& w, const LayerRT& l, DrawList3D& out) {
    int tex = sheetTex(w, out, l.sheet);
    const SheetRT* sh = l.sheet >= 0 ? &w.sheets[(size_t)l.sheet] : nullptr;
    const float ts = (float)w.tileSize;
    const float z0 = l.elevation3d, h = l.height3d;
    auto at = [&](int c, int r) { return (c < 0 || r < 0 || c >= w.cols || r >= w.rows) ? -1 : l.tiles[(size_t)(r * w.cols + c)]; };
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
            Vec3 a = World::to3D(x0, y1, zt), b = World::to3D(x1, y1, zt), cc = World::to3D(x1, y0, zt), d = World::to3D(x0, y0, zt);
            out.quad(tex, false, a, b, cc, d, u0, v0, u1, v1, base);
            if (h <= 0) continue;
            // Laterais: só as que não encostam num bloco vizinho da mesma camada.
            // Luz fixa vinda do sul/leste: cada lado com um tom.
            Color dark = shade(base, 0.62f), mid = shade(base, 0.78f), light = shade(base, 0.9f);
            if (at(c, r + 1) < 0)  // sul
                out.quad(tex, false, World::to3D(x0, y1, z0), World::to3D(x1, y1, z0), World::to3D(x1, y1, zt), World::to3D(x0, y1, zt), u0, v0, u1, v1, light);
            if (at(c, r - 1) < 0)  // norte
                out.quad(tex, false, World::to3D(x1, y0, z0), World::to3D(x0, y0, z0), World::to3D(x0, y0, zt), World::to3D(x1, y0, zt), u0, v0, u1, v1, dark);
            if (at(c + 1, r) < 0)  // leste
                out.quad(tex, false, World::to3D(x1, y1, z0), World::to3D(x1, y0, z0), World::to3D(x1, y0, zt), World::to3D(x1, y1, zt), u0, v0, u1, v1, mid);
            if (at(c - 1, r) < 0)  // oeste
                out.quad(tex, false, World::to3D(x0, y0, z0), World::to3D(x0, y1, z0), World::to3D(x0, y1, zt), World::to3D(x0, y0, zt), u0, v0, u1, v1, mid);
        }
    }
}

// Modelo 3D no lugar do objeto: altura ajustada à caixa de colisão (× escala do tipo), base no chão,
// girado para a direção do movimento. Luz fixa calculada pelas normais (vem do sudeste, de cima).
void drawModel(const World& w, const Model3D& m, const TypeRT& t, const Instance& in, float baseZ, DrawList3D& out) {
    // Animação do estado atual (ou repouso). Parado/andando/escada repetem; pulo, ataque e dano tocam uma vez.
    const std::vector<ModelPart>* parts = &m.parts;
    static thread_local std::vector<ModelPart> posed;
    if (!m.animations.empty()) {
        std::string state = w.previewClock ? "idle" : animStateName(in.state);
        auto ch = t.modelAnims.find(state);
        int anim = m.animationForState(state, ch == t.modelAnims.end() ? "" : ch->second);
        auto loops = [](const std::string& st) { return st == "idle" || st == "walk" || st == "climb"; };
        if (anim >= 0) {
            m.pose(anim, w.previewClock ? w.time : in.stateTime, loops(state), posed);
            parts = &posed;
            // Transição suave: nos primeiros instantes do estado novo, mistura com a animação anterior.
            if (!w.previewClock && t.modelBlend > 0 && in.blendTime < t.modelBlend && in.prevState != in.state) {
                std::string prev = animStateName(in.prevState);
                auto pc = t.modelAnims.find(prev);
                int pa = m.animationForState(prev, pc == t.modelAnims.end() ? "" : pc->second);
                if (pa >= 0 && pa != anim) {
                    static thread_local std::vector<ModelPart> from, mixed;
                    m.pose(pa, in.prevStateTime + in.blendTime, loops(prev), from);
                    blendPoses(from, posed, in.blendTime / t.modelBlend, mixed);
                    parts = &mixed;
                }
            }
        }
    }
    float mh = std::max(1e-4f, m.max.y - m.min.y);
    float s = t.h * 1.2f / mh * t.modelScale;
    float cx = (m.min.x + m.max.x) * 0.5f, cz = (m.min.z + m.max.z) * 0.5f;
    float th = (in.heading + t.modelYaw) * 3.14159265f / 180.f;
    float c = std::cos(th), sn = std::sin(th);
    const Vec3 light = Vec3(0.45f, 0.55f, 0.7f).normalized();
    for (const ModelPart& p : *parts) {
        int tex = p.texture.empty() ? -1 : out.texture(p.texture);
        Batch3D& b = out.batch(tex, false);
        b.verts.reserve(b.verts.size() + p.verts.size());
        for (const ModelVertex& v : p.verts) {
            // Arquivo: Y para cima, frente em +Z. Mapa: x leste, y sul (frente do modelo), z para cima.
            float lx = (v.pos.x - cx) * s, ly = (v.pos.z - cz) * s, lz = (v.pos.y - m.min.y) * s;
            float x = lx * c + ly * sn, y = -lx * sn + ly * c;
            float nx = v.normal.x * c + v.normal.z * sn, ny = -v.normal.x * sn + v.normal.z * c, nz = v.normal.y;
            // Iluminação dos dois lados: arquivos .obj com faces "viradas para dentro" não ficam escuros.
            float k = 0.45f + 0.55f * std::fabs(nx * light.x + ny * light.y + nz * light.z);
            Vec3 pos = World::to3D(in.x + x, in.y + y, baseZ + lz);
            b.verts.push_back(Vertex3D{pos.x, pos.y, pos.z, v.u, v.v, p.color.r * k, p.color.g * k, p.color.b * k, p.color.a});
        }
    }
}

void buildObjects(const World& w, const View3D& view, int layerIdx, DrawList3D& out) {
    Vec3 right = view.right;
    right.z = 0;
    right = right.normalized();
    int shadowTex = -1;
    for (const Instance& in : w.instances) {
        if (in.layer != layerIdx || in.dead) continue;
        const TypeRT& t = w.types[(size_t)in.type];
        float a = (in.invuln > 0 && ((int)(w.time * 16) & 1)) ? 0.35f : 1.f;
        // Quem se move tem altura própria (pulo, queda); objetos parados ficam sobre o que há na célula.
        bool mover = t.moves();
        float gz = mover ? w.groundUnder(in.box(t), in.z) : w.cellTopAt(in.x, in.y);
        float baseZ = mover ? in.z : gz + in.z;
        float above = baseZ - gz;
        if (t.shadow) {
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
        float sw = t.w, shh = t.h, u0 = 0, v0 = 0, u1 = 1, v1 = 1;
        Color col(1, 1, 1, a);
        if (tex >= 0) {
            const SheetRT& sh = w.sheets[(size_t)sheet];
            sw = sh.frameW * t.scale;
            shh = sh.frameH * t.scale;
            frameUV(sh, frame, u0, v0, u1, v1);
            if (in.facingLeft) std::swap(u0, u1);
        } else {
            col = Color(0.95f, 0.6f, 0.3f, a);
        }
        // Sprite em pé no ponto dos pés, virado para a câmera (gira só em torno do eixo vertical).
        Vec3 base = World::to3D(in.x, in.y, baseZ);
        Vec3 l = base - right * (sw * 0.5f), r = base + right * (sw * 0.5f);
        Vec3 up(0, 0, shh);
        out.quad(tex, false, l, r, r + up, l + up, u0, v0, u1, v1, col);
    }
}

} // namespace

void buildScene3D(const World& w, const View3D& view, DrawList3D& out) {
    out.clearAll();
    out.clear = w.bgColor;
    out.viewProj = view.viewProj;
    for (size_t i = 0; i < w.layers.size(); ++i) {
        const LayerRT& l = w.layers[i];
        if (!l.visible) continue;
        if (l.kind == LayerKind::Tiles) buildTiles(w, l, out);
        else if (l.kind == LayerKind::Objects) buildObjects(w, view, (int)i, out);
    }
}

} // namespace mg
