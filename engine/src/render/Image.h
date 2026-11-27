// Image.h - carregamento de imagens (PNG/JPG/BMP) via stb_image.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace mg {

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    bool ok() const { return w > 0 && h > 0; }
};

// Retorna false e uma imagem xadrez magenta se o arquivo não puder ser lido.
bool loadImage(const std::string& path, Image& out);
bool writePng(const std::string& path, int w, int h, const uint8_t* rgba);

} // namespace mg
