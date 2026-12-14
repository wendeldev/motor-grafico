// DrawList3D.h - lista de triângulos 3D (modo 3D), independente da API gráfica.
// Opacos (blocos, chão) e recortados (sprites em pé, com alpha "tudo ou nada") usam teste e escrita
// de profundidade; os translúcidos (sombras) usam teste mas não escrevem profundidade.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "../core/Math.h"
#include "../core/Math3D.h"
#include "PostFx.h"

namespace mg {

struct Vertex3D {
    float x, y, z;   // mundo (px; z para cima)
    float u, v;      // textura normalizada
    float r, g, b, a;
    float nx = 0, ny = 0, nz = 1;   // normal (iluminação)
    float tx = 1, ty = 0, tz = 0, tw = 1;   // tangente (mapa de normais)
    float ao = 1;                           // oclusão de ambiente (1 = livre; menor = canto escuro)
};

// Material PBR (metal/rugosidade). Texturas: índices em DrawList3D::textures (-1 = nenhuma).
struct Material3D {
    bool pbr = false;        // false = luz simples (blocos, sprites, .obj)
    float metallic = 0, roughness = 1, normalScale = 1;
    Color emissive{0, 0, 0, 1};
    int normalTex = -1, mrTex = -1, emissiveTex = -1;
    int aoTex = -1;                          // oclusão do glTF (canal R)
    float aoStrength = 1;
    // Transparência: blend = mistura (vidro, água; lote translúcido iluminado); cutoff = recorte do alfa nos
    // opacos (-1 = padrão 0,5 dos sprites; 0 = alfa ignorado, glTF "OPAQUE"). waves = ondulação de água.
    bool blend = false;
    float cutoff = -1, waves = 0;
    float refract = 0;                       // refração: distorce o que está atrás (água, vidro com transmissão)
    float caustics = 0;                      // fundo de água: luz do sol dançando (0 = não)
    bool additive = false;                   // partículas de brilho (fogo, faíscas): somam luz
    bool operator==(const Material3D& o) const {
        return pbr == o.pbr && metallic == o.metallic && roughness == o.roughness && normalScale == o.normalScale &&
               aoTex == o.aoTex && aoStrength == o.aoStrength && blend == o.blend && cutoff == o.cutoff && waves == o.waves && refract == o.refract && caustics == o.caustics && additive == o.additive &&
               emissive.r == o.emissive.r && emissive.g == o.emissive.g && emissive.b == o.emissive.b &&
               normalTex == o.normalTex && mrTex == o.mrTex && emissiveTex == o.emissiveTex;
    }
};

struct Batch3D {
    int tex = -1;            // índice em DrawList3D::textures; -1 = branco
    bool translucent = false;
    bool caster = true;      // projeta sombra real
    bool shadowOnly = false; // só existe no mapa de sombras (silhueta de sprite virada para o sol)
    float shadowPush = 0;    // sprites em pé: desloca a consulta de sombra para o sol (não se sombreiam)
    Material3D mat;
    std::vector<int> lights; // luzes pontuais deste lote (índices em Lighting3D::lights, até 8)
    bool lightsAssigned = false;
    int region = -1;         // pedaço do mapa (cenas com muitas luzes): já nasce separado, sem dividir depois
    std::vector<Vertex3D> verts;  // triângulos (3 vértices cada)
};

struct PointLight3D {
    Vec3 pos;
    Color color;             // rgb já multiplicado pela intensidade
    float radius = 128;      // px
    bool shadow = false;     // projeta sombra (mapa de sombras em cubo)
};

// Iluminação da cena 3D (sol direcional + ambiente + luzes pontuais) e sombras do sol.
struct Lighting3D {
    Vec3 sunDir{0.4f, -0.5f, 0.75f};   // direção PARA o sol (normalizada)
    Color sun{0.65f, 0.62f, 0.58f, 1};
    Color ambient{0.5f, 0.52f, 0.58f, 1};
    Color ambientGround{-1, -1, -1, 1};   // luz que vem de baixo (luz do céu/chão); r < 0 = igual à ambiente
    bool shadows = true;
    Mat4 lightViewProj = Mat4::identity();   // câmera do sol (mapa de sombras)
    Vec3 eye;                                // posição da câmera (luz dos dois lados)
    std::vector<PointLight3D> lights;        // todas as luzes da cena (cada lote usa até 8: Batch3D::lights)
    std::vector<int> shadowLights;           // luzes com sombra, mais perto da câmera primeiro (o renderer usa até 4)
    // Neblina (item "céu e neblina"): linear entre start e end (px da câmera); end <= start = sem neblina.
    Color fog{0.7f, 0.8f, 0.9f, 1};
    float fogStart = 0, fogEnd = 0;
    // Céu: degradê do horizonte ao topo, desenhado como fundo.
    bool sky = false;
    Color skyTop{0.35f, 0.6f, 0.95f, 1}, skyHorizon{0.75f, 0.87f, 0.98f, 1};
    float horizonY = 0.6f;                   // altura do horizonte na tela (0 = topo, 1 = base)
    float aoStrength = 0.6f;                 // oclusão de ambiente dos blocos (0 = desligada)
    float time = 0;                          // segundos (ondulação da água)
    // Reflexos (mapa de ambiente): de onde a cena é vista para o cubo de reflexo.
    bool reflections = false;
    Vec3 probe;
    bool refraction = true;                  // falso na qualidade baixa
};

struct DrawList3D {
    Color clear{0, 0, 0, 1};
    Mat4 viewProj = Mat4::identity();
    Lighting3D lighting;
    std::vector<std::string> textures;
    std::vector<Batch3D> batches;
    PostFx post;                         // efeitos de tela (só no jogo)

