#include "SoftRenderer.h"

#include <algorithm>
#include <cmath>

namespace mg {

void SoftRenderer::render(const DrawList& list, int w, int h, std::vector<uint8_t>& px) {
    px.assign((size_t)w * h * 4, 0);
    uint8_t cr = (uint8_t)(list.clear.r * 255), cg = (uint8_t)(list.clear.g * 255), cb = (uint8_t)(list.clear.b * 255);
    for (size_t i = 0; i < (size_t)w * h; ++i) { px[i * 4] = cr; px[i * 4 + 1] = cg; px[i * 4 + 2] = cb; px[i * 4 + 3] = 255; }
    for (const Quad& q : list.quads) {
        const Image* img = nullptr;
        if (q.tex >= 0) {
            const std::string& path = list.textures[(size_t)q.tex];
            auto it = cache_.find(path);
            if (it == cache_.end()) { Image im; loadImage(path, im); it = cache_.emplace(path, std::move(im)).first; }
            img = &it->second;
        }
        float qx0 = std::min(q.x0, q.x1), qx1 = std::max(q.x0, q.x1);
        float qy0 = std::min(q.y0, q.y1), qy1 = std::max(q.y0, q.y1);
        // Girado: percorre a caixa que contém o retângulo girado e desfaz o giro para achar o ponto original.
        float qcx = (q.x0 + q.x1) * 0.5f, qcy = (q.y0 + q.y1) * 0.5f, rc = std::cos(q.rot), rs = std::sin(q.rot);
        if (q.rot != 0) {
            float hw = (qx1 - qx0) * 0.5f, hh = (qy1 - qy0) * 0.5f;
            float ex = std::fabs(hw * rc) + std::fabs(hh * rs), ey = std::fabs(hw * rs) + std::fabs(hh * rc);
            qx0 = qcx - ex; qx1 = qcx + ex; qy0 = qcy - ey; qy1 = qcy + ey;
        }
        int x0 = std::max(0, (int)std::ceil(qx0 - 0.5f)), x1 = std::min(w, (int)std::ceil(qx1 - 0.5f));
        int y0 = std::max(0, (int)std::ceil(qy0 - 0.5f)), y1 = std::min(h, (int)std::ceil(qy1 - 0.5f));
        float dw = q.x1 - q.x0, dh = q.y1 - q.y0;
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                float px0 = x + 0.5f, py0 = y + 0.5f;
                if (q.rot != 0) {
                    float dx = px0 - qcx, dy = py0 - qcy;
                    px0 = qcx + dx * rc + dy * rs;
                    py0 = qcy - dx * rs + dy * rc;
                }
                float tx = (px0 - q.x0) / dw, ty = (py0 - q.y0) / dh;
                if (q.rot != 0 && (tx < 0 || tx > 1 || ty < 0 || ty > 1)) continue;
                float r = q.color.r, g = q.color.g, b = q.color.b, a = q.color.a;
                if (img) {
                    float u = q.u0 + (q.u1 - q.u0) * tx, v = q.v0 + (q.v1 - q.v0) * ty;
                    int sx = std::min(img->w - 1, std::max(0, (int)std::floor(u * img->w)));
                    int sy = std::min(img->h - 1, std::max(0, (int)std::floor(v * img->h)));
                    const uint8_t* s = &img->rgba[((size_t)sy * img->w + sx) * 4];
                    r *= s[0] / 255.f; g *= s[1] / 255.f; b *= s[2] / 255.f; a *= s[3] / 255.f;
                }
                if (a <= 0) continue;
                uint8_t* d = &px[((size_t)y * w + x) * 4];
                if (q.additive) {   // brilho: soma
                    d[0] = (uint8_t)std::min(255L, std::lround(r * 255 * a + d[0]));
                    d[1] = (uint8_t)std::min(255L, std::lround(g * 255 * a + d[1]));
                    d[2] = (uint8_t)std::min(255L, std::lround(b * 255 * a + d[2]));
                    continue;
                }
                d[0] = (uint8_t)std::lround(r * 255 * a + d[0] * (1 - a));
                d[1] = (uint8_t)std::lround(g * 255 * a + d[1] * (1 - a));
                d[2] = (uint8_t)std::lround(b * 255 * a + d[2] * (1 - a));
            }
        }
    }
}

} // namespace mg
