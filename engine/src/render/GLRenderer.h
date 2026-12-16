// GLRenderer.h - backend OpenGL ES 2.0 da DrawList (Android; também roda em Linux com Mesa).
// Todas as chamadas devem acontecer na thread que possui o contexto GL.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "DrawList.h"
#include "DrawList3D.h"
#include "GLPost.h"

namespace mg {

class GLRenderer {
public:
    // Chamar quando o contexto GL é (re)criado: os objetos antigos já não existem.
    bool init(std::string& err);
    // Apaga as texturas (ex.: imagem reimportada). Recarrega sob demanda.
    void releaseTextures();
    void render(const DrawList& list, int w, int h);
    // Modo 3D: teste de profundidade; opacos/recortados primeiro, translúcidos (sombras) depois.
    void render3D(const DrawList3D& list, int w, int h);
    bool ready() const { return program_ != 0; }
    // Erro do shader de tela escrito pelo usuário (vazio = ok).
    const std::string& shaderError() const { return post_.shaderError(); }

    // Estatísticas do último quadro (contador de desempenho).
    int drawCalls() const { return drawCalls_; }
    int quads() const { return quads_; }
    int atlasPages() const { return (int)pages_.size(); }

private:
    GLPost post_;
    void renderList(const DrawList& list, int w, int h);
    void renderList3D(const DrawList3D& list, int w, int h);
    // Atlas: as imagens são empacotadas em "páginas" grandes (prateleiras), com 2 px de borda
    // repetida para a amostragem nearest nunca pegar o vizinho. Menos trocas de textura =
    // menos chamadas de desenho por quadro.
    struct Entry { unsigned tex = 0; float u0 = 0, v0 = 0, u1 = 1, v1 = 1; };
    struct Page { unsigned tex = 0; int size = 2048; int x = 0, y = 0, shelfH = 0; };
    const Entry& entryFor(const std::string& path);
    unsigned program_ = 0, vbo_ = 0, white_ = 0;
    unsigned program3d_ = 0, programShadow_ = 0, programCube_ = 0;
    // Sombras de luzes pontuais: um cubo (6 faces) por luz, até cubeSlots_ (4, ou menos se faltar unidade de textura).
    unsigned cubeFbo_ = 0, cubeDepth_ = 0, cubeTex_[4] = {0, 0, 0, 0}, casterVbo_ = 0;
    int cubeSize_ = 256, cubeSlots_ = 0;
    bool cubeOk_ = true;
    std::vector<float> casterVerts_;
    bool ensureCube(int k);
    // Mapa de ambiente (reflexos): cubo com mipmaps, na unidade 5; uma face atualizada por quadro.
    unsigned envTex_ = 0, envFbo_ = 0, envDepth_ = 0;
    int envSize_ = 128, envFace_ = 0, envReady_ = 0;
    bool envOk_ = true, envSlot_ = false;
    Vec3 envProbe_;
    bool ensureEnv();
    // Refração: cópia da cena opaca (unidade 7), do tamanho da tela.
    unsigned sceneTex_ = 0;
    int sceneW_ = 0, sceneH_ = 0;
    bool refractSlot_ = false;
    int quality_ = 2;
public:
    // Qualidade gráfica (0..2): tamanho dos mapas de sombra; os efeitos em si saem na montagem da cena.
    void setQuality(int q);
private:
    unsigned shadowFbo_ = 0, shadowTex_ = 0, shadowDepth_ = 0;
    int shadowSize_ = 0;
    bool shadowOk_ = true;
    void ensureShadowTarget();
    void uploadBatch(const Batch3D& b, const Entry* e);
    void renderSkyGradient(Color top, Color horizon, float horizonY, int w, int h);
    int aPos_ = -1, aUv_ = -1, aColor_ = -1, aFx_ = -1, uScreen_ = -1, uTex_ = -1, uTime_ = -1;
    int maxTex_ = 2048;
    std::map<std::string, Entry> entries_;
    std::vector<Page> pages_;
    std::vector<unsigned> standalone_;
    std::vector<float> verts_;
    int drawCalls_ = 0, quads_ = 0;
};

} // namespace mg
