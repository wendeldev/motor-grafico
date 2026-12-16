#include "GLPost.h"

#include <GLES2/gl2.h>

#include <algorithm>
#include <vector>

namespace mg {

namespace {

const char* kVSFull =
    "attribute vec2 a_pos;\n"
    "varying vec2 v_uv;\n"
    "void main() {\n"
    "  v_uv = a_pos * 0.5 + 0.5;\n"
    "  gl_Position = vec4(a_pos, 0.0, 1.0);\n"
    "}\n";

// Passada final: mapa de luz 2D, brilho, cor, vinheta, pixelado, TV antiga, aberração, cinza, sépia, ondas.
const char* kFSUber =
    "precision mediump float;\n"
    "varying vec2 v_uv;\n"
    "uniform sampler2D u_scene, u_bloom, u_light;\n"
    "uniform vec2 u_res;\n"
    "uniform float u_time, u_bloomK, u_vignette, u_bright, u_contrast, u_sat, u_pixel, u_crt, u_aberr, u_gray, u_sepia, u_wave, u_useLight, u_rays;\n"
    "uniform vec3 u_tint, u_sunCol;\n"
    "uniform vec2 u_sun;\n"
    "vec3 samp(vec2 uv) {\n"
    "  if (u_aberr > 0.0) {\n"
    "    vec2 d = (uv - 0.5) * u_aberr * 0.012;\n"
    "    return vec3(texture2D(u_scene, uv + d).r, texture2D(u_scene, uv).g, texture2D(u_scene, uv - d).b);\n"
    "  }\n"
    "  return texture2D(u_scene, uv).rgb;\n"
    "}\n"
    "void main() {\n"
    "  vec2 uv = v_uv;\n"
    "  if (u_crt > 0.0) {\n"
    "    vec2 c = uv * 2.0 - 1.0;\n"
    "    c *= 1.0 + u_crt * 0.08 * dot(c, c);\n"
    "    uv = c * 0.5 + 0.5;\n"
    "    if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) { gl_FragColor = vec4(0.0, 0.0, 0.0, 1.0); return; }\n"
    "  }\n"
    "  if (u_wave > 0.0) {\n"
    "    uv.x += sin(uv.y * 28.0 + u_time * 2.6) * 0.0045 * u_wave;\n"
    "    uv.y += cos(uv.x * 22.0 + u_time * 2.1) * 0.0035 * u_wave;\n"
    "  }\n"
    "  if (u_pixel > 1.0) { vec2 px = u_res / u_pixel; uv = (floor(uv * px) + 0.5) / px; }\n"
    "  vec3 c = samp(uv);\n"
    "  if (u_useLight > 0.0) c *= texture2D(u_light, uv).rgb * 2.0;\n"
    "  c += texture2D(u_bloom, uv).rgb * u_bloomK;\n"
    // Raios de sol: caminha do pixel até o sol somando o que é bem claro (céu perto do sol); o que fica na frente
    // (montanhas, árvores) interrompe a soma e forma os "feixes".
    "  if (u_rays > 0.0) {\n"
    "    vec2 d = (u_sun - uv) / 24.0;\n"
    "    vec2 p = uv;\n"
    "    float decay = 1.0;\n"
    "    vec3 acc = vec3(0.0);\n"
    "    for (int i = 0; i < 24; i++) {\n"
    "      p += d;\n"
    "      vec3 s = texture2D(u_scene, clamp(p, 0.0, 1.0)).rgb;\n"
    "      acc += s * max(dot(s, vec3(0.333)) - 0.68, 0.0) * 3.0 * decay;\n"
    "      decay *= 0.95;\n"
    "    }\n"
    "    float near = 1.0 - smoothstep(0.0, 1.2, distance(uv, u_sun));\n"
    "    c += acc / 24.0 * u_rays * 3.0 * u_sunCol * (0.4 + 0.6 * near);\n"
    "  }\n"
    "  c = (c - 0.5) * u_contrast + 0.5 + u_bright;\n"
    "  float l = dot(c, vec3(0.299, 0.587, 0.114));\n"
    "  c = mix(vec3(l), c, u_sat);\n"
    "  c = mix(c, vec3(l), u_gray);\n"
    "  c = mix(c, vec3(l) * vec3(1.2, 1.0, 0.78), u_sepia);\n"
    "  c *= u_tint;\n"
    "  if (u_crt > 0.0) c *= 1.0 - u_crt * 0.22 * (0.5 + 0.5 * sin(gl_FragCoord.y * 3.14159));\n"
    "  if (u_vignette > 0.0) c *= 1.0 - u_vignette * smoothstep(0.3, 0.85, distance(v_uv, vec2(0.5)));\n"
    "  gl_FragColor = vec4(clamp(c, 0.0, 1.0), 1.0);\n"
    "}\n";

// Brilho: só o que passa do limiar.
const char* kFSBright =
    "precision mediump float;\n"
    "varying vec2 v_uv;\n"
    "uniform sampler2D u_scene;\n"
    "uniform float u_th;\n"
    "void main() {\n"
    "  vec3 c = texture2D(u_scene, v_uv).rgb;\n"
    "  float l = max(c.r, max(c.g, c.b));\n"
    "  gl_FragColor = vec4(c * smoothstep(u_th, u_th + 0.25, l), 1.0);\n"
    "}\n";

// Desfoque gaussiano numa direção (9 amostras).
const char* kFSBlur =
    "precision mediump float;\n"
    "varying vec2 v_uv;\n"
    "uniform sampler2D u_scene;\n"
    "uniform vec2 u_dir;\n"
    "void main() {\n"
    "  vec3 c = texture2D(u_scene, v_uv).rgb * 0.227;\n"
    "  c += texture2D(u_scene, v_uv + u_dir * 1.385).rgb * 0.316;\n"
    "  c += texture2D(u_scene, v_uv - u_dir * 1.385).rgb * 0.316;\n"
    "  c += texture2D(u_scene, v_uv + u_dir * 3.231).rgb * 0.070;\n"
    "  c += texture2D(u_scene, v_uv - u_dir * 3.231).rgb * 0.070;\n"
    "  gl_FragColor = vec4(c, 1.0);\n"
    "}\n";

// Luzes 2D: círculos somados (metade da força: o mapa guarda até 2x de luz).
const char* kVSLight =
    "attribute vec2 a_pos;\n"
    "attribute vec2 a_local;\n"
    "attribute vec3 a_color;\n"
    "varying vec2 v_local;\n"
    "varying vec3 v_color;\n"
    "void main() { v_local = a_local; v_color = a_color; gl_Position = vec4(a_pos, 0.0, 1.0); }\n";
const char* kFSLight =
    "precision mediump float;\n"
    "varying vec2 v_local;\n"
    "varying vec3 v_color;\n"
    "void main() {\n"
    "  float d = clamp(1.0 - length(v_local), 0.0, 1.0);\n"
    "  gl_FragColor = vec4(v_color * d * d * 0.5, 1.0);\n"
    "}\n";

GLuint compileShader(GLenum type, const std::string& src, std::string& err) {
    GLuint s = glCreateShader(type);
    const char* p = src.c_str();
    glShaderSource(s, 1, &p, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = {0};
        glGetShaderInfoLog(s, sizeof log, nullptr, log);
        err = log;
        glDeleteShader(s);
        return 0;
    }
    return s;
}

GLuint linkProgram(const std::string& vs, const std::string& fs, std::string& err, bool light = false) {
    GLuint v = compileShader(GL_VERTEX_SHADER, vs, err);
    if (!v) return 0;
    GLuint f = compileShader(GL_FRAGMENT_SHADER, fs, err);
    if (!f) { glDeleteShader(v); return 0; }
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glBindAttribLocation(p, 0, "a_pos");
    if (light) {
        glBindAttribLocation(p, 1, "a_local");
        glBindAttribLocation(p, 2, "a_color");
    }
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024] = {0};
        glGetProgramInfoLog(p, sizeof log, nullptr, log);
        err = log;
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

void setTex(GLuint prog, const char* name, int unit, GLuint tex) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, tex);
    glUniform1i(glGetUniformLocation(prog, name), unit);
}

} // namespace

