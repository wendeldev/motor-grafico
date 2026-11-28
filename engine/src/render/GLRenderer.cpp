#include "GLRenderer.h"

#include <GLES2/gl2.h>

#include <algorithm>

#include "Image.h"

namespace mg {

static const char* kVS =
    "attribute vec2 a_pos;\n"
    "attribute vec2 a_uv;\n"
    "attribute vec4 a_color;\n"
    "uniform vec2 u_screen;\n"
    "varying vec2 v_uv;\n"
    "varying vec4 v_color;\n"
    "void main() {\n"
    "  v_uv = a_uv;\n"
    "  v_color = a_color;\n"
    "  gl_Position = vec4(a_pos.x / u_screen.x * 2.0 - 1.0, 1.0 - a_pos.y / u_screen.y * 2.0, 0.0, 1.0);\n"
    "}\n";

static const char* kFS =
    "precision mediump float;\n"
    "uniform sampler2D u_tex;\n"
    "varying vec2 v_uv;\n"
    "varying vec4 v_color;\n"
    "void main() {\n"
    "  gl_FragColor = texture2D(u_tex, v_uv) * v_color;\n"
    "}\n";

static const char* kVS3 =
    "attribute vec3 a_pos;\n"
    "attribute vec2 a_uv;\n"
    "attribute vec4 a_color;\n"
    "uniform mat4 u_mvp;\n"
    "varying vec2 v_uv;\n"
    "varying vec4 v_color;\n"
    "void main() {\n"
    "  v_uv = a_uv;\n"
    "  v_color = a_color;\n"
    "  gl_Position = u_mvp * vec4(a_pos, 1.0);\n"
    "}\n";

static const char* kFS3 =
    "precision mediump float;\n"
    "uniform sampler2D u_tex;\n"
    "uniform float u_cutout;\n"
    "varying vec2 v_uv;\n"
    "varying vec4 v_color;\n"
    "void main() {\n"
    "  vec4 c = texture2D(u_tex, v_uv) * v_color;\n"
    "  if (c.a < u_cutout) discard;\n"
    "  gl_FragColor = c;\n"
    "}\n";

static GLuint compile(GLenum type, const char* src, std::string& err) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(s, sizeof log, nullptr, log);
        err = log;
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint uploadTexture(int w, int h, const unsigned char* rgba) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return t;
}

bool GLRenderer::init(std::string& err) {
    // Contexto novo: os ids antigos não são válidos, apenas esquecemos.
    entries_.clear();
    pages_.clear();
    standalone_.clear();
    program_ = 0;
    program3d_ = 0;
    GLuint vs = compile(GL_VERTEX_SHADER, kVS, err);
    if (!vs) return false;
    GLuint fs = compile(GL_FRAGMENT_SHADER, kFS, err);
    if (!fs) return false;
    GLuint p = glCreateProgram();
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    glLinkProgram(p);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(p, sizeof log, nullptr, log);
        err = log;
        return false;
    }
    program_ = p;
    aPos_ = glGetAttribLocation(p, "a_pos");
    aUv_ = glGetAttribLocation(p, "a_uv");
    aColor_ = glGetAttribLocation(p, "a_color");
    uScreen_ = glGetUniformLocation(p, "u_screen");
    uTex_ = glGetUniformLocation(p, "u_tex");
    // Programa do modo 3D.
    {
        std::string e3;
        GLuint v3 = compile(GL_VERTEX_SHADER, kVS3, e3), f3 = v3 ? compile(GL_FRAGMENT_SHADER, kFS3, e3) : 0;
        if (!v3 || !f3) { err = "shader 3D: " + e3; return false; }
        GLuint p3 = glCreateProgram();
        glAttachShader(p3, v3);
        glAttachShader(p3, f3);
        glLinkProgram(p3);
        glDeleteShader(v3);
        glDeleteShader(f3);
        GLint ok3 = 0;
        glGetProgramiv(p3, GL_LINK_STATUS, &ok3);
        if (!ok3) { err = "shader 3D não ligou"; return false; }
        program3d_ = p3;
        a3Pos_ = glGetAttribLocation(p3, "a_pos");
        a3Uv_ = glGetAttribLocation(p3, "a_uv");
        a3Color_ = glGetAttribLocation(p3, "a_color");
        u3Mvp_ = glGetUniformLocation(p3, "u_mvp");
        u3Tex_ = glGetUniformLocation(p3, "u_tex");
        u3Cutout_ = glGetUniformLocation(p3, "u_cutout");
    }
    glGenBuffers(1, &vbo_);
    const unsigned char white[4] = {255, 255, 255, 255};
    white_ = uploadTexture(1, 1, white);
    GLint mx = 2048;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &mx);
    maxTex_ = std::max(256, std::min(2048, (int)mx));
    return true;
}