    int texture(const std::string& path) {
        for (size_t i = 0; i < textures.size(); ++i) if (textures[i] == path) return (int)i;
        textures.push_back(path);
        return (int)textures.size() - 1;
    }
    Batch3D& batch(int tex, bool translucent, bool caster = true, const Material3D* mat = nullptr, bool shadowOnly = false,
                   int region = -1) {
        Material3D m = mat ? *mat : Material3D();
        for (auto& b : batches)
            if (b.tex == tex && b.translucent == translucent && b.caster == caster && b.shadowOnly == shadowOnly &&
                b.region == region && b.mat == m)
                return b;
        Batch3D nb;
        if (!spare_.empty()) {   // reaproveita a memória de vértices do quadro anterior
            nb.verts = std::move(spare_.back());
            spare_.pop_back();
        }
        nb.region = region;
        nb.tex = tex;
        nb.translucent = translucent;
        nb.caster = caster;
        nb.shadowOnly = shadowOnly;
        nb.mat = m;
        batches.push_back(nb);
        return batches.back();
    }
    // Quadrilátero a-b-c-d (sentido anti-horário visto de frente), com a normal n.
    // ao: oclusão por vértice (a, b, c, d) ou nulo (sem oclusão).
    void quad(int tex, bool translucent, Vec3 a, Vec3 b, Vec3 c, Vec3 d, float u0, float v0, float u1, float v1, Color col,
              Vec3 n = Vec3(0, 0, 1), bool caster = true, bool shadowOnly = false, const float* ao = nullptr,
              const Material3D* mat = nullptr) {
        Batch3D& bt = batch(tex, translucent, caster && !translucent, mat, shadowOnly);
        auto mk = [&](Vec3 p, float u, float v, int i) {
            Vertex3D vx{p.x, p.y, p.z, u, v, col.r, col.g, col.b, col.a, n.x, n.y, n.z};
            if (ao) vx.ao = ao[i];
            return vx;
        };
        const Vertex3D va = mk(a, u0, v1, 0), vb = mk(b, u1, v1, 1), vc = mk(c, u1, v0, 2), vd = mk(d, u0, v0, 3);
        // Diagonal pela qual a oclusão interpola melhor (evita o degradê "torto" nos cantos).
        if (ao && ao[0] + ao[2] < ao[1] + ao[3]) bt.verts.insert(bt.verts.end(), {va, vb, vd, vb, vc, vd});
        else bt.verts.insert(bt.verts.end(), {va, vb, vc, va, vc, vd});
    }
    size_t triangles() const {
        size_t n = 0;
        for (auto& b : batches) if (!b.shadowOnly) n += b.verts.size() / 3;
        return n;
    }
    // Limpa para o próximo quadro, guardando a memória dos vértices (evita realocar tudo a cada quadro).
    void clearAll() {
        textures.clear();
        for (auto& b : batches) {
            if (spare_.size() >= 256 || b.verts.capacity() == 0) continue;
            b.verts.clear();
            spare_.push_back(std::move(b.verts));
        }
        batches.clear();
    }
    // Devolve memória de vértices que não é mais usada (reaproveitada pelos próximos lotes).
    std::vector<Vertex3D> takeSpare() {
        if (spare_.empty()) return {};
        std::vector<Vertex3D> v = std::move(spare_.back());
        spare_.pop_back();
        return v;
    }
    void recycle(std::vector<Vertex3D>&& v) {
        if (spare_.size() >= 256 || v.capacity() == 0) return;
        v.clear();
        spare_.push_back(std::move(v));
    }
    // Acrescenta uma cópia do lote b (configuração e vértices), reaproveitando memória guardada.
    void appendCopy(const Batch3D& b) {
        std::vector<Vertex3D> v;
        if (!spare_.empty()) {
            v = std::move(spare_.back());
            spare_.pop_back();
        }
        v.assign(b.verts.begin(), b.verts.end());
        batches.emplace_back();
        Batch3D& nb = batches.back();
        nb.tex = b.tex;
        nb.translucent = b.translucent;
        nb.caster = b.caster;
        nb.shadowOnly = b.shadowOnly;
        nb.shadowPush = b.shadowPush;
        nb.mat = b.mat;
        nb.region = b.region;
        nb.verts = std::move(v);
    }

    // Geometria estática da fase (blocos, chão, água, relevo) já montada: só é refeita quando o mapa muda
    // (chave = resumo de tudo o que ela usa). Antes era recalculada a cada quadro (~1/3 do custo da cena 3D).
    struct StaticCache {
        bool valid = false;
        uint64_t key = 0;
        std::vector<std::string> textures;
        std::vector<Batch3D> batches;
        size_t rebuilds = 0;   // quantas vezes foi refeita (testes e medições)
    } staticCache;

private:
    std::vector<std::vector<Vertex3D>> spare_;
public:
};

} // namespace mg
