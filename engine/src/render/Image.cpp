#include "Image.h"

#include "../../third_party/stb_image.h"
#include "../../third_party/stb_image_write.h"

namespace mg {

bool loadImage(const std::string& path, Image& out) {
    int w = 0, h = 0, n = 0;
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &n, 4);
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
