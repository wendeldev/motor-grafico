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

// Corte automático de spritesheet: tamanho do quadro e quais células têm desenho.
struct SheetGuess {
    bool ok = false;
    int frameW = 0, frameH = 0, cols = 0, rows = 0;
    bool fromGaps = false;            // achou pelos espaços vazios entre os desenhos (senão: regra da tira)
    std::vector<std::vector<int>> rowFrames;   // por linha, os índices (na grade) das células com desenho
};
// Fundo = transparente (se a imagem tiver alfa) ou a cor do canto superior esquerdo.
SheetGuess guessSheetGrid(const Image& img);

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
constexpr const char* kBuiltinRing = "builtin:ring";           // anel suave (efeitos de poder no chão, 3D)
constexpr const char* kBuiltinDiamondFill = "builtin:diamondfill";
// Efeitos de poder em 3D (geradas pela engine): círculo mágico, onda de choque, estrela, fumaça de energia,
// corte em meia-lua, raio e faísca.
constexpr const char* kFxCircle = "builtin:fx_circle";
constexpr const char* kFxShock = "builtin:fx_shock";
constexpr const char* kFxFlare = "builtin:fx_flare";
constexpr const char* kFxWisp = "builtin:fx_wisp";
constexpr const char* kFxSlash = "builtin:fx_slash";
constexpr const char* kFxBolt = "builtin:fx_bolt";
constexpr const char* kFxSpark = "builtin:fx_spark";
bool writePng(const std::string& path, int w, int h, const uint8_t* rgba);

} // namespace mg
