// DrawList3D.h - lista de triângulos 3D (modo 3D), independente da API gráfica.
// Opacos (blocos, chão) e recortados (sprites em pé, com alpha "tudo ou nada") usam teste e escrita
// de profundidade; os translúcidos (sombras) usam teste mas não escrevem profundidade.
#pragma once
#include <string>
#include <vector>

#include "../core/Math.h"
#include "../core/Math3D.h"

namespace mg {

struct Vertex3D {
    float x, y, z;   // mundo (px; z para cima)
    float u, v;      // textura normalizada
    float r, g, b, a;
};

struct Batch3D {
    int tex = -1;            // índice em DrawList3D::textures; -1 = branco
    bool translucent = false;
    std::vector<Vertex3D> verts;  // triângulos (3 vértices cada)
};

struct DrawList3D {
    Color clear{0, 0, 0, 1};
    Mat4 viewProj = Mat4::identity();
    std::vector<std::string> textures;
    std::vector<Batch3D> batches;

    int texture(const std::string& path) {
        for (size_t i = 0; i < textures.size(); ++i) if (textures[i] == path) return (int)i;
        textures.push_back(path);
        return (int)textures.size() - 1;
    }
    Batch3D& batch(int tex, bool translucent) {
        for (auto& b : batches) if (b.tex == tex && b.translucent == translucent) return b;
        batches.push_back(Batch3D{tex, translucent, {}});
        return batches.back();
    }
    // Quadrilátero a-b-c-d (sentido anti-horário visto de frente).
    void quad(int tex, bool translucent, Vec3 a, Vec3 b, Vec3 c, Vec3 d, float u0, float v0, float u1, float v1, Color col) {
        Batch3D& bt = batch(tex, translucent);
        const Vertex3D va{a.x, a.y, a.z, u0, v1, col.r, col.g, col.b, col.a};
        const Vertex3D vb{b.x, b.y, b.z, u1, v1, col.r, col.g, col.b, col.a};
        const Vertex3D vc{c.x, c.y, c.z, u1, v0, col.r, col.g, col.b, col.a};
        const Vertex3D vd{d.x, d.y, d.z, u0, v0, col.r, col.g, col.b, col.a};
        bt.verts.insert(bt.verts.end(), {va, vb, vc, va, vc, vd});
    }
    size_t triangles() const {
        size_t n = 0;
        for (auto& b : batches) n += b.verts.size() / 3;
        return n;
    }
    void clearAll() { textures.clear(); batches.clear(); }
};

} // namespace mg
