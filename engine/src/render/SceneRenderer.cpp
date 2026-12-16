#include "SceneRenderer.h"

#include <set>

#include <algorithm>
#include <cmath>

#include "../game/Project.h"
#include "Image.h"

namespace mg {

namespace {

struct Ctx {
    const World& w;
    const Camera2D& cam;
    int vw, vh;
    DrawList& out;
};

int sheetTex(Ctx& c, int sheet) {
    if (sheet < 0) return -1;
    const SheetRT& s = c.w.sheets[(size_t)sheet];
    if (s.file.empty()) return -1;
    return c.out.texture(joinPath(c.w.dir(), s.file));
}

void addSprite(Ctx& c, int tex, const SheetRT& s, int frame, float x0, float y0, float x1, float y1, bool flip,
               Color col) {
    Rect fr = s.frameRect(frame);
    // Encolhe 1/100 de texel para evitar "sangrar" o quadro vizinho com filtragem nearest.
    const float e = 0.01f;
    float u0 = (fr.x + e) / s.imgW, u1 = (fr.right() - e) / s.imgW;
    float v0 = (fr.y + e) / s.imgH, v1 = (fr.bottom() - e) / s.imgH;
    if (flip) std::swap(u0, u1);
    c.out.quads.push_back(Quad{tex, x0, y0, x1, y1, u0, v0, u1, v1, col});
}

// Efeito do objeto (o da regra vence o fixo do tipo); "tom" usa a cor do quadrado como cor-alvo.
void applyFx(Quad& q, const Instance& in, const TypeRT& t) {
    int fx = in.fx ? in.fx : t.fxDefault;
    if (!fx) return;
    q.fx = (uint8_t)fx;
    q.fxAmount = in.fx ? in.fxAmount : t.fxDefaultAmount;
    if (fx == 2) { q.color.r = 1; q.color.g = 0.25f; q.color.b = 0.25f; }   // tom: vermelho (dano, fúria)
}

bool offscreen(const Ctx& c, float x0, float y0, float x1, float y1) {
    const float m = 4;
    return x1 < -m || y1 < -m || x0 > c.vw + m || y0 > c.vh + m;
}

Color typeColor(int type) {
    static const Color pal[] = {{0.95f, 0.45f, 0.3f}, {0.3f, 0.7f, 0.95f}, {0.95f, 0.85f, 0.3f},
                                {0.55f, 0.85f, 0.4f}, {0.8f, 0.5f, 0.9f}, {0.4f, 0.9f, 0.8f}};
    return pal[(size_t)std::abs(type) % 6];
}

// Faixa de células visíveis (com margem) para a câmera e o fator de paralaxe da camada.
void visibleCells(const Ctx& c, float ex, float ey, int& c0, int& c1, int& r0, int& r1) {
    const World& w = c.w;
    float s = c.cam.scale;
    int ts = w.tileSize;
    if (!w.iso) {
        c0 = std::max(0, (int)std::floor(ex / ts));
        c1 = std::min(w.cols - 1, (int)std::floor((ex + c.vw / s) / ts));
        r0 = std::max(0, (int)std::floor(ey / ts));
        r1 = std::min(w.rows - 1, (int)std::floor((ey + c.vh / s) / ts));
        return;
    }
    // Isométrico: volta os 4 cantos da tela para o mapa e pega o retângulo que os contém.
    float minX = 1e30f, maxX = -1e30f, minY = 1e30f, maxY = -1e30f;
    const float corners[4][2] = {{0, 0}, {(float)c.vw, 0}, {0, (float)c.vh}, {(float)c.vw, (float)c.vh}};
    for (auto& k : corners) {
        Vec2 m = w.unproject(ex + k[0] / s, ey + k[1] / s);
        minX = std::min(minX, m.x); maxX = std::max(maxX, m.x);
        minY = std::min(minY, m.y); maxY = std::max(maxY, m.y);
    }
    c0 = std::max(0, (int)std::floor(minX / ts) - 1);
    c1 = std::min(w.cols - 1, (int)std::floor(maxX / ts) + 4);   // margem para tiles altos
    r0 = std::max(0, (int)std::floor(minY / ts) - 1);
    r1 = std::min(w.rows - 1, (int)std::floor(maxY / ts) + 4);
}

void drawTile(Ctx& c, const LayerRT& l, int tex, int col, int r, int v, float ex, float ey, float alpha) {
    const World& w = c.w;
    float s = c.cam.scale;
    int ts = w.tileSize;
    float x0, y0, x1, y1;
    if (!w.iso) {
        // Arredonda as bordas para pixels inteiros: tiles vizinhos não deixam frestas.
        x0 = std::round((col * ts - ex) * s); x1 = std::round(((col + 1) * ts - ex) * s);
        y0 = std::round((r * ts - ey) * s); y1 = std::round(((r + 1) * ts - ey) * s);
    } else {
        // Losango de 2ts × ts; a imagem do tile fica com a base alinhada à base do losango
        // (tiles mais altos que o losango viram "blocos" com altura).
        Vec2 top = w.project((float)(col * ts), (float)(r * ts));
        float k = 1;
        float fh = (float)ts;
        if (tex >= 0) {
            const SheetRT& sh = w.sheets[(size_t)l.sheet];
            k = 2.f * ts / sh.frameW;
            fh = sh.frameH * k;
        }
        float bottom = top.y + ts;
        x0 = std::round((top.x - ts - ex) * s); x1 = std::round((top.x + ts - ex) * s);
        y1 = std::round((bottom - ey) * s); y0 = std::round((bottom - fh - ey) * s);
    }
    if (offscreen(c, x0, y0, x1, y1)) return;
    if (tex >= 0) {
        const SheetRT& sh = w.sheets[(size_t)l.sheet];
        addSprite(c, tex, sh, sh.animatedTile(v, w.time), x0, y0, x1, y1, false, Color(1, 1, 1, alpha));
    } else if (w.iso) {
        int d = c.out.texture(kBuiltinDiamondFill);
        c.out.quads.push_back(Quad{d, x0, y0, x1, y1, 0, 0, 1, 1, Color(0.8f, 0.2f, 0.8f, alpha)});
    } else {
        c.out.quads.push_back(Quad{-1, x0, y0, x1, y1, 0, 0, 1, 1, Color(0.8f, 0.2f, 0.8f, alpha)});
    }
}

void drawTiles(Ctx& c, const LayerRT& l, float ex, float ey, float alpha) {
    const World& w = c.w;
    int c0, c1, r0, r1;
    visibleCells(c, ex, ey, c0, c1, r0, r1);
    int tex = sheetTex(c, l.sheet);
    if (!w.iso) {
        for (int r = r0; r <= r1; ++r)
            for (int col = c0; col <= c1; ++col) {
                int v = l.tiles[(size_t)(r * w.cols + col)];
                if (v >= 0) drawTile(c, l, tex, col, r, v, ex, ey, alpha);
            }
        return;
    }
    // Isométrico: de trás para a frente (diagonais crescentes), para blocos altos se sobreporem certo.
    for (int d = c0 + r0; d <= c1 + r1; ++d) {
        for (int col = std::max(c0, d - r1); col <= std::min(c1, d - r0); ++col) {
            int r = d - col;
            int v = l.tiles[(size_t)(r * w.cols + col)];
            if (v >= 0) drawTile(c, l, tex, col, r, v, ex, ey, alpha);
        }
    }
}

void drawImage(Ctx& c, const LayerRT& l, float ex, float ey, float alpha) {
    if (l.sheet < 0) return;
    int tex = sheetTex(c, l.sheet);
    if (tex < 0) return;
    const SheetRT& sh = c.w.sheets[(size_t)l.sheet];
    float s = c.cam.scale;
    float iw = sh.imgW * l.imageScale, ih = sh.imgH * l.imageScale;
    float baseX = (l.offsetX - ex) * s, baseY = (l.offsetY - ey) * s;
    float pw = iw * s, ph = ih * s;
    if (pw < 1 || ph < 1) return;
    int nx0 = 0, nx1 = 0, ny0 = 0, ny1 = 0;
    if (l.repeatX) { nx0 = (int)std::floor(-baseX / pw); nx1 = (int)std::floor((c.vw - baseX) / pw); }
    if (l.repeatY) { ny0 = (int)std::floor(-baseY / ph); ny1 = (int)std::floor((c.vh - baseY) / ph); }
    for (int iy = ny0; iy <= ny1; ++iy) {
        for (int ix = nx0; ix <= nx1; ++ix) {
            float x0 = std::round(baseX + ix * pw), y0 = std::round(baseY + iy * ph);
            float x1 = std::round(baseX + (ix + 1) * pw), y1 = std::round(baseY + (iy + 1) * ph);
            if (offscreen(c, x0, y0, x1, y1)) continue;
            c.out.quads.push_back(Quad{tex, x0, y0, x1, y1, 0, 0, 1, 1, Color(1, 1, 1, alpha)});
        }
    }
}

void drawObjects(Ctx& c, int layerIdx, const LayerRT& l, float ex, float ey, float alpha, const RenderOptions& opt) {
    const World& w = c.w;
    float s = c.cam.scale;
    std::vector<const Instance*> list;
    for (auto& in : w.instances) if (in.layer == layerIdx && !in.dead) list.push_back(&in);
    if (w.iso) {
        // Profundidade isométrica: quem está mais "perto" (x + y maior) fica na frente.
        std::stable_sort(list.begin(), list.end(), [](const Instance* a, const Instance* b) { return a->x + a->y < b->x + b->y; });
    } else if (l.ySort) {
        std::stable_sort(list.begin(), list.end(), [](const Instance* a, const Instance* b) { return a->y < b->y; });
    }
    int shadowTex = -1;
    for (const Instance* in : list) {
        const TypeRT& t = w.types[(size_t)in->type];
        float a = alpha * clampf(in->alpha, 0.f, 1.f);
        const float rad = in->rot * 3.14159265f / 180.f, ls = std::max(0.f, in->look);
        if (t.invisible) {
            if (!opt.editor) continue;
            a *= 0.35f;
        }
        if (a <= 0.001f && !opt.editor) continue;
        if (!opt.editor && in->invuln > 0 && ((int)(w.time * 16) & 1)) a *= 0.35f;
        Vec2 feet = w.project(in->x, in->y);
        // Sombra no chão: não sobe com a altura z, só diminui.
        if (t.shadow) {
            if (shadowTex < 0) shadowTex = c.out.texture(kBuiltinShadow);
            float sw = std::max(8.f, t.w * 1.4f) * t.shadowScale / (1.f + std::max(0.f, in->z) / 48.f);
            float sh = sw * (w.iso ? 0.5f : 0.4f);
            float x0 = (feet.x - sw * 0.5f - ex) * s, y0 = (feet.y - sh * 0.5f - ey) * s;
            if (!offscreen(c, x0, y0, x0 + sw * s, y0 + sh * s))
                c.out.quads.push_back(Quad{shadowTex, x0, y0, x0 + sw * s, y0 + sh * s, 0, 0, 1, 1, Color(0, 0, 0, 0.4f * a)});
        }
        // Animação por ossos: cada peça vira um quadro girado em volta do próprio pino.
        if (t.skeleton >= 0 && w.skeletons[(size_t)t.skeleton].sheet >= 0 &&
            sheetTex(c, w.skeletons[(size_t)t.skeleton].sheet) >= 0) {
            const SkeletonRT& sk = w.skeletons[(size_t)t.skeleton];
            const SheetRT& sh = w.sheets[(size_t)sk.sheet];
            int tex = sheetTex(c, sk.sheet);
            static thread_local std::vector<BonePose> pose;
            w.skeletonPose(*in, pose);
            std::vector<size_t> order(sk.bones.size());
            for (size_t k = 0; k < order.size(); ++k) order[k] = k;
            std::stable_sort(order.begin(), order.end(), [&](size_t x, size_t y) { return sk.bones[x].z < sk.bones[y].z; });
            const float sc = t.skelScale * ls, dir = in->facingLeft ? -1.f : 1.f;
            const float bx = (feet.x - ex) * s, by = (feet.y - in->z - ey) * s;
            for (size_t k : order) {
                const BoneRT& b = sk.bones[k];
                const BonePose& p = pose[k];
                float fw = (float)sh.frameW, fh = (float)sh.frameH;
                // Do pino até o centro da peça (no espaço da peça), girado pelo osso.
                float ox = (fw * 0.5f - b.px) * sc * dir, oy = (fh * 0.5f - b.py) * sc;
                float cr = std::cos(p.rot), sr = std::sin(p.rot);
                float cx = bx + (p.x * ls + cr * ox - sr * oy) * s, cy = by + (p.y * ls + sr * ox + cr * oy) * s;
                float hw = fw * sc * s * 0.5f, hh = fh * sc * s * 0.5f;
                if (offscreen(c, cx - hw - hh, cy - hw - hh, cx + hw + hh, cy + hw + hh)) continue;
                addSprite(c, tex, sh, b.frame, cx - hw, cy - hh, cx + hw, cy + hh, in->facingLeft, Color(1, 1, 1, a));
                c.out.quads.back().rot = p.rot + rad;
                applyFx(c.out.quads.back(), *in, t);
            }
            if (opt.editor && (opt.showHitboxes || prefabParent(in->uid) == opt.selectedUid)) {
                Rect hb = in->box(t);
                Vec2 tl = w.project(hb.x, hb.y);
                bool sel = prefabParent(in->uid) == opt.selectedUid;
                c.out.outline((tl.x - ex) * s, (tl.y - in->z - ey) * s, hb.w * s, hb.h * s, std::max(1.f, opt.pixel),
                              sel ? Color(1, 0.85f, 0.1f, 1) : Color(0.2f, 1, 0.4f, 0.8f));
            }
            continue;
        }
        int sheet = -1;
        int frame = w.currentFrame(*in, &sheet);
        int tex = sheetTex(c, sheet);
        if (tex >= 0) {
            const SheetRT& sh = w.sheets[(size_t)sheet];
            // Tamanho animado cresce a partir dos pés; o giro é em volta do centro do desenho.
            float sw = sh.frameW * w.lookOf(*in).scale * ls, shh = sh.frameH * w.lookOf(*in).scale * ls;
            float x0 = (feet.x - sw * 0.5f - ex) * s, y0 = (feet.y - in->z - shh - ey) * s;
            if (!offscreen(c, x0 - shh * s, y0 - shh * s, x0 + (sw + shh) * s, y0 + shh * 2 * s)) {
                addSprite(c, tex, sh, frame, x0, y0, x0 + sw * s, y0 + shh * s, in->facingLeft, Color(1, 1, 1, a));
                c.out.quads.back().rot = rad;
                applyFx(c.out.quads.back(), *in, t);
            }
        } else {
            Color col = typeColor(in->type);
            col.a = a;
            float bw = t.w * ls, bh = t.h * ls;
            float x0 = (feet.x - bw * 0.5f - ex) * s, y0 = (feet.y - in->z - bh - ey) * s;
            if (!offscreen(c, x0, y0, x0 + bw * s, y0 + bh * s)) {
                c.out.rect(x0, y0, bw * s, bh * s, col);
                c.out.quads.back().rot = rad;
            }
        }
        if (opt.debugBoxes && !opt.editor) {   // depurador: caixa de colisão (verde = parado, amarelo = se move)
            Rect b = in->box(t);
            Vec2 tl = w.project(b.x, b.y);
            c.out.outline((tl.x - ex) * s, (tl.y - in->z - ey) * s, b.w * s, b.h * s, std::max(1.f, opt.pixel),
                          t.moves() || t.physics ? Color(1, 0.85f, 0.1f, 0.9f) : Color(0.2f, 1, 0.4f, 0.9f));
        }
        if (opt.editor && (opt.showHitboxes || prefabParent(in->uid) == opt.selectedUid)) {
            bool sel = prefabParent(in->uid) == opt.selectedUid;   // composto: todas as peças destacadas
            Color col = sel ? Color(1, 0.85f, 0.1f, 1) : Color(0.2f, 1, 0.4f, 0.7f);
            if (!w.iso) {
                Rect b = in->box(t);
                float th = opt.pixel * (sel ? 2.5f : 1.f);
                c.out.outline((b.x - ex) * s, (b.y - ey) * s, b.w * s, b.h * s, th, col);
            } else {
                // Pegada no chão: a caixa de colisão projetada vira um losango.
                Vec2 a0 = w.project(in->x - t.w * 0.5f, in->y - t.h), a1 = w.project(in->x + t.w * 0.5f, in->y);
                Vec2 b0 = w.project(in->x + t.w * 0.5f, in->y - t.h), b1 = w.project(in->x - t.w * 0.5f, in->y);
                float x0 = std::min(b1.x, a0.x), x1 = std::max(b0.x, a1.x), y0 = a0.y, y1 = a1.y;
                int d = c.out.texture(kBuiltinDiamond);
                c.out.quads.push_back(Quad{d, (x0 - ex) * s, (y0 - ey) * s, (x1 - ex) * s, (y1 - ey) * s, 0, 0, 1, 1, col});
            }
        }
    }
}

// Partículas de uma camada (weather = chuva/neve, desenhadas por cima de tudo).
void drawParticles(Ctx& c, int layerIdx, bool weather, float ex, float ey) {
    const World& w = c.w;
    if (w.particles.empty()) return;
    float s = c.cam.scale;
    int tex = c.out.texture(kBuiltinParticle);
    for (const Particle& p : w.particles) {
        if (p.weather != weather || (!weather && p.layer != layerIdx)) continue;
        float k = p.life > 0 ? std::min(1.f, p.age / p.life) : 1.f;
        float size = p.size0 + (p.size1 - p.size0) * k;
        Color col(p.c0.r + (p.c1.r - p.c0.r) * k, p.c0.g + (p.c1.g - p.c0.g) * k, p.c0.b + (p.c1.b - p.c0.b) * k,
                  p.c0.a + (p.c1.a - p.c0.a) * k);
        Vec2 at = w.project(p.x, p.y);
        float hw = size * 0.5f, hh = p.streak ? size * 3.f : size * 0.5f;
        float x0 = (at.x - hw - ex) * s, y0 = (at.y - p.z - hh - ey) * s, x1 = (at.x + hw - ex) * s, y1 = (at.y - p.z + hh - ey) * s;
        if (offscreen(c, x0, y0, x1, y1)) continue;
        Quad q{tex, x0, y0, x1, y1, 0, 0, 1, 1, col};
        q.additive = p.additive;
        c.out.quads.push_back(q);
    }
}

} // namespace

// Marcas no chão (decalques): por baixo dos objetos da camada do jogador.
void drawDecals(Ctx& c, float ex, float ey) {
    const World& w = c.w;
    float s = c.cam.scale;
    for (const World::Decal& d : w.decals) {
        Vec2 pp = w.project(d.x, d.y);
        float r = d.size * 0.5f, ry = w.iso ? r * 0.5f : r;
        float fade = d.maxLife > 0 ? clampf(d.life / std::min(1.f, d.maxLife), 0.f, 1.f) : 1.f;
        Color col(d.color.r, d.color.g, d.color.b, d.color.a * fade);
        float x0 = (pp.x - r - ex) * s, y0 = (pp.y - ry - ey) * s, x1 = (pp.x + r - ex) * s, y1 = (pp.y + ry - ey) * s;
        if (offscreen(c, x0, y0, x1, y1)) continue;
        int tex = sheetTex(c, d.sheet);
        if (tex >= 0) {
            const SheetRT& sh = w.sheets[(size_t)d.sheet];
            if (d.color.r > 0.99f && d.color.g > 0.99f && d.color.b > 0.99f) col = Color(1, 1, 1, col.a);
            addSprite(c, tex, sh, d.frame, x0, y0, x1, y1, false, col);
        } else {
            c.out.quads.push_back(Quad{c.out.texture(kBuiltinShadow), x0, y0, x1, y1, 0, 0, 1, 1, col});
        }
    }
}

// Efeitos dos poderes (animação centrada no ponto do efeito; os que acabaram somem).
void drawSkillFx(Ctx& c, float ex, float ey) {
    const World& w = c.w;
    float s = c.cam.scale;
    for (const SkillFx& f : w.skillFx) {
        if (f.delay > 0) continue;
        Vec2 pp = w.project(f.x, f.y);
        if (f.warn) {   // aviso do golpe de um chefe: círculo vermelho pulsando no chão
            int tex = c.out.texture(kBuiltinShadow);
            float k = f.maxLife > 0 ? 1.f - f.life / f.maxLife : 1.f;
            float r = f.radius * (0.6f + 0.4f * k), a = 0.35f + 0.25f * std::sin(w.time * 18.f);
            c.out.quads.push_back(Quad{tex, (pp.x - r - ex) * s, (pp.y - r * 0.35f - ey) * s, (pp.x + r - ex) * s,
                                       (pp.y + r * 0.35f - ey) * s, 0, 0, 1, 1, Color(1, 0.15f, 0.1f, a), true});
            continue;
        }
        if (f.anim >= 0 && f.anim < (int)w.anims.size()) {
            const AnimRT& an = w.anims[(size_t)f.anim];
            if (an.frames.empty() || an.sheet < 0) continue;
            float t = f.maxLife - f.life;
            int k = std::min((int)an.frames.size() - 1, (int)(t * an.fps));
            if (an.loop) k = (int)(t * an.fps) % (int)an.frames.size();
            const SheetRT& sh = w.sheets[(size_t)an.sheet];
            int tex = sheetTex(c, an.sheet);
            if (tex < 0) continue;
            float fw = sh.frameW * f.scale, fh = sh.frameH * f.scale;
            float x0 = (pp.x - fw * 0.5f - ex) * s, y0 = (pp.y - fh * 0.5f - ey) * s;
            if (offscreen(c, x0, y0, x0 + fw * s, y0 + fh * s)) continue;
            addSprite(c, tex, sh, an.frames[(size_t)k], x0, y0, x0 + fw * s, y0 + fh * s, f.flip, Color(1, 1, 1, 1));
        } else {
            // Sem animação: um brilho redondo do tamanho da área.
            int tex = c.out.texture(kBuiltinShadow);
            float r = (f.w > 0 ? f.w * 0.5f : f.radius);
            float k = f.maxLife > 0 ? f.life / f.maxLife : 0;
            c.out.quads.push_back(Quad{tex, (pp.x - r - ex) * s, (pp.y - r - ey) * s, (pp.x + r - ex) * s, (pp.y + r - ey) * s,
                                       0, 0, 1, 1, Color(1, 0.85f, 0.4f, 0.6f * k), true});
        }
    }
}

void buildSceneDrawList(const World& w, const Camera2D& cam, int vw, int vh, const RenderOptions& opt, DrawList& out) {
    out.clearAll();
    out.clear = w.bgColor;
    // Efeitos de tela e luzes 2D: só no jogo (no editor, a fase aparece clara para editar).
    out.post = opt.editor ? PostFx() : w.post;
    out.lighting = Lighting2D();
    if (!opt.editor && w.lighting2d.enabled) {
        out.lighting.enabled = true;
        out.lighting.ambient = w.lighting2d.ambient;
        for (const Instance& in : w.instances) {
            const TypeRT& t = w.types[(size_t)in.type];
            if (in.dead || !t.light) continue;
            float k = t.lightIntensity;
            if (t.lightFlicker) k *= 0.85f + 0.15f * std::sin(w.time * 13.f + in.uid * 1.7f) * std::sin(w.time * 7.3f + in.uid);
            Vec2 q = w.project(in.x, in.y - t.h * 0.5f);
            Light2D L;
            L.x = (q.x - cam.x) * cam.scale;
            L.y = (q.y - in.z - cam.y) * cam.scale;
            L.radius = t.lightRadius * cam.scale;
            if (L.x + L.radius < 0 || L.y + L.radius < 0 || L.x - L.radius > vw || L.y - L.radius > vh) continue;
            L.color = Color(t.lightColor.r * k, t.lightColor.g * k, t.lightColor.b * k, 1);
            out.lighting.lights.push_back(L);
        }
        // Sombras: tiles sólidos perto das luzes, em faixas horizontais (menos retângulos), em pixels da tela.
        if (w.lighting2d.shadows && !w.iso && !out.lighting.lights.empty()) {
            out.lighting.shadows = true;
            std::set<long long> seen;
            const float ts = (float)w.tileSize;
            for (const Instance& in : w.instances) {
                const TypeRT& t = w.types[(size_t)in.type];
                if (in.dead || !t.light) continue;
                float cx = in.x, cy = in.y - t.h * 0.5f, R = t.lightRadius;
                int c0 = std::max(0, (int)std::floor((cx - R) / ts)), c1 = std::min(w.cols - 1, (int)std::floor((cx + R) / ts));
                int r0 = std::max(0, (int)std::floor((cy - R) / ts)), r1 = std::min(w.rows - 1, (int)std::floor((cy + R) / ts));
                for (int r = r0; r <= r1; ++r)
                    for (int col = c0; col <= c1; ++col) {
                        bool ow = false;
                        if (!w.tileSolidAt(col, r, &ow) || ow) continue;
                        int e = col;
                        while (e + 1 <= c1 && w.tileSolidAt(e + 1, r, &ow) && !ow) ++e;
                        long long key = (long long)r * 100000 + col;
                        if (seen.insert(key).second && out.lighting.occluders.size() < 600)
                            out.lighting.occluders.push_back(Rect((col * ts - cam.x) * cam.scale, (r * ts - cam.y) * cam.scale,
                                                                  (e - col + 1) * ts * cam.scale, ts * cam.scale));
                        col = e;
                    }
            }
        }
    }
    Ctx c{w, cam, vw, vh, out};
    for (size_t i = 0; i < w.layers.size(); ++i) {
        const LayerRT& l = w.layers[i];
        if (!l.visible) continue;
        float alpha = l.opacity;
        if (opt.editor && opt.dimOtherLayers && opt.activeLayer >= 0 && (int)i != opt.activeLayer) alpha *= 0.4f;
        float ex = cam.x * l.parallaxX, ey = cam.y * l.parallaxY;
        switch (l.kind) {
            case LayerKind::Tiles: drawTiles(c, l, ex, ey, alpha); break;
            case LayerKind::Image: drawImage(c, l, ex, ey, alpha); break;
            case LayerKind::Objects:
                if (!w.decals.empty()) {
                    int pi = w.playerIndex();
                    if ((pi >= 0 && w.instances[(size_t)pi].layer == (int)i) || (pi < 0 && (int)i == 0)) drawDecals(c, ex, ey);
                }
                drawObjects(c, (int)i, l, ex, ey, alpha, opt);
                drawParticles(c, (int)i, false, ex, ey);
                {   // poderes: por cima da camada do jogador
                    int pi = w.playerIndex();
                    if (pi >= 0 && w.instances[(size_t)pi].layer == (int)i) drawSkillFx(c, ex, ey);
                }
                break;
        }
    }
    drawParticles(c, -1, true, cam.x, cam.y);   // chuva e neve por cima de todas as camadas
    if (opt.editor && opt.showPaths) {
        // Caminhos de patrulha: quadrado em cada ponto (o primeiro maior) e trilha pontilhada; o ativo em amarelo.
        float s2 = cam.scale, px = opt.pixel;
        for (const PathRT& pa : w.paths) {
            Color pc = pa.id == opt.activePath ? Color(1, 0.85f, 0.1f, 1) : Color(0.3f, 0.85f, 1, 0.8f);
            auto at = [&](Vec2 m) { Vec2 q = w.project(m.x, m.y); return Vec2{(q.x - cam.x) * s2, (q.y - cam.y) * s2}; };
            for (size_t i = 0; i < pa.ctrl.size(); ++i) {   // pontos que a pessoa colocou
                Vec2 a = at(pa.ctrl[i]);
                float r = (i == 0 ? 6.f : 4.f) * px;
                out.rect(a.x - r, a.y - r, 2 * r, 2 * r, pc);
            }
            size_t n = pa.points.size();
            for (size_t i = 0; i < n; ++i) {   // trilha (curva, se for curvo)
                Vec2 a = at(pa.points[i]);
                if (i + 1 < n || (pa.loop && n > 2 && !pa.curve)) {
                    Vec2 b = at(pa.points[(i + 1) % n]);
                    float len = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
                    for (float t = 7 * px; t < len - 4 * px; t += 7 * px)
                        out.rect(a.x + (b.x - a.x) * t / len - px, a.y + (b.y - a.y) * t / len - px, 2 * px, 2 * px, pc);
                }
            }
        }
    }
    if (opt.editor) {
        float s = cam.scale;
        if (w.iso) {
            // Grade isométrica: um losango por célula visível.
            if (opt.showGrid && w.tileSize * s >= 6) {
                int c0, c1, r0, r1;
                visibleCells(c, cam.x, cam.y, c0, c1, r0, r1);
                int d = out.texture(kBuiltinDiamond);
                int ts = w.tileSize;
                for (int r = r0; r <= r1; ++r)
                    for (int col = c0; col <= c1; ++col) {
                        Vec2 top = w.project((float)(col * ts), (float)(r * ts));
                        float x0 = (top.x - ts - cam.x) * s, y0 = (top.y - cam.y) * s;
                        float x1 = x0 + 2 * ts * s, y1 = y0 + ts * s;
                        if (!offscreen(c, x0, y0, x1, y1))
                            out.quads.push_back(Quad{d, x0, y0, x1, y1, 0, 0, 1, 1, Color(1, 1, 1, 0.25f)});
                    }
            }
            return;
        }
        float mw = w.cols * w.tileSize * s, mh = w.rows * w.tileSize * s;
        float ox = -cam.x * s, oy = -cam.y * s;
        if (opt.showGrid && w.tileSize * s >= 8) {
            Color g(1, 1, 1, 0.18f);
            float px = opt.pixel;
            for (int col = 1; col < w.cols; ++col) {
                float x = ox + col * w.tileSize * s;
                if (x < -1 || x > vw + 1) continue;
                out.rect(x, std::max(0.f, oy), px, std::min((float)vh, oy + mh) - std::max(0.f, oy), g);
            }
            for (int r = 1; r < w.rows; ++r) {
                float y = oy + r * w.tileSize * s;
                if (y < -1 || y > vh + 1) continue;
                out.rect(std::max(0.f, ox), y, std::min((float)vw, ox + mw) - std::max(0.f, ox), px, g);
            }
        }
        out.outline(ox, oy, mw, mh, opt.pixel * 2, Color(1, 1, 1, 0.8f));
    }
}

} // namespace mg
