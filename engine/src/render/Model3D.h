// Model3D.h - modelos 3D estáticos importados: glTF 2.0 (.glb / .gltf) e Wavefront OBJ (+ .mtl).
//
// Suporte nesta etapa: malhas de triângulos, hierarquia de nós (matriz ou posição/rotação/escala),
// material com cor base e textura base (embutida no .glb, em data: URI ou arquivo ao lado).
// Ainda não: animações, esqueleto (skin), morph targets, materiais PBR completos.
//
// Os vértices são guardados no sistema do arquivo (Y para cima, frente em +Z, padrão do glTF);
// quem desenha converte para o mundo do jogo (Z para cima).
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "../core/Math.h"
#include "../core/Math3D.h"

namespace mg {

struct ModelVertex {
    Vec3 pos, normal;
    float u = 0, v = 0;
};

struct ModelPart {
    std::vector<ModelVertex> verts;   // triângulos (3 vértices cada), já com a transformação do nó
    Color color{1, 1, 1, 1};          // cor base do material
    std::string texture;              // caminho da textura ("" = sem textura). Pode ser "model:<arquivo>#<n>"
};

struct Model3D {
    std::vector<ModelPart> parts;
    Vec3 min, max;                    // caixa que envolve o modelo
    std::string error;                // vazio = carregou
    bool ok() const { return error.empty() && !parts.empty(); }
    size_t triangles() const;
};

// Carrega (com cache por caminho). Nunca retorna nulo: em erro, Model3D::error explica o motivo.
std::shared_ptr<const Model3D> loadModel(const std::string& path);
void clearModelCache();

// Imagem embutida num modelo (caminho "model:<arquivo>#<índice>"): bytes do PNG/JPG.
bool modelEmbeddedImage(const std::string& syntheticPath, std::vector<unsigned char>& bytes);

} // namespace mg
