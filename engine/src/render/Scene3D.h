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
    float tanHalfFov = 0.577f, aspect = 1;
    int vw = 1, vh = 1;
    // Raio que sai da câmera passando pelo pixel (sx, sy) da tela (direção normalizada).
    Vec3 rayDir(float sx, float sy) const;
    // Ponto 3D -> pixel da tela; retorna false se estiver atrás da câmera. depth = distância na visão.
    bool toScreen(Vec3 p, float& sx, float& sy, float& depth) const;
};

// Câmera em órbita: yaw/pitch em graus, distância em px do mundo.
View3D makeView3D(Vec3 target, float yawDeg, float pitchDeg, float distance, float fovDeg, int vw, int vh);
// Câmera em primeira pessoa: nos olhos (eye), olhando para yaw (graus, como a órbita) e look (graus, + = cima).
View3D makeViewFirstPerson(Vec3 eye, float yawDeg, float lookDeg, float fovDeg, int vw, int vh);
// A câmera do jogo (órbita ou primeira pessoa, com o tremor).
View3D gameView3D(const World& w, int vw, int vh);

void buildScene3D(const World& w, const View3D& view, DrawList3D& out);

// Luzes pontuais: a cena guarda até kMaxSceneLights (as mais próximas da câmera); cada lote recebe as até
// kMaxBatchLights que o alcançam. Lotes alcançados por mais luzes são divididos em pedaços do mapa.
constexpr size_t kMaxSceneLights = 64, kMaxBatchLights = 8, kMaxShadowLights = 4;
// Pedaços do mapa (em tiles) quando mais de 8 luzes alcançam um lote. Pedaços grandes = menos chamadas de desenho
// (cada pedaço é desenhado de novo em cada passada de sombra); as luzes alcançam ~5 tiles, então 10 cobre bem.
constexpr float kLightChunkTiles = 10.f;
void assignLights(DrawList3D& out, float chunk);
// Qualidade gráfica (0 baixa, 1 média, 2 alta): a montagem da cena desliga os efeitos caros.
//   baixa: sem sombras reais (volta a sombra redonda), sem reflexos, refração, oclusão nem sombra de contato;
//   média: sombra do sol, sombra de 1 luz, refração e oclusão; reflexos só do céu;  alta: tudo.
void setGraphicsQuality(int q);
int graphicsQuality();
// Ordena os transparentes iluminados de trás para a frente (vista de eye).
void sortTranslucent(DrawList3D& out, Vec3 eye);

} // namespace mg
