#include "GLRenderer.h"

#include <GLES2/gl2.h>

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
    textures_.clear();
    program_ = 0;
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
    glGenBuffers(1, &vbo_);
    const unsigned char white[4] = {255, 255, 255, 255};
    white_ = uploadTexture(1, 1, white);
    return true;
}

void GLRenderer::releaseTextures() {
    for (auto& kv : textures_) glDeleteTextures(1, &kv.second);
    textures_.clear();
}

unsigned GLRenderer::textureFor(const std::string& path) {
    auto it = textures_.find(path);
    if (it != textures_.end()) return it->second;
    Image img;
    loadImage(path, img);
    GLuint t = uploadTexture(img.w, img.h, img.rgba.data());
    textures_[path] = t;
    return t;
}

void GLRenderer::render(const DrawList& list, int w, int h) {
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

    size_t i = 0;
    const size_t n = list.quads.size();
    while (i < n) {
        int tex = list.quads[i].tex;
        verts_.clear();
        size_t j = i;
        // Agrupa quads consecutivos com a mesma textura (ordem de desenho preservada).
        while (j < n && list.quads[j].tex == tex && (j - i) < 8000) {
            const Quad& q = list.quads[j];
            const float v[6][4] = {{q.x0, q.y0, q.u0, q.v0}, {q.x1, q.y0, q.u1, q.v0}, {q.x1, q.y1, q.u1, q.v1},
                                   {q.x0, q.y0, q.u0, q.v0}, {q.x1, q.y1, q.u1, q.v1}, {q.x0, q.y1, q.u0, q.v1}};
            for (auto& p : v) {
                verts_.insert(verts_.end(), {p[0], p[1], p[2], p[3], q.color.r, q.color.g, q.color.b, q.color.a});
            }
            ++j;
        }
        glBindTexture(GL_TEXTURE_2D, tex >= 0 ? textureFor(list.textures[(size_t)tex]) : white_);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(verts_.size() * sizeof(float)), verts_.data(), GL_STREAM_DRAW);
        glVertexAttribPointer((GLuint)aPos_, 2, GL_FLOAT, GL_FALSE, stride, (const void*)0);
        glVertexAttribPointer((GLuint)aUv_, 2, GL_FLOAT, GL_FALSE, stride, (const void*)(2 * sizeof(float)));
        glVertexAttribPointer((GLuint)aColor_, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(4 * sizeof(float)));
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(verts_.size() / 8));
        i = j;
    }
    glDisableVertexAttribArray((GLuint)aPos_);
    glDisableVertexAttribArray((GLuint)aUv_);
    glDisableVertexAttribArray((GLuint)aColor_);
}

} // namespace mg
