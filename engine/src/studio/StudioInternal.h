// StudioInternal.h - estruturas internas do Estúdio (malha com esqueleto, animações e escrita de .glb),
// compartilhadas entre o gerador (AssetStudio.cpp) e o auto-rig/sprites/importação (StudioBake.cpp).
#pragma once
#include <string>
#include <vector>

#include "../core/Json.h"
#include "../core/Math.h"
#include "../core/Math3D.h"

namespace mg {
namespace studio {

struct SMat {
    std::string name;
    Color color{1, 1, 1, 1};
    float metallic = 0, roughness = 0.8f;
    Color emissive{0, 0, 0, 1};
    std::vector<uint8_t> image;       // PNG/JPG da textura base (vazio = sem textura)
    std::string mime = "image/png";
};

// Triângulos soltos (3 vértices cada), com até 4 ossos por vértice.
struct SPrim {
    int mat = 0;
    std::vector<Vec3> p, n;
    std::vector<float> uv;            // 2 por vértice (vazio = sem UV)
    std::vector<uint8_t> j;           // 4 por vértice
    std::vector<float> w;             // 4 por vértice
};

struct SBone {
    std::string name;
    int parent = -1;
    Vec3 world;                       // posição de repouso no espaço do modelo
    float rest[4] = {0, 0, 0, 1};     // rotação de repouso (quaternion)
};

struct SChan {
    int bone = -1;                    // -1 = nó da malha (objetos sem esqueleto: girar, flutuar)
    int path = 1;                     // 0 translação, 1 rotação, 2 escala
    std::vector<float> times, values;
};

struct SAnim {
    std::string name;
    std::vector<SChan> ch;
};

struct SModel {
    std::string name;
    std::vector<SMat> mats;
    std::vector<SPrim> prims;
    std::vector<SBone> bones;
    std::vector<SAnim> anims;
    int findBone(const std::string& n) const {
        for (size_t i = 0; i < bones.size(); ++i) if (bones[i].name == n) return (int)i;
        return -1;
    }
    size_t triangles() const {
        size_t t = 0;
        for (auto& p : prims) t += p.p.size() / 3;
        return t;
    }
};

// Família do esqueleto: "humanoide", "quadrupede", "aranha", "gosma", "voador", "arvore", "item", "estatico".
// flags: "zumbi" (braços para frente), "asas" (bate as asas), "giro" (item girando).
void addLibraryAnims(SModel& m, const std::string& family, const std::vector<std::string>& flags);

std::vector<uint8_t> writeGlb(const SModel& m);

// PNG em memória.
std::vector<uint8_t> encodePng(int w, int h, const uint8_t* rgba);

void quatFromEuler(float xDeg, float yDeg, float zDeg, float q[4]);

} // namespace studio
} // namespace mg
