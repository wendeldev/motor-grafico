// DrawList.h - lista de quads em coordenadas de tela, independente da API gráfica.
// A cena é convertida em DrawList (testável sem GPU) e depois enviada ao backend
// (GLRenderer no Android, SoftRenderer nos testes).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "../core/Math.h"
#include "PostFx.h"

namespace mg {

struct Quad {
    int tex = -1;                 // índice em DrawList::textures; -1 = cor sólida
    float x0, y0, x1, y1;         // pixels de tela
    float u0, v0, u1, v1;         // coordenadas normalizadas da textura
    Color color;
    bool additive = false;        // soma luz (fogo, faíscas) em vez de cobrir
    float rot = 0;                // giro em radianos em volta do centro (horário na tela)
    // Efeito por objeto (shader do sprite): 0 nenhum, 1 piscar branco, 2 tom de cor (cor = color.rgb),
    // 3 preto e branco, 4 dissolver, 5 holograma, 6 negativo. fxAmount 0..1.
    uint8_t fx = 0;
    float fxAmount = 0;
};

struct DrawList {
    Color clear{0, 0, 0, 1};
    std::vector<std::string> textures;  // caminhos absolutos de imagens
    std::vector<Quad> quads;
    PostFx post;                         // efeitos de tela (só no jogo)
    Lighting2D lighting;                 // luzes 2D (só no jogo)

    int texture(const std::string& path) {
        for (size_t i = 0; i < textures.size(); ++i) if (textures[i] == path) return (int)i;
        textures.push_back(path);
        return (int)textures.size() - 1;
    }
    void rect(float x, float y, float w, float h, Color c) {
        quads.push_back(Quad{-1, x, y, x + w, y + h, 0, 0, 1, 1, c});
    }
    void outline(float x, float y, float w, float h, float t, Color c) {
        rect(x, y, w, t, c);
        rect(x, y + h - t, w, t, c);
        rect(x, y + t, t, h - 2 * t, c);
        rect(x + w - t, y + t, t, h - 2 * t, c);
    }
    void clearAll() { textures.clear(); quads.clear(); }
};

} // namespace mg