// Modelo do shader do usuário: ele escreve só a função efeito(uv); cena(uv), tempo e resolucao já existem.
std::string userShaderSource(const std::string& code) {
    return "precision mediump float;\n"
           "varying vec2 v_uv;\n"
           "uniform sampler2D u_scene;\n"
           "uniform vec2 u_res;\n"
           "uniform float u_time;\n"
           "vec4 cena(vec2 uv) { return texture2D(u_scene, uv); }\n"
           "#define tempo u_time\n"
           "#define resolucao u_res\n"
           "#line 1\n" +
           code +
           "\nvoid main() { gl_FragColor = vec4(efeito(v_uv).rgb, 1.0); }\n";
}

void GLPost::reset() {
    scene_ = bloomA_ = bloomB_ = light_ = mid_ = Target();
    vbo_ = lightVbo_ = 0;
    progUber_ = progBright_ = progBlur_ = progLight_ = 0;
    programsTried_ = false;
    ok_ = true;
    userPrograms_.clear();
    shaderError_.clear();
}

bool GLPost::ensure(Target& t, int w, int h, bool depth, bool stencil) {
    w = std::max(1, w);
    h = std::max(1, h);
    if (t.fbo && t.w == w && t.h == h && (!stencil || t.stencil)) return true;
    if (!t.fbo) {
        glGenFramebuffers(1, &t.fbo);
        glGenTextures(1, &t.tex);
    }
    glBindTexture(GL_TEXTURE_2D, t.tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
    if (depth) {
        if (!t.depth) glGenRenderbuffers(1, &t.depth);
        glBindRenderbuffer(GL_RENDERBUFFER, t.depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, t.depth);
    }
    if (stencil) {   // sombras das luzes 2D: marca as áreas atrás das paredes
        if (!t.stencil) glGenRenderbuffers(1, &t.stencil);
        glBindRenderbuffer(GL_RENDERBUFFER, t.stencil);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_STENCIL_INDEX8, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, t.stencil);
    }
    bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo_);
    t.w = w;
    t.h = h;
    return ok;
}

