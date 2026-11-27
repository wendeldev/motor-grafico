// gl_render_test.cpp - executa o GLRenderer (OpenGL ES 2.0, o mesmo do Android) num
// contexto EGL sem janela (Mesa/llvmpipe) e compara com o rasterizador por software.
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "game/Project.h"
#include "render/GLRenderer.h"
#include "render/Image.h"
#include "render/SceneRenderer.h"
#include "render/SoftRenderer.h"

using namespace mg;

int main(int argc, char** argv) {
    std::string out = argc > 1 ? argv[1] : "test-out";
    makeDirs(out);
    const int W = 960, H = 540;

    EGLDisplay dpy = EGL_NO_DISPLAY;
    auto getPlatformDisplay = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    if (getPlatformDisplay) dpy = getPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    if (dpy == EGL_NO_DISPLAY) dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (dpy == EGL_NO_DISPLAY || !eglInitialize(dpy, nullptr, nullptr)) {
        std::printf("[pulado] sem EGL disponível\n");
        return 0;
    }
    const EGLint cfgAttr[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
                              EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE};
    EGLConfig cfg;
    EGLint n = 0;
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLSurface surf = EGL_NO_SURFACE;
    if (eglChooseConfig(dpy, cfgAttr, &cfg, 1, &n) && n > 0) {
        const EGLint pb[] = {EGL_WIDTH, W, EGL_HEIGHT, H, EGL_NONE};
        surf = eglCreatePbufferSurface(dpy, cfg, pb);
    } else {
        const EGLint anyCfg[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_NONE};
        eglChooseConfig(dpy, anyCfg, &cfg, 1, &n);
    }
    const EGLint ctxAttr[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctxAttr);
    if (ctx == EGL_NO_CONTEXT || !eglMakeCurrent(dpy, surf, surf, ctx)) {
        std::printf("[FALHA] não criou contexto GLES2 (0x%x)\n", eglGetError());
        return 1;
    }
    // Sem pbuffer (surfaceless): desenha num framebuffer próprio.
    GLuint fbo = 0, rb = 0;
    if (surf == EGL_NO_SURFACE) {
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glGenRenderbuffers(1, &rb);
        glBindRenderbuffer(GL_RENDERBUFFER, rb);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA4, W, H);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb);
    }
    std::printf("GL_RENDERER = %s\n", (const char*)glGetString(GL_RENDERER));

    // Monta a fase de exemplo.
    std::string src = std::string(MG_SOURCE_DIR) + "/android/editor/src/main/assets/demo";
    std::string dir = out + "/gl_demo", err;
    makeDirs(dir + "/images");
    for (auto f : {"player.png", "slime.png", "coin.png", "tiles.png", "background.png", "hills.png", "iso.png"}) {
        std::string data;
        readTextFile(src + "/images/" + f, data);
        writeTextFile(dir + "/images/" + f, data);
    }
    if (!createDemoProject(dir, err)) { std::printf("[FALHA] %s\n", err.c_str()); return 1; }
    Json p;
    loadProject(dir, p, err);
    World w;
    w.init(p, dir, true, err);
    w.setViewport(W, H);
    w.loadScene(p["settings"].getStr("startScene"), err);
    for (int i = 0; i < 30; ++i) w.step(1.f / 60);

    DrawList dl;
    RenderOptions opt;
    buildSceneDrawList(w, w.camera, W, H, opt, dl);

    GLRenderer gl;
    if (!gl.init(err)) { std::printf("[FALHA] shader: %s\n", err.c_str()); return 1; }
    gl.render(dl, W, H);
    glFinish();
    std::vector<uint8_t> px((size_t)W * H * 4);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    // glReadPixels começa embaixo: inverte para comparar.
    std::vector<uint8_t> flipped(px.size());
    for (int y = 0; y < H; ++y)
        std::copy(px.begin() + (size_t)(H - 1 - y) * W * 4, px.begin() + (size_t)(H - y) * W * 4, flipped.begin() + (size_t)y * W * 4);
    for (size_t i = 3; i < flipped.size(); i += 4) flipped[i] = 255;
    writePng(out + "/screenshot_gles2.png", W, H, flipped.data());

    SoftRenderer sr;
    std::vector<uint8_t> ref;
    sr.render(dl, W, H, ref);
    double diff = 0;
    size_t bad = 0;
    for (size_t i = 0; i < ref.size(); i += 4) {
        int d = std::abs(ref[i] - flipped[i]) + std::abs(ref[i + 1] - flipped[i + 1]) + std::abs(ref[i + 2] - flipped[i + 2]);
        diff += d;
        if (d > 60) ++bad;
    }
    double mean = diff / (W * H);
    double badPct = 100.0 * bad / (W * H);
    std::printf("diferença média GLES2 x software: %.2f; pixels muito diferentes: %.2f%%\n", mean, badPct);
    std::printf("quads: %d, chamadas de desenho: %d, páginas de atlas: %d, texturas na cena: %zu\n",
                gl.quads(), gl.drawCalls(), gl.atlasPages(), dl.textures.size());
    // Com o atlas, a fase inteira (6 imagens) deve sair em poucas chamadas de desenho.
    bool ok = glGetError() == GL_NO_ERROR && mean < 4.0 && badPct < 1.0 && gl.drawCalls() <= 2 && gl.atlasPages() == 1;
    std::printf("%s Renderer OpenGL ES 2.0\n", ok ? "[ok]   " : "[FALHA]");
    eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglTerminate(dpy);
    return ok ? 0 : 1;
}
