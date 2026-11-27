// GLRenderer.h - backend OpenGL ES 2.0 da DrawList (Android; também roda em Linux com Mesa).
// Todas as chamadas devem acontecer na thread que possui o contexto GL.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "DrawList.h"

namespace mg {

class GLRenderer {
public:
    // Chamar quando o contexto GL é (re)criado: os objetos antigos já não existem.
    bool init(std::string& err);
    // Apaga as texturas (ex.: imagem reimportada). Recarrega sob demanda.
    void releaseTextures();
    void render(const DrawList& list, int w, int h);
    bool ready() const { return program_ != 0; }

private:
    unsigned textureFor(const std::string& path);
    unsigned program_ = 0, vbo_ = 0, white_ = 0;
    int aPos_ = -1, aUv_ = -1, aColor_ = -1, uScreen_ = -1, uTex_ = -1;
    std::map<std::string, unsigned> textures_;
    std::vector<float> verts_;
};

} // namespace mg