bool GLPost::ensurePrograms() {
    if (programsTried_) return ok_;
    programsTried_ = true;
    std::string err;
    progUber_ = linkProgram(kVSFull, kFSUber, err);
    progBright_ = linkProgram(kVSFull, kFSBright, err);
    progBlur_ = linkProgram(kVSFull, kFSBlur, err);
    progLight_ = linkProgram(kVSLight, kFSLight, err, true);
    ok_ = progUber_ && progBright_ && progBlur_ && progLight_;
    if (!ok_) return false;
    const float quad[] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof quad, quad, GL_STATIC_DRAW);
    glGenBuffers(1, &lightVbo_);
    return true;
}

unsigned GLPost::userProgram(const std::string& code) {
    auto it = userPrograms_.find(code);
    if (it != userPrograms_.end()) return it->second;
    std::string err;
    GLuint p = linkProgram(kVSFull, userShaderSource(code), err);
    userPrograms_[code] = p;
    shaderError_ = p ? "" : err;
    return p;
}

void GLPost::drawFullscreen() {
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisableVertexAttribArray(0);
    ++passes_;
}

bool GLPost::begin(const PostFx& fx, const Lighting2D* lights, int w, int h) {
    passes_ = 0;
    bool light = lights && lights->enabled;
    if (!fx.active() && !light) return false;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo_);
    if (!ensurePrograms() || !ensure(scene_, w, h, true)) return false;
    glBindFramebuffer(GL_FRAMEBUFFER, scene_.fbo);
    return true;
}

