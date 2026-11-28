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
// Caminhos "builtin:..." são imagens geradas pela engine (ver makeBuiltin).
bool loadImage(const std::string& path, Image& out);

// Texturas embutidas usadas pelo renderizador:
//   builtin:shadow   - elipse suave (sombra projetada)
//   builtin:diamond  - contorno de losango (grade isométrica do editor)
//   builtin:diamondfill - losango preenchido (seleção de área isométrica)
bool makeBuiltin(const std::string& name, Image& out);
constexpr const char* kBuiltinShadow = "builtin:shadow";
constexpr const char* kBuiltinParticle = "builtin:particle";   // ponto branco com borda suave (partículas)
constexpr const char* kBuiltinDiamond = "builtin:diamond";
constexpr const char* kBuiltinDiamondFill = "builtin:diamondfill";
bool writePng(const std::string& path, int w, int h, const uint8_t* rgba);

} // namespace mg
