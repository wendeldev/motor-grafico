// Model3D.h - modelos 3D estáticos importados: glTF 2.0 (.glb / .gltf) e Wavefront OBJ (+ .mtl).
//
// Suporte: malhas de triângulos, hierarquia de nós (matriz ou posição/rotação/escala), material com
// cor base e textura base (embutida no .glb, em data: URI ou arquivo ao lado), animações do glTF
// (nós e esqueleto/skin; interpolação linear, degrau e cúbica aproximada).
// Morph targets (deformações, ex.: expressões faciais): deslocamentos por alvo, pesos padrão da malha,
// nomes (extras.targetNames) e animação de pesos ("weights"); aplicados antes do esqueleto.
// Materiais PBR: metal/rugosidade (fatores e textura), mapa de normais (tangentes do arquivo ou calculadas),
// emissivo (fator e textura).
//
// Os vértices são guardados no sistema do arquivo (Y para cima, frente em +Z, padrão do glTF);
// quem desenha converte para o mundo do jogo (Z para cima).
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../core/Math.h"
#include "../core/Math3D.h"

namespace mg {

struct ModelVertex {
    Vec3 pos, normal;
    float u = 0, v = 0;
    Vec3 tangent{1, 0, 0};            // tangente (mapa de normais); w = sinal da bitangente
    float tw = 1;
};

// Material PBR (metal/rugosidade do glTF). Texturas: caminhos como em ModelPart::texture.
struct ModelMaterial {
    bool pbr = false;                 // veio de um glTF (OBJ = material simples, sem brilho)
    float metallic = 1, roughness = 1, normalScale = 1;
    Color emissive{0, 0, 0, 1};
    std::string normalTexture, mrTexture, emissiveTexture;   // mrTexture: G = rugosidade, B = metal
    std::string occlusionTexture;     // oclusão de ambiente (canal R)
    float occlusionStrength = 1;
    float transmission = 0;           // KHR_materials_transmission (vidro físico): refrata
    int alphaMode = 0;                // 0 OPAQUE (alfa ignorado), 1 MASK (recorte), 2 BLEND (vidro, água)
    float alphaCutoff = 0.5f;
};

struct ModelPart {
    std::vector<ModelVertex> verts;   // triângulos (3 vértices cada), já com a transformação do nó
    Color color{1, 1, 1, 1};          // cor base do material
    std::string texture;              // caminho da textura ("" = sem textura). Pode ser "model:<arquivo>#<n>"
    ModelMaterial mat;
};

struct ModelNode {
    int parent = -1;
    bool useMatrix = false;           // nó com "matrix" fixa (não animável)
    Mat4 matrix = Mat4::identity();
    Vec3 t{0, 0, 0}, s{1, 1, 1};
    float r[4] = {0, 0, 0, 1};        // quaternion x, y, z, w
    std::vector<float> weights;       // pesos de morph do nó (vazio = os da malha)
};

struct ModelSkin {
    std::vector<int> joints;          // índices de nós
    std::vector<Mat4> inverseBind;
};

struct ModelAnimChannel {
    int node = -1;
    int path = 0;                     // 0 translação, 1 rotação, 2 escala, 3 pesos de morph
    int comps = 3;                    // valores por chave (3, 4 na rotação, nº de alvos nos pesos)
    int interp = 0;                   // 0 linear, 1 degrau, 2 cúbica (aproximada pelos valores)
    std::vector<float> times, values;
};

struct ModelAnimation {
    std::string name;
    float duration = 0;
    std::vector<ModelAnimChannel> channels;
};

// Malha como está no arquivo (espaço do nó), para posar a cada quadro.
struct ModelRawPart {
    ModelPart part;
    int node = -1;                    // nó da malha (-1 = identidade, ex.: .obj)
    int skin = -1;
    std::vector<int> joints;          // 4 por vértice (índices em ModelSkin::joints)
    std::vector<float> weights;       // 4 por vértice
    bool hasTangents = false;         // tangentes vieram do arquivo
    // Morph targets: deslocamento de posição/normal por alvo e por vértice; pesos padrão; nomes.
    std::vector<std::vector<Vec3>> morphPos, morphNrm;
    std::vector<float> morphDefault;
    std::vector<std::string> morphNames;
};

struct Model3D {
    std::vector<ModelPart> parts;     // pose de repouso (sem animação)
    Vec3 min, max;                    // caixa que envolve o modelo em repouso
    std::string error;                // vazio = carregou
    uint64_t serial = 0;              // único por carregamento (cache de poses)
    std::vector<ModelNode> nodes;
    std::vector<ModelRawPart> raw;
    std::vector<ModelSkin> skins;
    std::vector<ModelAnimation> animations;
    bool ok() const { return error.empty() && !parts.empty(); }
    size_t triangles() const;
    int findAnimation(const std::string& name) const;
    // Animação para um estado do jogo ("idle", "walk", ...): nome escolhido pelo usuário ou, se vazio,
    // reconhecimento automático por nomes comuns (Idle, Walk/Run, Jump, Attack/Punch, Hit, Climb).
    int animationForState(const std::string& state, const std::string& chosen) const;
    // Posa o modelo: anim = -1 para repouso; time em segundos; loop repete a animação.
    // morphs: pesos por nome de alvo que substituem os da animação/malha (ex.: {"Sorriso", 1}).
    void pose(int anim, float time, bool loop, std::vector<ModelPart>& out,
              const std::map<std::string, float>* morphs = nullptr) const;
    bool hasMorphs() const;
    std::vector<std::string> morphTargetNames() const;   // nomes (ou "alvo N"), sem repetir
};

// Mistura duas poses do mesmo modelo: k = 0 -> a, k = 1 -> b (posições e normais interpoladas).
void blendPoses(const std::vector<ModelPart>& a, const std::vector<ModelPart>& b, float k, std::vector<ModelPart>& out);

// Carrega (com cache por caminho). Nunca retorna nulo: em erro, Model3D::error explica o motivo.
std::shared_ptr<const Model3D> loadModel(const std::string& path);
void clearModelCache();

// Imagem embutida num modelo (caminho "model:<arquivo>#<índice>"): bytes do PNG/JPG.
bool modelEmbeddedImage(const std::string& syntheticPath, std::vector<unsigned char>& bytes);

} // namespace mg
