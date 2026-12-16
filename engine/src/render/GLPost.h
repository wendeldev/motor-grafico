// GLPost.h - pós-processamento OpenGL ES 2.0: a cena é desenhada numa textura (begin), depois end() aplica, numa
// passada de tela inteira, o mapa de luz 2D, o brilho (bloom em 1/4 da resolução), os efeitos de cor e, se houver,
// o shader do usuário. Sem efeitos nem luzes, nada disso roda (custo zero).
#pragma once
#include <map>
#include <string>

#include "PostFx.h"

namespace mg {

class GLPost {
public:
    // Contexto GL (re)criado: os objetos antigos já não existem.
    void reset();
    // Começa a desenhar a cena fora da tela. Retorna false (e a cena vai direto para a tela) se não precisa ou falhar.
    bool begin(const PostFx& fx, const Lighting2D* lights, int w, int h);
    // Aplica os efeitos e desenha na tela (ou no framebuffer que estava ligado antes de begin).
    void end(const PostFx& fx, const Lighting2D* lights, int w, int h);
    // Erro de compilação do shader do usuário (vazio = ok). Mostrado no jogo para quem está criando.
    const std::string& shaderError() const { return shaderError_; }
    int passes() const { return passes_; }

private:
    struct Target { unsigned fbo = 0, tex = 0, depth = 0, stencil = 0; int w = 0, h = 0; };
    bool ensure(Target& t, int w, int h, bool depth, bool stencil = false);
    void drawFullscreen();
    void drawShadowedLights(const Lighting2D& lights, int w, int h);
    bool ensurePrograms();
    unsigned userProgram(const std::string& code);

    Target scene_, bloomA_, bloomB_, light_, mid_;
    unsigned vbo_ = 0, lightVbo_ = 0;
    unsigned progUber_ = 0, progBright_ = 0, progBlur_ = 0, progLight_ = 0;
    bool programsTried_ = false, ok_ = true;
    std::map<std::string, unsigned> userPrograms_;   // por código (0 = não compilou)
    std::string shaderError_;
    int prevFbo_ = 0;
    int passes_ = 0;
};

} // namespace mg
