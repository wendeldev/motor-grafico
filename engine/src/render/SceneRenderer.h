// SceneRenderer.h - converte um World (fase) em DrawList.
//
// 2.5D nesta etapa = sprites com profundidade:
//   - camadas com fator de paralaxe próprio (fundo se move mais devagar);
//   - camadas de objetos com ordenação por Y (quem está mais "abaixo" fica na frente);
//   - elevação z da instância (desenhada acima do chão, ordenada pela base).
#pragma once
#include "../game/World.h"
#include "DrawList.h"

namespace mg {

struct RenderOptions {
    bool editor = false;          // desenha grade, limites e caixas
    bool showGrid = true;
    bool showHitboxes = true;
    int selectedUid = -1;
    int activeLayer = -1;         // camada destacada no editor
    bool dimOtherLayers = false;
    float pixel = 1;              // espessura de linha (densidade da tela)
    bool showPaths = false;       // caminhos de patrulha (editor)
    std::string activePath;       // caminho em edição (destacado)
    bool debugBoxes = false;      // jogo com o depurador: caixas de colisão por cima
};

void buildSceneDrawList(const World& w, const Camera2D& cam, int viewW, int viewH, const RenderOptions& opt,
                        DrawList& out);

} // namespace mg
