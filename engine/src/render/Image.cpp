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

bool writePng(const std::string& path, int w, int h, const uint8_t* rgba) {
    return stbi_write_png(path.c_str(), w, h, 4, rgba, w * 4) != 0;
}

} // namespace mg
