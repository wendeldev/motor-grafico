// Scene3D.h - monta a cena 3D (fases com projeção "3d") como triângulos.
//   - camadas de tiles: altura 0 = chão plano; altura > 0 = blocos (faces entre blocos vizinhos
//     da mesma camada são omitidas); sombreamento simples por face (luz fixa);
//   - objetos: "sprites em pé" (billboards) virados para a câmera, com sombra no chão;
//   - camadas de imagem não são desenhadas em 3D (o fundo é a cor da fase).
#pragma once
#include "../game/World.h"
#include "DrawList3D.h"

namespace mg {

struct View3D {
    Vec3 eye, target, right, up;
    Mat4 viewProj;
};

// Câmera em órbita: yaw/pitch em graus, distância em px do mundo.
View3D makeView3D(Vec3 target, float yawDeg, float pitchDeg, float distance, float fovDeg, int vw, int vh);

void buildScene3D(const World& w, const View3D& view, DrawList3D& out);

} // namespace mg
