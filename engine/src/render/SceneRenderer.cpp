#include "SceneRenderer.h"

#include <algorithm>
#include <cmath>

#include "../game/Project.h"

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

Color typeColor(int type) {
    static const Color pal[] = {{0.95f, 0.45f, 0.3f}, {0.3f, 0.7f, 0.95f}, {0.95f, 0.85f, 0.3f},
                                {0.55f, 0.85f, 0.4f}, {0.8f, 0.5f, 0.9f}, {0.4f, 0.9f, 0.8f}};
    return pal[(size_t)std::abs(type) % 6];
}

void drawTiles(Ctx& c, const LayerRT& l, float ex, float ey, float alpha) {
    const World& w = c.w;
    float s = c.cam.scale;
    int ts = w.tileSize;
    int c0 = std::max(0, (int)std::floor(ex / ts)), c1 = std::min(w.cols - 1, (int)std::floor((ex + c.vw / s) / ts));
    int r0 = std::max(0, (int)std::floor(ey / ts)), r1 = std::min(w.rows - 1, (int)std::floor((ey + c.vh / s) / ts));
    int tex = sheetTex(c, l.sheet);
    for (int r = r0; r <= r1; ++r) {
        for (int col = c0; col <= c1; ++col) {
            int v = l.tiles[(size_t)(r * w.cols + col)];
            if (v < 0) continue;
            // Arredonda as bordas para pixels inteiros: tiles vizinhos não deixam frestas.
            float x0 = std::round((col * ts - ex) * s), x1 = std::round(((col + 1) * ts - ex) * s);
            float y0 = std::round((r * ts - ey) * s), y1 = std::round(((r + 1) * ts - ey) * s);
            if (tex >= 0) {
                const SheetRT& sh = w.sheets[(size_t)l.sheet];
                addSprite(c, tex, sh, sh.animatedTile(v, w.time), x0, y0, x1, y1, false, Color(1, 1, 1, alpha));
            } else {
                c.out.quads.push_back(Quad{-1, x0, y0, x1, y1, 0, 0, 1, 1, Color(0.8f, 0.2f, 0.8f, alpha)});
            }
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
            c.out.quads.push_back(Quad{tex, x0, y0, x1, y1, 0, 0, 1, 1, Color(1, 1, 1, alpha)});
        }
    }
}

void drawObjects(Ctx& c, int layerIdx, const LayerRT& l, float ex, float ey, float alpha, const RenderOptions& opt) {
    const World& w = c.w;
    float s = c.cam.scale;
    std::vector<const Instance*> list;
    for (auto& in : w.instances) if (in.layer == layerIdx && !in.dead) list.push_back(&in);
    if (l.ySort) {
        std::stable_sort(list.begin(), list.end(), [](const Instance* a, const Instance* b) { return a->y < b->y; });
    }
    for (const Instance* in : list) {
        const TypeRT& t = w.types[(size_t)in->type];
        float a = alpha;
        if (!opt.editor && in->invuln > 0 && ((int)(w.time * 16) & 1)) a *= 0.35f;
        int sheet = -1;
        int frame = w.currentFrame(*in, &sheet);
        int tex = sheetTex(c, sheet);
        if (tex >= 0) {
            const SheetRT& sh = w.sheets[(size_t)sheet];
            float sw = sh.frameW * t.scale, shh = sh.frameH * t.scale;
            float x0 = (in->x - sw * 0.5f - ex) * s, y0 = (in->y - in->z - shh - ey) * s;
            addSprite(c, tex, sh, frame, x0, y0, x0 + sw * s, y0 + shh * s, in->facingLeft, Color(1, 1, 1, a));
        } else {
            Rect b = in->box(t);
            Color col = typeColor(in->type);
            col.a = a;
            c.out.rect((b.x - ex) * s, (b.y - in->z - ey) * s, b.w * s, b.h * s, col);
        }
        if (opt.editor && (opt.showHitboxes || in->uid == opt.selectedUid)) {
            Rect b = in->box(t);
            bool sel = in->uid == opt.selectedUid;
            float th = opt.pixel * (sel ? 2.5f : 1.f);
            c.out.outline((b.x - ex) * s, (b.y - ey) * s, b.w * s, b.h * s, th,
                          sel ? Color(1, 0.85f, 0.1f, 1) : Color(0.2f, 1, 0.4f, 0.7f));
        }
    }
}

} // namespace

void buildSceneDrawList(const World& w, const Camera2D& cam, int vw, int vh, const RenderOptions& opt, DrawList& out) {
    out.clearAll();
    out.clear = w.bgColor;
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
            case LayerKind::Objects: drawObjects(c, (int)i, l, ex, ey, alpha, opt); break;
        }
    }
    if (opt.editor) {
        float s = cam.scale;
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