void GLRenderer::releaseTextures() {
    for (auto& p : pages_) glDeleteTextures(1, &p.tex);
    for (auto t : standalone_) glDeleteTextures(1, &t);
    pages_.clear();
    standalone_.clear();
    entries_.clear();
}

const GLRenderer::Entry& GLRenderer::entryFor(const std::string& path) {
    auto it = entries_.find(path);
    if (it != entries_.end()) return it->second;
    Image img;
    loadImage(path, img);
    const int pad = 2;
    int w = img.w + 2 * pad, h = img.h + 2 * pad;
    Entry e;
    if (w > maxTex_ || h > maxTex_) {
        // Grande demais para o atlas: textura própria.
        e.tex = uploadTexture(img.w, img.h, img.rgba.data());
        standalone_.push_back(e.tex);
        return entries_[path] = e;
    }
    // Procura espaço numa página (prateleiras da esquerda para a direita, de cima para baixo).
    Page* page = nullptr;
    for (auto& p : pages_) {
        if (p.x + w > p.size) { p.x = 0; p.y += p.shelfH; p.shelfH = 0; }
        if (p.y + h <= p.size) { page = &p; break; }
    }
    if (!page) {
        Page np;
        np.size = maxTex_;
        std::vector<unsigned char> clear((size_t)np.size * np.size * 4, 0);
        np.tex = uploadTexture(np.size, np.size, clear.data());
        pages_.push_back(np);
        page = &pages_.back();
    }
    // Copia a imagem com a borda repetida (extrude) de 2 px.
    std::vector<unsigned char> buf((size_t)w * h * 4);
    for (int y = 0; y < h; ++y) {
        int sy = std::min(img.h - 1, std::max(0, y - pad));
        for (int x = 0; x < w; ++x) {
            int sx = std::min(img.w - 1, std::max(0, x - pad));
            std::copy_n(&img.rgba[((size_t)sy * img.w + sx) * 4], 4, &buf[((size_t)y * w + x) * 4]);
        }
    }
    glBindTexture(GL_TEXTURE_2D, page->tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, page->x, page->y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, buf.data());
    float inv = 1.f / page->size;
    e.tex = page->tex;
    e.u0 = (page->x + pad) * inv;
    e.v0 = (page->y + pad) * inv;
    e.u1 = (page->x + pad + img.w) * inv;
    e.v1 = (page->y + pad + img.h) * inv;
    page->x += w;
    page->shelfH = std::max(page->shelfH, h);
    return entries_[path] = e;
}

void GLRenderer::render(const DrawList& list, int w, int h) {
    drawCalls_ = 0;
    quads_ = (int)list.quads.size();
    glViewport(0, 0, w, h);
    glClearColor(list.clear.r, list.clear.g, list.clear.b, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    if (!program_ || list.quads.empty()) return;
    glUseProgram(program_);
    glUniform2f(uScreen_, (float)w, (float)h);
    glUniform1i(uTex_, 0);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    const GLsizei stride = 8 * sizeof(float);
    glEnableVertexAttribArray((GLuint)aPos_);
    glEnableVertexAttribArray((GLuint)aUv_);
    glEnableVertexAttribArray((GLuint)aColor_);

    // Resolve a textura (página do atlas) de cada imagem usada neste quadro.
    std::vector<const Entry*> ents(list.textures.size());
    for (size_t t = 0; t < list.textures.size(); ++t) ents[t] = &entryFor(list.textures[t]);
    Entry whiteEntry;
    whiteEntry.tex = white_;
    size_t i = 0;
    const size_t n = list.quads.size();
    while (i < n) {
        const Entry* e0 = list.quads[i].tex >= 0 ? ents[(size_t)list.quads[i].tex] : &whiteEntry;
        GLuint tex = e0->tex;
        verts_.clear();
        size_t j = i;
        // Agrupa quads consecutivos da mesma textura/página (ordem de desenho preservada).
        while (j < n && (j - i) < 8000) {
            const Quad& q = list.quads[j];
            const Entry* e = q.tex >= 0 ? ents[(size_t)q.tex] : &whiteEntry;
            if (e->tex != tex) break;
            float du = e->u1 - e->u0, dv = e->v1 - e->v0;
            float u0 = e->u0 + q.u0 * du, u1 = e->u0 + q.u1 * du;
            float v0 = e->v0 + q.v0 * dv, v1 = e->v0 + q.v1 * dv;
            const float v[6][4] = {{q.x0, q.y0, u0, v0}, {q.x1, q.y0, u1, v0}, {q.x1, q.y1, u1, v1},
                                   {q.x0, q.y0, u0, v0}, {q.x1, q.y1, u1, v1}, {q.x0, q.y1, u0, v1}};
            for (auto& p : v) {
                verts_.insert(verts_.end(), {p[0], p[1], p[2], p[3], q.color.r, q.color.g, q.color.b, q.color.a});
            }
            ++j;
        }
        glBindTexture(GL_TEXTURE_2D, tex);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(verts_.size() * sizeof(float)), verts_.data(), GL_STREAM_DRAW);
        glVertexAttribPointer((GLuint)aPos_, 2, GL_FLOAT, GL_FALSE, stride, (const void*)0);
        glVertexAttribPointer((GLuint)aUv_, 2, GL_FLOAT, GL_FALSE, stride, (const void*)(2 * sizeof(float)));
        glVertexAttribPointer((GLuint)aColor_, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(4 * sizeof(float)));
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(verts_.size() / 8));
        ++drawCalls_;
        i = j;
    }
    glDisableVertexAttribArray((GLuint)aPos_);
    glDisableVertexAttribArray((GLuint)aUv_);
    glDisableVertexAttribArray((GLuint)aColor_);
}