// Uma luz por vez: as sombras das paredes vão para o stencil (sem cor) e a luz só pinta onde não há sombra.
void GLPost::drawShadowedLights(const Lighting2D& L, int w, int h) {
    auto nx = [&](float x) { return x / w * 2 - 1; };
    auto ny = [&](float y) { return 1 - y / h * 2; };
    glUseProgram(progLight_);
    glBindBuffer(GL_ARRAY_BUFFER, lightVbo_);
    const GLsizei st = 7 * sizeof(float);
    for (int i = 0; i < 3; ++i) glEnableVertexAttribArray((GLuint)i);
    glEnable(GL_STENCIL_TEST);
    std::vector<float> v;
    for (const Light2D& li : L.lights) {
        // 1) Sombras desta luz no stencil.
        glClear(GL_STENCIL_BUFFER_BIT);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glStencilFunc(GL_ALWAYS, 1, 0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        glDisable(GL_BLEND);
        v.clear();
        const float far = li.radius * 4 + 2000;
        for (const Rect& r : L.occluders) {
            if (r.right() < li.x - li.radius || r.x > li.x + li.radius || r.bottom() < li.y - li.radius || r.y > li.y + li.radius) continue;
            if (r.contains(li.x, li.y)) continue;   // luz dentro da parede: não faz sombra
            const float cx[4] = {r.x, r.right(), r.right(), r.x}, cy[4] = {r.y, r.y, r.bottom(), r.bottom()};
            const float nxv[4] = {0, 1, 0, -1}, nyv[4] = {-1, 0, 1, 0};   // normal de cada aresta (cima, direita, baixo, esquerda)
            for (int e = 0; e < 4; ++e) {
                float ax = cx[e], ay = cy[e], bx = cx[(e + 1) % 4], by = cy[(e + 1) % 4];
                float mx = (ax + bx) * 0.5f - li.x, my = (ay + by) * 0.5f - li.y;
                if (mx * nxv[e] + my * nyv[e] <= 0) continue;   // aresta virada para a luz: não projeta
                auto ext = [&](float px, float py, float& ox, float& oy) {
                    float dx = px - li.x, dy = py - li.y, l = std::sqrt(dx * dx + dy * dy);
                    if (l < 1e-3f) l = 1e-3f;
                    ox = px + dx / l * far;
                    oy = py + dy / l * far;
                };
                float a2x, a2y, b2x, b2y;
                ext(ax, ay, a2x, a2y);
                ext(bx, by, b2x, b2y);
                const float q[6][2] = {{ax, ay}, {bx, by}, {b2x, b2y}, {ax, ay}, {b2x, b2y}, {a2x, a2y}};
                for (auto& p : q) v.insert(v.end(), {nx(p[0]), ny(p[1]), 0, 0, 0, 0, 0});
            }
        }
        if (!v.empty()) {
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(v.size() * sizeof(float)), v.data(), GL_STREAM_DRAW);
            glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, st, nullptr);
            glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, st, (const void*)(2 * sizeof(float)));
            glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, st, (const void*)(4 * sizeof(float)));
            glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(v.size() / 7));
        }
        // 2) A luz, só onde o stencil ficou 0.
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glStencilFunc(GL_EQUAL, 0, 0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        float x0 = nx(li.x - li.radius), x1 = nx(li.x + li.radius), y0 = ny(li.y - li.radius), y1 = ny(li.y + li.radius);
        const float c[][4] = {{x0, y0, -1, -1}, {x1, y0, 1, -1}, {x1, y1, 1, 1}, {x0, y0, -1, -1}, {x1, y1, 1, 1}, {x0, y1, -1, 1}};
        v.clear();
        for (auto& k : c) v.insert(v.end(), {k[0], k[1], k[2], k[3], li.color.r, li.color.g, li.color.b});
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(v.size() * sizeof(float)), v.data(), GL_STREAM_DRAW);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, st, nullptr);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, st, (const void*)(2 * sizeof(float)));
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, st, (const void*)(4 * sizeof(float)));
        glDrawArrays(GL_TRIANGLES, 0, 6);
        passes_ += 2;
    }
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_BLEND);
    for (int i = 0; i < 3; ++i) glDisableVertexAttribArray((GLuint)i);
}

