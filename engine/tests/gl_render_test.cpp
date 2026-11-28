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
#include "editor/Editor.h"
#include "render/GLRenderer.h"
#include "render/Scene3D.h"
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
                              EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
                              EGL_DEPTH_SIZE, 16, EGL_NONE};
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
        GLuint db = 0;
        glGenRenderbuffers(1, &db);
        glBindRenderbuffer(GL_RENDERBUFFER, db);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, W, H);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, db);
    }
    std::printf("GL_RENDERER = %s\n", (const char*)glGetString(GL_RENDERER));

    // Monta a fase de exemplo.
    std::string src = std::string(MG_SOURCE_DIR) + "/android/editor/src/main/assets/demo";
    std::string dir = out + "/gl_demo", err;
    makeDirs(dir + "/images");
    for (auto f : {"player.png", "slime.png", "coin.png", "tiles.png", "background.png", "hills.png", "iso.png", "blocos3d.png"}) {
        std::string data;
        readTextFile(src + "/images/" + f, data);
        writeTextFile(dir + "/images/" + f, data);
    }
    makeDirs(dir + "/models");
    for (auto f : {"arvore.glb", "bau.glb", "pedra.obj", "pedra.mtl", "boneco.glb", "moeda3d.glb"}) {
        std::string data;
        readTextFile(src + "/models/" + f, data);
        writeTextFile(dir + "/models/" + f, data);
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

    // ------------------------------------------------------------ 3D (etapa 6)
    auto readback = [&](std::vector<uint8_t>& out) {
        glFinish();
        std::vector<uint8_t> raw((size_t)W * H * 4);
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, raw.data());
        out.resize(raw.size());
        for (int y = 0; y < H; ++y)
            std::copy(raw.begin() + (size_t)(H - 1 - y) * W * 4, raw.begin() + (size_t)(H - y) * W * 4, out.begin() + (size_t)y * W * 4);
        for (size_t i = 3; i < out.size(); i += 4) out[i] = 255;
    };
    // Fase 4 do exemplo, como no modo Jogar.
    {
        Editor ed;
        ed.setViewport(W, H, 1);
        std::string e2;
        bool ok3 = ed.openProject(dir, e2);
        Json c = Json::object();
        c["cmd"] = "setScene";
        c["scene"] = ed.project().get("scenes")[3].getStr("id");
        ed.command(c);
        ok3 = ok3 && ed.startPlay("", e2) && ed.wants3D();
        for (int i = 0; i < 10; ++i) ed.play()->update(1.f / 60);
        DrawList3D d3;
        ed.buildDrawList3D(d3);
        gl.render3D(d3, W, H);
        std::vector<uint8_t> img;
        readback(img);
        writePng(out + "/screenshot_3d.png", W, H, img.data());
        // Muitos pixels diferentes da cor do céu (a fase aparece).
        size_t drawn = 0;
        for (size_t i = 0; i < img.size(); i += 4)
            if (std::abs(img[i] - 0x8e) + std::abs(img[i + 1] - 0xc9) + std::abs(img[i + 2] - 0xf0) > 30) ++drawn;
        double pct = 100.0 * drawn / (W * H);
        std::printf("3D: %zu triângulos, %d chamadas de desenho, %.0f%% da tela com a fase\n", d3.triangles(), gl.drawCalls(), pct);
        ok3 = ok3 && glGetError() == GL_NO_ERROR && pct > 50 && d3.triangles() > 500;
        std::printf("%s Fase 3D do exemplo\n", ok3 ? "[ok]   " : "[FALHA]");
        ok = ok && ok3;
    }
    // Profundidade: muro entre a câmera e o objeto o esconde.
    {
        bool okd = true;
        for (int behind = 1; behind >= 0; --behind) {
            Json p = newProject("profundidade");
            Json& sc = p["scenes"][0];
            sc["cols"] = 7; sc["rows"] = 7; sc["projection"] = "3d";
            sc["bgColor"] = "#000000";
            normalizeProject(p);
            Json& wall = sc["layers"][1];
            wall["solid"] = true;
            wall["height3d"] = 2.0;
            for (int c = 1; c <= 5; ++c) wall["tiles"][(size_t)(3 * 7 + c)] = 0;   // muro na linha 3
            std::string t = addPresetType(p, "decoration", "Alvo", "", 0);
            (*findById(p["objectTypes"], t))["w"] = 24;
            (*findById(p["objectTypes"], t))["h"] = 40;
            Json in = Json::object();
            in["uid"] = 1; in["type"] = t; in["layer"] = sc["layers"][2].getStr("id");
            in["x"] = 3.5 * 32; in["y"] = (behind ? 1.5 : 5.5) * 32;   // ao norte (atrás) ou ao sul (na frente)
            sc["instances"].push(in);
            normalizeProject(p);
            World w3;
            std::string e3;
            w3.init(p, "", true, e3);
            w3.loadScene(sc.getStr("id"), e3);
            // Câmera ao sul, baixa, olhando para o norte.
            View3D v = makeView3D(World::to3D(3.5f * 32, 3.5f * 32, 20), 0, 12, 300, 60, W, H);
            DrawList3D d3;
            buildScene3D(w3, v, d3);
            gl.render3D(d3, W, H);
            std::vector<uint8_t> img;
            readback(img);
            float clip[4];
            v.viewProj.transform(World::to3D(3.5f * 32, (behind ? 1.5f : 5.5f) * 32, 20), clip);
            int sx = (int)((clip[0] / clip[3] * 0.5f + 0.5f) * W), sy = (int)((0.5f - clip[1] / clip[3] * 0.5f) * H);
            const uint8_t* px = &img[((size_t)sy * W + sx) * 4];
            bool orange = px[0] > 200 && px[1] > 120 && px[1] < 180 && px[2] < 110;   // cor do objeto sem sprite
            std::printf("objeto %s do muro: pixel (%d,%d) = %d,%d,%d -> %s\n", behind ? "atrás" : "na frente", sx, sy,
                        px[0], px[1], px[2], orange ? "objeto" : "muro");
            okd = okd && (behind ? !orange : orange);
        }
        std::printf("%s Teste de profundidade 3D\n", okd ? "[ok]   " : "[FALHA]");
        ok = ok && okd;
    }
    eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglTerminate(dpy);
    return ok ? 0 : 1;
}
