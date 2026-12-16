// PostFx.h - efeitos de tela (pós-processamento) e luzes 2D, independentes da API gráfica.
// A cena é desenhada numa textura fora da tela e depois passa por um shader de tela inteira (GLPost.cpp):
// brilho (bloom), cor, vinheta, pixelado, TV antiga, aberração cromática, preto e branco, sépia, ondulação e um
// shader escrito pelo usuário. Nas fases 2D/isométricas, as luzes viram um "mapa de luz" multiplicado sobre a cena.
#pragma once
#include <cmath>
#include <string>
#include <vector>

#include "../core/Math.h"

namespace mg {

struct PostFx {
    float bloom = 0;            // 0..2: brilho em volta do que é claro (fogo, magias, lâmpadas)
    float bloomThreshold = 0.7f;
    float vignette = 0;         // 0..1: bordas escuras
    float brightness = 0;       // -0,5..0,5
    float contrast = 1;         // 0..2
    float saturation = 1;       // 0 (cinza) .. 2 (cores fortes)
    Color tint{1, 1, 1, 1};     // multiplica a cor (ex.: azulado à noite)
    float pixelate = 0;         // tamanho do "pixel" em pixels da tela (0 ou 1 = desligado)
    float crt = 0;              // 0..1: TV antiga (curvatura e linhas)
    float aberration = 0;       // 0..1: cores separadas nas bordas
    float grayscale = 0;        // 0..1
    float sepia = 0;            // 0..1
    float wave = 0;             // 0..1: ondulação (debaixo d'água, sonho)
    float godRays = 0;          // 0..1: raios de sol (3D): o claro perto do sol "escorre" pela tela
    float sunX = 0.5f, sunY = 0.8f;   // posição do sol na tela (0..1, y para cima)
    Color sunColor{1, 0.95f, 0.8f, 1};
    std::string shaderCode;     // shader do usuário (função efeito(uv)); vazio = nenhum
    std::string shaderId;       // de onde veio (para mensagens de erro)
    float time = 0;             // segundos (animação de ondas, TV, shaders)

    bool colorActive() const {
        return bloom > 0.001f || vignette > 0.001f || std::fabs(brightness) > 0.001f || std::fabs(contrast - 1) > 0.001f ||
               std::fabs(saturation - 1) > 0.001f || tint.r < 0.999f || tint.g < 0.999f || tint.b < 0.999f ||
               tint.r > 1.001f || tint.g > 1.001f || tint.b > 1.001f || pixelate > 1.001f || crt > 0.001f ||
               aberration > 0.001f || grayscale > 0.001f || sepia > 0.001f || wave > 0.001f || godRays > 0.001f;
    }
    bool active() const { return colorActive() || !shaderCode.empty(); }
};

// Luz 2D: círculo de luz em pixels da tela (já com a câmera aplicada).
struct Light2D {
    float x = 0, y = 0, radius = 100;
    Color color{1, 0.85f, 0.6f, 1};   // rgb já multiplicado pela intensidade
};

// Iluminação 2D da fase: sem ela (enabled = false), a cena aparece como sempre.
struct Lighting2D {
    bool enabled = false;
    Color ambient{0.25f, 0.25f, 0.35f, 1};   // luz do "escuro" (0 = preto total)
    std::vector<Light2D> lights;
    // Sombras: paredes (retângulos em pixels da tela) bloqueiam a luz.
    bool shadows = false;
    std::vector<Rect> occluders;
};

} // namespace mg
