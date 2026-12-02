#include "Image.h"
#include "Model3D.h"

#include <algorithm>
#include <cmath>

#include "../../third_party/stb_image.h"
#include "../../third_party/stb_image_write.h"

namespace mg {

namespace {
float smooth01(float e0, float e1, float x) {
    float t = std::min(1.f, std::max(0.f, (x - e0) / (e1 - e0)));
    return t * t * (3 - 2 * t);
}
// Ruído de valor (determinístico) para fumaça e faíscas.
float hash2(int x, int y, int seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.f;
}
float vnoise(float x, float y, int seed) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    float a = hash2(xi, yi, seed), b = hash2(xi + 1, yi, seed), c = hash2(xi, yi + 1, seed), d = hash2(xi + 1, yi + 1, seed);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
float fbm(float x, float y, int seed) {
    float s = 0, amp = 0.5f;
    for (int o = 0; o < 4; ++o) { s += vnoise(x, y, seed + o * 17) * amp; x *= 2.03f; y *= 2.03f; amp *= 0.5f; }
    return s;
}
// Distância de um ponto a um segmento.
float segDist(float px, float py, float ax, float ay, float bx, float by) {
    float vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
    float t = std::min(1.f, std::max(0.f, (wx * vx + wy * vy) / (vx * vx + vy * vy + 1e-9f)));
    float dx = wx - vx * t, dy = wy - vy * t;
    return std::sqrt(dx * dx + dy * dy);
}
// Efeitos de poder (128x128, branco com alfa; a cor vem do poder). f(u, v) recebe coordenadas de -1 a 1.
template <class F> void fxImage(Image& out, int w, int h, F f) {
    out.w = w;
    out.h = h;
    out.rgba.assign((size_t)w * h * 4, 255);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float u = (x + 0.5f) / w * 2 - 1, v = (y + 0.5f) / h * 2 - 1;
            float a = std::min(1.f, std::max(0.f, f(u, v)));
            out.rgba[((size_t)y * w + x) * 4 + 3] = (uint8_t)(a * 255);
        }
}
}  // namespace