void GLPost::end(const PostFx& fx, const Lighting2D* lights, int w, int h) {
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    const bool light = lights && lights->enabled;
    const bool bloom = fx.bloom > 0.001f;
    // 1) Mapa de luz 2D (metade da resolução: luz é suave, não precisa de mais).
    const bool shadows = light && lights->shadows && !lights->occluders.empty();
    if (light && ensure(light_, w / 2, h / 2, false, shadows)) {
        glBindFramebuffer(GL_FRAMEBUFFER, light_.fbo);
        glViewport(0, 0, light_.w, light_.h);
        const Color& a = lights->ambient;
        glClearColor(a.r * 0.5f, a.g * 0.5f, a.b * 0.5f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        if (shadows) {
            drawShadowedLights(*lights, w, h);
        } else if (!lights->lights.empty()) {
            std::vector<float> v;
            v.reserve(lights->lights.size() * 6 * 7);
            for (const Light2D& L : lights->lights) {
                float x0 = (L.x - L.radius) / w * 2 - 1, x1 = (L.x + L.radius) / w * 2 - 1;
                float y0 = 1 - (L.y - L.radius) / h * 2, y1 = 1 - (L.y + L.radius) / h * 2;
                const float c[][4] = {{x0, y0, -1, -1}, {x1, y0, 1, -1}, {x1, y1, 1, 1},
                                      {x0, y0, -1, -1}, {x1, y1, 1, 1}, {x0, y1, -1, 1}};
                for (auto& k : c) v.insert(v.end(), {k[0], k[1], k[2], k[3], L.color.r, L.color.g, L.color.b});
            }
            glUseProgram(progLight_);
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE, GL_ONE);
            glBindBuffer(GL_ARRAY_BUFFER, lightVbo_);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(v.size() * sizeof(float)), v.data(), GL_STREAM_DRAW);
            const GLsizei st = 7 * sizeof(float);
            for (int i = 0; i < 3; ++i) glEnableVertexAttribArray((GLuint)i);
            glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, st, nullptr);
            glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, st, (const void*)(2 * sizeof(float)));
            glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, st, (const void*)(4 * sizeof(float)));
            glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(v.size() / 7));
            for (int i = 0; i < 3; ++i) glDisableVertexAttribArray((GLuint)i);
            glDisable(GL_BLEND);
            ++passes_;
        }
    }
    // 2) Brilho: limiar e desfoque em 1/4 da resolução.
    if (bloom && ensure(bloomA_, w / 4, h / 4, false) && ensure(bloomB_, w / 4, h / 4, false)) {
        glViewport(0, 0, bloomA_.w, bloomA_.h);
        glBindFramebuffer(GL_FRAMEBUFFER, bloomA_.fbo);
        glUseProgram(progBright_);
        setTex(progBright_, "u_scene", 0, scene_.tex);
        glUniform1f(glGetUniformLocation(progBright_, "u_th"), fx.bloomThreshold);
        drawFullscreen();
        glUseProgram(progBlur_);
        for (int pass = 0; pass < 2; ++pass) {
            glBindFramebuffer(GL_FRAMEBUFFER, bloomB_.fbo);
            setTex(progBlur_, "u_scene", 0, bloomA_.tex);
            glUniform2f(glGetUniformLocation(progBlur_, "u_dir"), 1.f / bloomA_.w, 0);
            drawFullscreen();
            glBindFramebuffer(GL_FRAMEBUFFER, bloomA_.fbo);
            setTex(progBlur_, "u_scene", 0, bloomB_.tex);
            glUniform2f(glGetUniformLocation(progBlur_, "u_dir"), 0, 1.f / bloomA_.h);
            drawFullscreen();
        }
    }
    // 3) Passada final (cor, luz, brilho...) e, se houver, o shader do usuário depois.
    GLuint user = fx.shaderCode.empty() ? 0 : userProgram(fx.shaderCode);
    if (fx.shaderCode.empty()) shaderError_.clear();
    bool toMid = user && ensure(mid_, w, h, false);
    glBindFramebuffer(GL_FRAMEBUFFER, toMid ? mid_.fbo : (GLuint)prevFbo_);
    glViewport(0, 0, w, h);
    glUseProgram(progUber_);
    setTex(progUber_, "u_scene", 0, scene_.tex);
    setTex(progUber_, "u_bloom", 1, bloom ? bloomA_.tex : 0);
    setTex(progUber_, "u_light", 2, light ? light_.tex : 0);
    auto U = [&](const char* n, float v) { glUniform1f(glGetUniformLocation(progUber_, n), v); };
    glUniform2f(glGetUniformLocation(progUber_, "u_res"), (float)w, (float)h);
    U("u_time", fx.time);
    U("u_bloomK", bloom ? fx.bloom : 0.f);
    U("u_vignette", fx.vignette);
    U("u_bright", fx.brightness);
    U("u_contrast", fx.contrast);
    U("u_sat", fx.saturation);
    U("u_pixel", fx.pixelate);
    U("u_crt", fx.crt);
    U("u_aberr", fx.aberration);
    U("u_gray", fx.grayscale);
    U("u_sepia", fx.sepia);
    U("u_wave", fx.wave);
    U("u_useLight", light ? 1.f : 0.f);
    U("u_rays", fx.godRays);
    glUniform2f(glGetUniformLocation(progUber_, "u_sun"), fx.sunX, fx.sunY);
    glUniform3f(glGetUniformLocation(progUber_, "u_sunCol"), fx.sunColor.r, fx.sunColor.g, fx.sunColor.b);
    glUniform3f(glGetUniformLocation(progUber_, "u_tint"), fx.tint.r, fx.tint.g, fx.tint.b);
    drawFullscreen();
    if (toMid) {
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo_);
        glUseProgram(user);
        setTex(user, "u_scene", 0, mid_.tex);
        glUniform2f(glGetUniformLocation(user, "u_res"), (float)w, (float)h);
        glUniform1f(glGetUniformLocation(user, "u_time"), fx.time);
        drawFullscreen();
    }
    for (int u = 2; u >= 0; --u) {
        glActiveTexture(GL_TEXTURE0 + u);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo_);
}

} // namespace mg
