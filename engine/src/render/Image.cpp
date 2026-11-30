#include "Image.h"
#include "Model3D.h"

#include <cmath>

#include "../../third_party/stb_image.h"
#include "../../third_party/stb_image_write.h"

namespace mg {

bool makeBuiltin(const std::string& name, Image& out) {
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