bool makeBuiltin(const std::string& name, Image& out) {
    if (name == "fx_circle") {   // círculo mágico: anéis, faixa de runas, hexagrama e brilho
        const float pi = 3.14159265f;
        fxImage(out, 128, 128, [&](float u, float v) {
            float d = std::sqrt(u * u + v * v), ang = std::atan2(v, u);
            if (d > 1) return 0.f;
            auto line = [](float dist, float wdt) { return std::exp(-dist * dist / (wdt * wdt)); };
            float a = line(d - 0.94f, 0.018f) + line(d - 0.80f, 0.014f) * 0.9f + line(d - 0.56f, 0.012f) * 0.8f;
            // runas: tracinhos e pontos na faixa entre os dois anéis de fora
            float seg = ang / (2 * pi) * 24 + 12;
            int idx = (int)std::floor(seg);
            float fr = seg - idx;
            float band = smooth01(0.81f, 0.83f, d) * (1 - smooth01(0.91f, 0.93f, d));
            float glyph = 0;
            int kind = (int)(hash2(idx, 7, 3) * 3);
            if (kind == 0) glyph = line(fr - 0.5f, 0.06f);                                     // traço
            else if (kind == 1) glyph = line(fr - 0.3f, 0.05f) + line(fr - 0.7f, 0.05f);        // dois traços
            else glyph = line(fr - 0.5f, 0.12f) * line(d - 0.87f, 0.02f);                       // ponto
            a += band * glyph * 0.9f;
            // hexagrama (dois triângulos) dentro do anel do meio
            float hx = 0;
            for (int t = 0; t < 2; ++t)
                for (int k = 0; k < 3; ++k) {
                    float a0 = pi / 2 + t * pi + k * 2 * pi / 3, a1 = a0 + 2 * pi / 3;
                    hx = std::max(hx, line(segDist(u, v, std::cos(a0) * 0.56f, std::sin(a0) * 0.56f, std::cos(a1) * 0.56f,
                                                   std::sin(a1) * 0.56f), 0.012f));
                }
            a += hx * 0.85f;
            a += line(d - 0.16f, 0.012f) * 0.7f + std::exp(-d * d * 18) * 0.35f;   // miolo
            a += (1 - smooth01(0.0f, 0.98f, d)) * 0.10f;                           // véu de luz
            return a * (1 - smooth01(0.96f, 1.0f, d));
        });
        return true;
    }
    if (name == "fx_shock") {   // onda de choque: borda brilhante e rastro para dentro, com estrias
        fxImage(out, 128, 128, [&](float u, float v) {
            float d = std::sqrt(u * u + v * v), ang = std::atan2(v, u);
            if (d > 1) return 0.f;
            float edge = std::exp(-(d - 0.86f) * (d - 0.86f) / (0.035f * 0.035f));
            float trail = smooth01(0.35f, 0.86f, d) * (1 - smooth01(0.86f, 0.92f, d));
            float streak = 0.55f + 0.45f * fbm(ang * 6 + 10, d * 3, 5);
            return (edge + trail * 0.45f * streak) * (1 - smooth01(0.95f, 1.f, d));
        });
        return true;
    }
    if (name == "fx_flare") {   // estrela: miolo quente, halo e quatro raios longos (mais quatro fracos)
        fxImage(out, 128, 128, [&](float u, float v) {
            float d2 = u * u + v * v;
            float a = std::exp(-d2 * 60) + std::exp(-d2 * 7) * 0.35f;
            auto ray = [](float along, float across, float len) {
                float t = std::max(0.f, 1 - std::fabs(along) / len);
                return std::exp(-across * across * 900) * t * t;
            };
            a += ray(u, v, 1.f) + ray(v, u, 1.f);
            float r1 = (u + v) * 0.7071f, r2 = (u - v) * 0.7071f;
            a += (ray(r1, r2, 0.6f) + ray(r2, r1, 0.6f)) * 0.45f;
            return a;
        });
        return true;
    }
    if (name == "fx_wisp") {   // fumaça de energia: nuvem macia com ruído (rastros e auras)
        fxImage(out, 64, 64, [&](float u, float v) {
            float d = std::sqrt(u * u + v * v);
            float n = fbm(u * 2.2f + 5, v * 2.2f + 9, 11);
            float a = (1 - smooth01(0.15f, 1.f, d)) * (0.45f + 0.9f * n);
            return a * (1 - smooth01(0.85f, 1.f, d));
        });
        return true;
    }
    if (name == "fx_slash") {   // corte em meia-lua: borda afiada clara, some na ponta de trás
        const float pi = 3.14159265f;
        fxImage(out, 128, 128, [&](float u, float v) {
            float d = std::sqrt(u * u + v * v);
            float ang = std::atan2(v, u);                       // a meia-lua abre para baixo (v < 0)
            float dv = std::sqrt(u * u + (v + 0.28f) * (v + 0.28f));
            float inside = (1 - smooth01(0.9f, 0.96f, d)) * smooth01(0.88f, 0.95f, dv);
            float along = (ang + pi) / (2 * pi);                 // 0..1 ao longo do arco
            float tail = smooth01(0.05f, 0.75f, along) * (1 - smooth01(0.92f, 1.0f, along));
            float edge = std::exp(-(d - 0.93f) * (d - 0.93f) / (0.02f * 0.02f));
            float streak = 0.7f + 0.3f * fbm(ang * 9, d * 4, 21);
            return (inside * 0.75f * streak + edge * 0.9f) * tail * (v > -0.2f ? 1.f : 0.f);
        });
        return true;
    }
    if (name == "fx_bolt") {   // raio: linha quebrada com brilho (horizontal, 256x32; repete em u)
        fxImage(out, 256, 32, [&](float u, float v) {
            float y = 0;
            for (int o = 0; o < 3; ++o) y += (vnoise((u + 1) * (6 << o), 0.5f, 31 + o) - 0.5f) * (0.55f / (1 << o));
            float dy = v - y;
            return std::exp(-dy * dy / (0.06f * 0.06f)) + std::exp(-dy * dy / (0.3f * 0.3f)) * 0.35f;
        });
        return true;
    }
    if (name == "fx_spark") {   // faísca: estrelinha de quatro pontas
        fxImage(out, 32, 32, [&](float u, float v) {
            float d2 = u * u + v * v;
            float a = std::exp(-d2 * 30) + std::exp(-u * u * 200) * std::max(0.f, 1 - std::fabs(v)) +
                      std::exp(-v * v * 200) * std::max(0.f, 1 - std::fabs(u));
            return a;
        });
        return true;
    }
    if (name == "shadow") {
        out.w = out.h = 64;
        out.rgba.assign(64 * 64 * 4, 255);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                float dx = (x + 0.5f) / 32.f - 1.f, dy = (y + 0.5f) / 32.f - 1.f;
                float d = std::sqrt(dx * dx + dy * dy);
                float a = d >= 1 ? 0.f : (d < 0.6f ? 1.f : (1.f - d) / 0.4f);
                out.rgba[(size_t)(y * 64 + x) * 4 + 3] = (uint8_t)(a * 255);
            }
        return true;
    }
    if (name == "particle") {
        out.w = out.h = 32;
        out.rgba.assign(32 * 32 * 4, 255);
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x) {
                float dx = (x + 0.5f) / 16.f - 1.f, dy = (y + 0.5f) / 16.f - 1.f;
                float d2 = dx * dx + dy * dy;
                float a = d2 >= 1 ? 0.f : std::exp(-d2 * 3.5f) * (1.f - d2);
                out.rgba[(size_t)(y * 32 + x) * 4 + 3] = (uint8_t)(std::min(1.f, a * 1.25f) * 255);
            }
        return true;
    }
    if (name == "ring") {   // anel de borda suave (efeitos de poder no chão)
        out.w = out.h = 64;
        out.rgba.assign(64 * 64 * 4, 255);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                float dx = (x + 0.5f) / 32.f - 1.f, dy = (y + 0.5f) / 32.f - 1.f;
                float d = std::sqrt(dx * dx + dy * dy);
                float ring = std::exp(-(d - 0.82f) * (d - 0.82f) * 90.f);
                float fill = d < 0.82f ? 0.22f * d : 0.f;
                float a = d >= 1 ? 0.f : std::min(1.f, ring + fill);
                out.rgba[(size_t)(y * 64 + x) * 4 + 3] = (uint8_t)(a * 255);
            }
        return true;
    }
    if (name == "diamond" || name == "diamondfill") {
        bool fill = name == "diamondfill";
        out.w = 64;
        out.h = 32;
        out.rgba.assign(64 * 32 * 4, 255);
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 64; ++x) {
                // distância "losango": |dx|/32 + |dy|/16 = 1 na borda
                float v = std::fabs(x + 0.5f - 32.f) / 32.f + std::fabs(y + 0.5f - 16.f) / 16.f;
                bool inside = v <= 1.f;
                bool edge = inside && v >= 1.f - 0.09f;
                out.rgba[(size_t)(y * 64 + x) * 4 + 3] = (uint8_t)(fill ? (inside ? 255 : 0) : (edge ? 255 : 0));
            }
        return true;
    }
    return false;
}