void GLRenderer::render3D(const DrawList3D& list, int w, int h) {
    drawCalls_ = 0;
    quads_ = (int)list.triangles() / 2;
    glViewport(0, 0, w, h);
    glClearColor(list.clear.r, list.clear.g, list.clear.b, 1.f);
    glClearDepthf(1.f);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (!program3d_) return;
    glUseProgram(program3d_);
    glUniformMatrix4fv(u3Mvp_, 1, GL_FALSE, list.viewProj.m);
    glUniform1i(u3Tex_, 0);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    const GLsizei stride = 9 * sizeof(float);
    glEnableVertexAttribArray((GLuint)a3Pos_);
    glEnableVertexAttribArray((GLuint)a3Uv_);
    glEnableVertexAttribArray((GLuint)a3Color_);
    std::vector<const Entry*> ents(list.textures.size());
    for (size_t t = 0; t < list.textures.size(); ++t) ents[t] = &entryFor(list.textures[t]);
    Entry whiteEntry;
    whiteEntry.tex = white_;
    for (int pass = 0; pass < 2; ++pass) {
        bool translucent = pass == 1;
        if (translucent) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
            glUniform1f(u3Cutout_, 0.01f);
        } else {
            glDisable(GL_BLEND);
            glDepthMask(GL_TRUE);
            glUniform1f(u3Cutout_, 0.5f);   // sprites: pixel transparente não escreve profundidade
        }
        for (const Batch3D& b : list.batches) {
            if (b.translucent != translucent || b.verts.empty()) continue;
            const Entry* e = b.tex >= 0 ? ents[(size_t)b.tex] : &whiteEntry;
            float du = e->u1 - e->u0, dv = e->v1 - e->v0;
            verts_.clear();
            verts_.reserve(b.verts.size() * 9);
            for (const Vertex3D& v : b.verts)
                verts_.insert(verts_.end(), {v.x, v.y, v.z, e->u0 + v.u * du, e->v0 + v.v * dv, v.r, v.g, v.b, v.a});
            glBindTexture(GL_TEXTURE_2D, e->tex);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(verts_.size() * sizeof(float)), verts_.data(), GL_STREAM_DRAW);
            glVertexAttribPointer((GLuint)a3Pos_, 3, GL_FLOAT, GL_FALSE, stride, (const void*)0);
            glVertexAttribPointer((GLuint)a3Uv_, 2, GL_FLOAT, GL_FALSE, stride, (const void*)(3 * sizeof(float)));
            glVertexAttribPointer((GLuint)a3Color_, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(5 * sizeof(float)));
            glDrawArrays(GL_TRIANGLES, 0, (GLsizei)b.verts.size());
            ++drawCalls_;
        }
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_DEPTH_TEST);
    glDisableVertexAttribArray((GLuint)a3Pos_);
    glDisableVertexAttribArray((GLuint)a3Uv_);
    glDisableVertexAttribArray((GLuint)a3Color_);
}

} // namespace mg