bool loadImage(const std::string& path, Image& out) {
    if (path.compare(0, 8, "builtin:") == 0) {
        if (makeBuiltin(path.substr(8), out)) return true;
    }
    int w = 0, h = 0, n = 0;
    unsigned char* data = nullptr;
    if (path.compare(0, 6, "model:") == 0) {
        // Textura embutida num modelo 3D (.glb ou data: URI).
        std::vector<unsigned char> bytes;
        if (modelEmbeddedImage(path, bytes))
            data = stbi_load_from_memory(bytes.data(), (int)bytes.size(), &w, &h, &n, 4);
    } else {
        data = stbi_load(path.c_str(), &w, &h, &n, 4);
    }
    if (!data) {
        out.w = out.h = 2;
        out.rgba = {255, 0, 255, 255, 40, 0, 40, 255, 40, 0, 40, 255, 255, 0, 255, 255};
        return false;
    }
    out.w = w;
    out.h = h;
    out.rgba.assign(data, data + (size_t)w * h * 4);
    stbi_image_free(data);
    return true;
}

// ---------------------------------------------------------------------------- corte de spritesheet

namespace {
// Melhor tamanho de célula num eixo: entre os divisores do tamanho total em que nenhum desenho atravessa a
// borda entre células e cada célula tem no máximo um trecho de desenho. 0 = não achou.
int bestPitch(const std::vector<char>& used, int total) {
    std::vector<std::pair<int, int>> segs;
    for (int i = 0; i < total;) {
        if (!used[(size_t)i]) { ++i; continue; }
        int j = i;
        while (j < total && used[(size_t)j]) ++j;
        segs.push_back({i, j - 1});
        i = j;
    }
    if (segs.size() < 2) return 0;
    // Entre os tamanhos válidos, o que deixa menos células vazias (empate: o maior).
    int best = 0;
    float bestFill = -1;
    for (int p = 4; p <= total / 2; ++p) {
        if (total % p) continue;
        bool okp = true;
        std::vector<int> perCell((size_t)(total / p), 0);
        for (auto& s : segs) {
            if (s.first / p != s.second / p) { okp = false; break; }   // atravessa a borda
            if (++perCell[(size_t)(s.first / p)] > 1) { okp = false; break; }
        }
        if (!okp) continue;
        float fill = (float)segs.size() / (float)(total / p);
        if (fill >= bestFill - 1e-6f) { bestFill = fill; best = p; }
    }
    return best;
}
} // namespace

SheetGuess guessSheetGrid(const Image& img) {
    SheetGuess g;
    if (!img.ok()) return g;
    const int W = img.w, H = img.h;
    bool hasAlpha = false;
    for (size_t i = 3; i < img.rgba.size(); i += 4) if (img.rgba[i] < 250) { hasAlpha = true; break; }
    const uint8_t* bg = img.rgba.data();
    auto isBg = [&](int x, int y) {
        const uint8_t* p = &img.rgba[((size_t)y * W + x) * 4];
        if (hasAlpha) return p[3] < 16;
        return std::abs(p[0] - bg[0]) + std::abs(p[1] - bg[1]) + std::abs(p[2] - bg[2]) < 24;
    };
    std::vector<char> colUsed((size_t)W, 0), rowUsed((size_t)H, 0);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            if (!isBg(x, y)) { colUsed[(size_t)x] = 1; rowUsed[(size_t)y] = 1; }
    // Nada diferente do "fundo" (imagem toda preenchida, sem transparência): tudo é desenho.
    bool any = false;
    for (char u : colUsed) any = any || u;
    bool allContent = !any;
    if (allContent) { std::fill(colUsed.begin(), colUsed.end(), 1); std::fill(rowUsed.begin(), rowUsed.end(), 1); }
    int fw = bestPitch(colUsed, W), fh = bestPitch(rowUsed, H);
    g.fromGaps = fw > 0 || fh > 0;
    // Sem espaço entre os desenhos: tira de quadros quadrados (o lado menor da imagem).
    if (fw == 0) fw = (fh == 0 && H < W && W % H == 0) ? H : (fh > 0 && W % fh == 0 && fh < W ? fh : W);
    if (fh == 0) fh = (W < H && H % fw == 0 && fw < H) ? fw : H;
    g.frameW = fw;
    g.frameH = fh;
    g.cols = W / fw;
    g.rows = H / fh;
    for (int r = 0; r < g.rows; ++r) {
        std::vector<int> frames;
        for (int col = 0; col < g.cols; ++col) {
            bool any = false;   // célula com desenho
            for (int y = r * fh; y < (r + 1) * fh && !any; ++y)
                for (int x = col * fw; x < (col + 1) * fw && !any; ++x) any = allContent || !isBg(x, y);
            if (any) frames.push_back(r * g.cols + col);
        }
        if (!frames.empty()) g.rowFrames.push_back(frames);
    }
    g.ok = g.cols * g.rows > 1 || !g.rowFrames.empty();
    return g;
}

bool writePng(const std::string& path, int w, int h, const uint8_t* rgba) {
    return stbi_write_png(path.c_str(), w, h, 4, rgba, w * 4) != 0;
}

} // namespace mg
