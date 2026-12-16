// gl_render_test.cpp - executa o GLRenderer (OpenGL ES 2.0, o mesmo do Android) num
// contexto EGL sem janela (Mesa/llvmpipe) e compara com o rasterizador por software.
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>

#include <chrono>
#include <thread>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "api/EngineApi.h"
#include "game/Catalog.h"
#include "game/Project.h"
#include "editor/Editor.h"
#include "render/AssetLoader.h"
#include "render/GLRenderer.h"
#include "render/Model3D.h"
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

    // Retângulo girado (animação "girar"): GLES2 igual ao desenho por software.
    {
        DrawList rq;
        rq.clear = Color(0, 0, 0, 1);
        rq.rect(200, 150, 160, 100, Color(1, 0.5f, 0.2f, 1));
        rq.quads.back().rot = 0.6f;
        gl.render(rq, W, H);
        glFinish();
        std::vector<uint8_t> raw((size_t)W * H * 4), gpx((size_t)W * H * 4), sref;
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, raw.data());
        for (int y = 0; y < H; ++y)
            std::copy(raw.begin() + (size_t)(H - 1 - y) * W * 4, raw.begin() + (size_t)(H - y) * W * 4, gpx.begin() + (size_t)y * W * 4);
        sr.render(rq, W, H, sref);
        size_t rb = 0, lit = 0;
        for (size_t i = 0; i < sref.size(); i += 4) {
            if (std::abs(sref[i] - gpx[i]) > 60) ++rb;
            if (gpx[i] > 200) ++lit;
        }
        bool okr = rb < 400 && lit > 14000 && lit < 18000;   // 160x100 = 16000 pixels, só a borda difere
        std::printf("%s Retângulo girado (GLES2 x software: %zu pixels diferentes, %zu acesos)\n", okr ? "[ok]   " : "[FALHA]", rb, lit);
        ok = ok && okr;
    }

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
    // Iluminação: sombra real do sol e luz pontual.
    {
        // Monta uma fase 9x9 com chão, um pilar alto no centro e (opcional) uma luz.
        auto scene = [&](bool shadows, double sunIntensity, double ambient, bool withLight, std::vector<uint8_t>& img,
                         View3D& v) {
            Json p = newProject("luz");
            Json& sc = p["scenes"][0];
            sc["cols"] = 9; sc["rows"] = 9; sc["projection"] = "3d";
            normalizeProject(p);
            Json& L = sc["lighting"];
            L["sunYaw"] = 90.0; L["sunPitch"] = 35.0;   // sol a leste: sombra cai para oeste
            L["sunIntensity"] = sunIntensity; L["ambient"] = ambient; L["shadows"] = shadows; L["sky"] = false;
            // Camada 1 = chão plano; nova camada com um pilar de 3 tiles no centro.
            Json floor = sc["layers"][1];
            floor["solid"] = false;
            floor["height3d"] = 0.0;
            for (int i = 0; i < 81; ++i) floor["tiles"][(size_t)i] = 0;
            Json pillar = floor;
            pillar["id"] = "pilar";
            pillar["solid"] = true;
            pillar["height3d"] = 3.0;
            for (int i = 0; i < 81; ++i) pillar["tiles"][(size_t)i] = -1;
            pillar["tiles"][(size_t)(4 * 9 + 4)] = 0;
            Json layers = Json::array();
            layers.push(sc["layers"][0]);
            layers.push(floor);
            layers.push(pillar);
            layers.push(sc["layers"][2]);
            sc["layers"] = layers;
            if (withLight) {
                std::string t = addPresetType(p, "decoration", "Lampião", "", 0);
                Json& ty = *findById(p["objectTypes"], t);
                Json b = Json::object();
                b["type"] = "light"; b["radius"] = 3.0; b["intensity"] = 1.5; b["color"] = "#ffffff";
                applyCatalogDefaults("behaviors", b);
                ty["behaviors"].push(b);
                Json in = Json::object();
                in["uid"] = 1; in["type"] = t; in["layer"] = sc["layers"][3].getStr("id");
                in["x"] = 2.5 * 32; in["y"] = 6.5 * 32;
                sc["instances"].push(in);
            }
            normalizeProject(p);
            World w;
            std::string e;
            w.init(p, "", true, e);
            w.loadScene(sc.getStr("id"), e);
            v = makeView3D(World::to3D(4.5f * 32, 4.5f * 32, 0), 0, 70, 420, 50, W, H);
            DrawList3D d;
            buildScene3D(w, v, d);
            gl.render3D(d, W, H);
            readback(img);
        };
        auto lum = [&](const std::vector<uint8_t>& img, const View3D& v, float tx, float ty) {
            float clip[4];
            v.viewProj.transform(World::to3D(tx * 32, ty * 32, 0), clip);
            int sx = (int)((clip[0] / clip[3] * 0.5f + 0.5f) * W), sy = (int)((0.5f - clip[1] / clip[3] * 0.5f) * H);
            const uint8_t* px = &img[((size_t)sy * W + sx) * 4];
            return (px[0] + px[1] + px[2]) / 3.f;
        };
        std::vector<uint8_t> img;
        View3D v;
        scene(true, 0.8, 0.35, false, img, v);
        float west = lum(img, v, 2.8f, 4.5f), east = lum(img, v, 6.2f, 4.5f);
        scene(false, 0.8, 0.35, false, img, v);
        float westNo = lum(img, v, 2.8f, 4.5f), eastNo = lum(img, v, 6.2f, 4.5f);
        bool oks = west < east * 0.8f && std::fabs(westNo - eastNo) < 6.f;
        std::printf("sombra do pilar: oeste %.0f x leste %.0f (sem sombras: %.0f x %.0f)\n", west, east, westNo, eastNo);
        std::printf("%s Sombra real do sol\n", oks ? "[ok]   " : "[FALHA]");
        scene(false, 0.0, 0.15, true, img, v);
        float near = lum(img, v, 2.5f, 6.0f), far = lum(img, v, 7.0f, 1.5f);
        bool okl = near > far + 30.f;
        std::printf("luz pontual: perto %.0f x longe %.0f\n", near, far);
        std::printf("%s Luz pontual\n", okl ? "[ok]   " : "[FALHA]");
        ok = ok && oks && okl;
    }
    // Céu em degradê e neblina.
    {
        auto scene = [&](bool sky, double fogStart, double fogEnd, float pitch, std::vector<uint8_t>& img, View3D& v) {
            Json p = newProject("ceu");
            Json& sc = p["scenes"][0];
            sc["cols"] = 40; sc["rows"] = 40; sc["projection"] = "3d";
            sc["bgColor"] = "#000000";
            normalizeProject(p);
            Json& L = sc["lighting"];
            L["sky"] = sky; L["skyTop"] = "#2040c0"; L["skyHorizon"] = "#f0e0a0";
            L["fogStart"] = fogStart; L["fogEnd"] = fogEnd; L["shadows"] = false;
            Json& floor = sc["layers"][1];
            floor["solid"] = false;
            floor["height3d"] = 0.0;
            for (int i = 0; i < 1600; ++i) floor["tiles"][(size_t)i] = 0;
            World w;
            std::string e;
            w.init(p, "", true, e);
            w.loadScene(sc.getStr("id"), e);
            // Câmera ao sul do mapa, baixa, olhando para o norte: o horizonte aparece.
            v = makeView3D(World::to3D(20 * 32, 36 * 32, 0), 0, pitch, 160, 60, W, H);
            DrawList3D d;
            buildScene3D(w, v, d);
            gl.render3D(d, W, H);
            readback(img);
            return d.lighting.horizonY;
        };
        auto px = [&](const std::vector<uint8_t>& img, int x, int y) { return &img[((size_t)y * W + x) * 4]; };
        auto near = [](const uint8_t* p, int r, int g, int b, int tol) {
            return std::abs(p[0] - r) <= tol && std::abs(p[1] - g) <= tol && std::abs(p[2] - b) <= tol;
        };
        std::vector<uint8_t> img;
        View3D v;
        float hy = scene(true, 0, 0, 12, img, v);
        const uint8_t* top = px(img, W / 2, 2);
        bool okSky = hy > 0.1f && hy < 0.9f && near(top, 0x20, 0x40, 0xc0, 40) &&
                     px(img, W / 2, (int)(hy * H) - 30)[2] < top[2];   // perto do horizonte fica mais claro/amarelado
        std::printf("céu: horizonte em %.0f%% da altura; topo %d,%d,%d\n", hy * 100, top[0], top[1], top[2]);
        float hySteep = scene(true, 0, 0, 89, img, v);
        okSky = okSky && hySteep < 0;                                  // olhando para baixo: sem céu
        scene(false, 0, 0, 12, img, v);
        okSky = okSky && near(px(img, W / 2, 2), 0, 0, 0, 2);          // sem céu: cor de fundo
        std::printf("%s Céu em degradê\n", okSky ? "[ok]   " : "[FALHA]");
        // Neblina: o chão distante (pouco abaixo do horizonte) fica com a cor do horizonte.
        hy = scene(true, 0, 0, 12, img, v);
        float fx, fy, fd;
        v.toScreen(World::to3D(20 * 32, 20 * 32, 0), fx, fy, fd);   // chão 16 tiles ao norte do alvo
        int yFar = (int)fy, yNear = H - 10;
        uint8_t farNo[3], nearNo[3];
        for (int k = 0; k < 3; ++k) { farNo[k] = px(img, W / 2, yFar)[k]; nearNo[k] = px(img, W / 2, yNear)[k]; }
        scene(true, 4, 14, 12, img, v);
        const uint8_t* farFog = px(img, W / 2, yFar);
        const uint8_t* nearFog = px(img, W / 2, yNear);
        bool okFog = near(farFog, 0xf0, 0xe0, 0xa0, 25) && !near(farNo, 0xf0, 0xe0, 0xa0, 25) &&
                     near(nearFog, nearNo[0], nearNo[1], nearNo[2], 6);
        std::printf("neblina: longe %d,%d,%d (sem: %d,%d,%d); perto %d,%d,%d (sem: %d,%d,%d)\n", farFog[0], farFog[1], farFog[2],
                    farNo[0], farNo[1], farNo[2], nearFog[0], nearFog[1], nearFog[2], nearNo[0], nearNo[1], nearNo[2]);
        std::printf("%s Neblina\n", okFog ? "[ok]   " : "[FALHA]");
        ok = ok && okSky && okFog;
    }
    // Materiais PBR: brilho (rugosidade), metal, mapa de normais e emissivo, num chão montado à mão.
    {
        // Mapa de normais constante: normal inclinada para +X (leste) no espaço tangente.
        std::vector<uint8_t> nmap(16 * 16 * 4);
        for (size_t i = 0; i < nmap.size(); i += 4) { nmap[i] = 218; nmap[i + 1] = 128; nmap[i + 2] = 218; nmap[i + 3] = 255; }
        std::string nmPath = out + "/normal_leste.png";
        writePng(nmPath, 16, 16, nmap.data());
        View3D v = makeView3D(Vec3(0, 0, 0), 0, 45, 300, 60, W, H);
        auto floor = [&](const Material3D& mat, Vec3 sun, Color sunColor, Color ambient, std::vector<uint8_t>& img) {
            DrawList3D d;
            d.clear = Color(0, 0, 0, 1);
            d.viewProj = v.viewProj;
            d.lighting.sunDir = sun.normalized();
            d.lighting.sun = sunColor;
            d.lighting.ambient = ambient;
            d.lighting.shadows = false;
            d.lighting.sky = false;
            d.lighting.eye = v.eye;
            Material3D m = mat;
            if (m.normalTex == -2) m.normalTex = d.texture(nmPath);
            Batch3D& b = d.batch(-1, false, true, &m);
            float R = 400;
            Vertex3D a{-R, -R, 0, 0, 1, 0.8f, 0.3f, 0.2f, 1}, bb{R, -R, 0, 1, 1, 0.8f, 0.3f, 0.2f, 1},
                     c{R, R, 0, 1, 0, 0.8f, 0.3f, 0.2f, 1}, e{-R, R, 0, 0, 0, 0.8f, 0.3f, 0.2f, 1};
            for (Vertex3D* p : {&a, &bb, &c, &e}) { p->tx = 1; p->ty = 0; p->tz = 0; p->tw = 1; }
            b.verts = {a, bb, c, a, c, e};
            gl.render3D(d, W, H);
            readback(img);
        };
        auto lumAt = [&](const std::vector<uint8_t>& img, int x, int y) {
            const uint8_t* p = &img[((size_t)y * W + x) * 4];
            return (p[0] + p[1] + p[2]) / 3.f;
        };
        // Sol no ângulo de espelho da câmera para o centro: reflexo forte se liso, fraco se áspero.
        Vec3 toEye = (v.eye - Vec3(0, 0, 0)).normalized();
        Vec3 mirror(-toEye.x, -toEye.y, toEye.z);
        std::vector<uint8_t> img;
        Material3D smooth; smooth.pbr = true; smooth.metallic = 0; smooth.roughness = 0.15f;
        Material3D rough = smooth; rough.roughness = 1.f;
        floor(smooth, mirror, Color(1, 1, 1, 1), Color(0.2f, 0.2f, 0.2f, 1), img);
        float hiSmooth = lumAt(img, W / 2, H / 2);
        floor(rough, mirror, Color(1, 1, 1, 1), Color(0.2f, 0.2f, 0.2f, 1), img);
        float hiRough = lumAt(img, W / 2, H / 2);
        // Metal: sem difusa; longe do reflexo fica mais escuro que o não metálico.
        Material3D metal = rough; metal.metallic = 1;
        Vec3 side(0.9f, 0, 0.45f);
        floor(rough, side, Color(1, 1, 1, 1), Color(0.1f, 0.1f, 0.1f, 1), img);
        float diel = lumAt(img, W / 2, H / 2);
        floor(metal, side, Color(1, 1, 1, 1), Color(0.1f, 0.1f, 0.1f, 1), img);
        float met = lumAt(img, W / 2, H / 2);
        bool okSpec = hiSmooth > hiRough + 40 && met < diel * 0.7f;
        std::printf("PBR: reflexo liso %.0f x áspero %.0f; metal %.0f x não metal %.0f\n", hiSmooth, hiRough, met, diel);
        std::printf("%s Material PBR (rugosidade e metal)\n", okSpec ? "[ok]   " : "[FALHA]");
        // Mapa de normais: com sol baixo a leste, o chão com normais inclinadas para leste fica mais claro.
        Material3D flat; flat.pbr = true; flat.metallic = 0; flat.roughness = 1;
        Material3D bumped = flat; bumped.normalTex = -2;
        Vec3 lowEast(1, 0, 0.35f);
        floor(flat, lowEast, Color(1, 1, 1, 1), Color(0.05f, 0.05f, 0.05f, 1), img);
        float lf = lumAt(img, W / 2, H / 2);
        floor(bumped, lowEast, Color(1, 1, 1, 1), Color(0.05f, 0.05f, 0.05f, 1), img);
        float lb = lumAt(img, W / 2, H / 2);
        // Emissivo: brilha sem luz nenhuma.
        Material3D glow = flat; glow.emissive = Color(0, 0.9f, 0, 1);
        floor(glow, lowEast, Color(0, 0, 0, 1), Color(0, 0, 0, 1), img);
        const uint8_t* gp = &img[((size_t)(H / 2) * W + W / 2) * 4];
        bool okNm = lb > lf * 1.4f && gp[1] > 200 && gp[0] < 30;
        std::printf("mapa de normais: %.0f x plano %.0f; emissivo %d,%d,%d\n", lb, lf, gp[0], gp[1], gp[2]);
        std::printf("%s Mapa de normais e emissivo\n", okNm ? "[ok]   " : "[FALHA]");
        ok = ok && okSpec && okNm;
    }
    // Sombra real de sprite em pé e mais de 8 luzes.
    {
        auto world = [&](bool shadows, int lights, std::vector<uint8_t>& img, View3D& v, DrawList3D& d) {
            Json p = newProject("sprites");
            Json& sc = p["scenes"][0];
            sc["cols"] = 30; sc["rows"] = 9; sc["projection"] = "3d";
            normalizeProject(p);
            Json& L = sc["lighting"];
            L["sunYaw"] = 90.0; L["sunPitch"] = 30.0; L["shadows"] = shadows; L["sky"] = false;
            if (lights > 0) { L["sunIntensity"] = 0.0; L["ambient"] = 0.05; }
            Json& fl = sc["layers"][1];
            fl["solid"] = false; fl["height3d"] = 0.0;
            for (int i = 0; i < 30 * 9; ++i) fl["tiles"][(size_t)i] = 0;
            std::string t = addPresetType(p, "decoration", "Placa", "", 0);
            (*findById(p["objectTypes"], t))["w"] = 40;
            (*findById(p["objectTypes"], t))["h"] = 64;
            std::string lamp = addPresetType(p, "decoration", "Tocha", "", 0);
            Json& lt = *findById(p["objectTypes"], lamp);
            lt["w"] = 2; lt["h"] = 2;
            Json b = Json::object();
            b["type"] = "light"; b["radius"] = 1.2; b["intensity"] = 2.0; b["color"] = "#ffffff";
            applyCatalogDefaults("behaviors", b);
            lt["behaviors"].push(b);
            std::string ol = sc["layers"][2].getStr("id");
            int uid = 1;
            auto put = [&](const std::string& type, double x, double y) {
                Json in = Json::object();
                in["uid"] = uid++; in["type"] = type; in["layer"] = ol; in["x"] = x; in["y"] = y;
                sc["instances"].push(in);
            };
            if (lights == 0) put(t, 15.5 * 32, 4.5 * 32);
            for (int i = 0; i < lights; ++i) put(lamp, (2.5 + i * 2.2) * 32, 4.5 * 32);
            normalizeProject(p);
            World w;
            std::string e;
            w.init(p, "", true, e);
            w.loadScene(sc.getStr("id"), e);
            v = makeView3D(World::to3D(15 * 32, 4.5f * 32, 0), 0, 70, lights ? 700 : 380, 60, W, H);
            d = DrawList3D();
            buildScene3D(w, v, d);
            gl.render3D(d, W, H);
            readback(img);
        };
        auto lum = [&](const std::vector<uint8_t>& img, const View3D& v, float tx, float ty) {
            float sx, sy, dd;
            v.toScreen(World::to3D(tx * 32, ty * 32, 0), sx, sy, dd);
            const uint8_t* px = &img[((size_t)sy * W + (size_t)sx) * 4];
            return (px[0] + px[1] + px[2]) / 3.f;
        };
        std::vector<uint8_t> img;
        View3D v;
        DrawList3D d;
        auto at = [&](const std::vector<uint8_t>& img, const View3D& v, float tx, float ty, float z) {
            float sx, sy, dd;
            v.toScreen(World::to3D(tx * 32, ty * 32, z), sx, sy, dd);
            const uint8_t* px = &img[((size_t)sy * W + (size_t)sx) * 4];
            return (px[0] + px[1] + px[2]) / 3.f;
        };
        world(false, 0, img, v, d);
        float sprOffL = at(img, v, 15.5f - 0.4f, 4.5f, 40), sprOffR = at(img, v, 15.5f + 0.4f, 4.5f, 40);
        world(true, 0, img, v, d);
        // A placa não fica sombreada pela própria silhueta (as duas metades iguais às sem sombras).
        float sprL = at(img, v, 15.5f - 0.4f, 4.5f, 40), sprR = at(img, v, 15.5f + 0.4f, 4.5f, 40);
        bool noSelf = std::fabs(sprL - sprOffL) < 8 && std::fabs(sprR - sprOffR) < 8;
        std::printf("placa: esquerda %.0f/%.0f, direita %.0f/%.0f (com/sem sombras)\n", sprL, sprOffL, sprR, sprOffR);
        // Sol a leste e baixo: a sombra da placa (64 px de altura) cai no chão a oeste.
        float shade = lum(img, v, 15.5f - 2.5f, 4.5f), open = lum(img, v, 15.5f + 3.f, 4.5f);
        bool hasSilhouette = false;
        for (auto& b : d.batches) hasSilhouette = hasSilhouette || (b.shadowOnly && !b.verts.empty());
        world(false, 0, img, v, d);
        float shadeOff = lum(img, v, 15.5f - 2.5f, 4.5f);
        bool okSpr = noSelf && hasSilhouette && shade < open * 0.75f && shadeOff > open * 0.9f;
        std::printf("sombra da placa: %.0f x aberto %.0f (sem sombras: %.0f)\n", shade, open, shadeOff);
        std::printf("%s Sombra real de sprite em pé\n", okSpr ? "[ok]   " : "[FALHA]");
        // 12 tochas numa fileira: todas acendem o chão embaixo delas (antes, só 8 por cena).
        world(false, 12, img, v, d);
        int lit = 0;
        float minL = 1e9f, gap = lum(img, v, 2.5f + 1.1f, 7.5f);
        for (int i = 0; i < 12; ++i) {
            float l = lum(img, v, 2.5f + i * 2.2f, 4.5f + 0.3f);
            minL = std::min(minL, l);
            lit += l > 60;
        }
        size_t maxPerBatch = 0;
        for (auto& b : d.batches) maxPerBatch = std::max(maxPerBatch, b.lights.size());
        bool okMany = d.lighting.lights.size() == 12 && lit == 12 && maxPerBatch <= 8 && gap < 30;
        std::printf("12 luzes: %d acesas (mais fraca %.0f, longe %.0f); até %zu luzes por lote, %zu lotes\n", lit, minL, gap,
                    maxPerBatch, d.batches.size());
        std::printf("%s Mais de 8 luzes pontuais\n", okMany ? "[ok]   " : "[FALHA]");
        ok = ok && okSpr && okMany;
    }
    // Sombras de luz pontual: lampião no centro, pilares a leste, oeste, norte e sul.
    {
        auto scene = [&](bool pointShadows, std::vector<uint8_t>& img, View3D& v, DrawList3D& d) {
            Json p = newProject("tochas");
            Json& sc = p["scenes"][0];
            sc["cols"] = 15; sc["rows"] = 15; sc["projection"] = "3d";
            normalizeProject(p);
            Json& L = sc["lighting"];
            L["sunIntensity"] = 0.0; L["ambient"] = 0.04; L["shadows"] = false; L["sky"] = false;
            L["pointShadows"] = pointShadows;
            Json floor = sc["layers"][1];
            floor["solid"] = false; floor["height3d"] = 0.0;
            for (int i = 0; i < 225; ++i) floor["tiles"][(size_t)i] = 0;
            Json pillars = floor;
            pillars["id"] = "pilares"; pillars["solid"] = true; pillars["height3d"] = 3.0;
            for (int i = 0; i < 225; ++i) pillars["tiles"][(size_t)i] = -1;
            for (auto cr : {std::make_pair(9, 7), std::make_pair(5, 7), std::make_pair(7, 5), std::make_pair(7, 9)})
                pillars["tiles"][(size_t)(cr.second * 15 + cr.first)] = 0;
            Json layers = Json::array();
            layers.push(sc["layers"][0]); layers.push(floor); layers.push(pillars); layers.push(sc["layers"][2]);
            sc["layers"] = layers;
            std::string lamp = addPresetType(p, "decoration", "Lampião", "", 0);
            Json& lt = *findById(p["objectTypes"], lamp);
            lt["w"] = 2; lt["h"] = 2;
            Json b = Json::object();
            b["type"] = "light"; b["radius"] = 7.0; b["intensity"] = 2.0; b["color"] = "#ffffff";
            applyCatalogDefaults("behaviors", b);
            lt["behaviors"].push(b);
            Json in = Json::object();
            in["uid"] = 1; in["type"] = lamp; in["layer"] = sc["layers"][3].getStr("id"); in["x"] = 7.5 * 32; in["y"] = 7.5 * 32;
            sc["instances"].push(in);
            normalizeProject(p);
            World w;
            std::string e;
            w.init(p, "", true, e);
            w.loadScene(sc.getStr("id"), e);
            // Câmera quase de cima para ver o chão atrás de todos os pilares.
            v = makeView3D(World::to3D(7.5f * 32, 7.5f * 32, 0), 0, 80, 520, 60, W, H);
            d = DrawList3D();
            buildScene3D(w, v, d);
            gl.render3D(d, W, H);
            readback(img);
        };
        auto lum = [&](const std::vector<uint8_t>& img, const View3D& v, float tx, float ty) {
            float sx, sy, dd;
            v.toScreen(World::to3D(tx * 32, ty * 32, 0), sx, sy, dd);
            const uint8_t* px = &img[((size_t)sy * W + (size_t)sx) * 4];
            return (px[0] + px[1] + px[2]) / 3.f;
        };
        std::vector<uint8_t> img;
        View3D v;
        DrawList3D d;
        scene(true, img, v, d);
        writePng(out + "/screenshot_tochas.png", W, H, img.data());
        // Atrás de cada pilar (vista do lampião) x a mesma distância na diagonal (sem pilar).
        float behind[4] = {lum(img, v, 11.f, 7.5f), lum(img, v, 4.f, 7.5f), lum(img, v, 7.5f, 4.f), lum(img, v, 7.5f, 11.f)};
        float open[4] = {lum(img, v, 10.f, 10.f), lum(img, v, 5.f, 5.f), lum(img, v, 10.f, 5.f), lum(img, v, 5.f, 10.f)};
        bool okc = d.lighting.shadowLights.size() == 1;
        for (int i = 0; i < 4; ++i) okc = okc && behind[i] < open[i] * 0.5f;
        std::printf("sombras do lampião: atrás L %.0f O %.0f N %.0f S %.0f; livre %.0f %.0f %.0f %.0f\n", behind[0], behind[1],
                    behind[2], behind[3], open[0], open[1], open[2], open[3]);
        float nearLamp = lum(img, v, 7.5f, 6.6f);
        scene(false, img, v, d);
        float behindOff = lum(img, v, 11.f, 7.5f);
        okc = okc && behindOff > behind[0] * 2.f && d.lighting.shadowLights.empty() && nearLamp > 80;
        std::printf("sem sombras de luzes: atrás do pilar leste %.0f; perto do lampião %.0f\n", behindOff, nearLamp);
        std::printf("%s Sombras de luzes pontuais\n", okc ? "[ok]   " : "[FALHA]");
        ok = ok && okc;
    }
    // Reflexos com mapa de ambiente: chão de metal liso e um muro vermelho ao norte.
    {
        View3D v = makeView3D(Vec3(0, 0, 0), 0, 30, 400, 60, W, H);
        auto scene = [&](bool reflections, float rough, std::vector<uint8_t>& img) {
            DrawList3D d;
            d.clear = Color(0, 0, 0, 1);
            d.viewProj = v.viewProj;
            Lighting3D& L = d.lighting;
            L.sunDir = Vec3(0, 0, 1);
            L.sun = Color(0, 0, 0, 1);
            L.ambient = Color(1, 1, 1, 1);
            L.shadows = false;
            L.sky = true;
            L.skyTop = Color(0.1f, 0.2f, 0.9f, 1);
            L.skyHorizon = Color(0.3f, 0.5f, 0.9f, 1);
            L.eye = v.eye;
            L.reflections = reflections;
            L.probe = Vec3(0, 0, 48);
            Material3D metal;
            metal.pbr = true; metal.metallic = 1; metal.roughness = rough;
            Batch3D& fb = d.batch(-1, false, true, &metal);
            float R = 400;
            Vertex3D a{-R, -R, 0, 0, 1, 1, 1, 1, 1}, b{R, -R, 0, 1, 1, 1, 1, 1, 1}, c{R, R, 0, 1, 0, 1, 1, 1, 1}, e{-R, R, 0, 0, 0, 1, 1, 1, 1};
            fb.verts = {a, b, c, a, c, e};
            // Muro vermelho (material simples) ao norte, alto e largo.
            d.quad(-1, false, Vec3(-2000, 500, 0), Vec3(2000, 500, 0), Vec3(2000, 500, 1500), Vec3(-2000, 500, 1500), 0, 0, 1, 1,
                   Color(0.9f, 0.1f, 0.1f, 1), Vec3(0, -1, 0));
            gl.render3D(d, W, H);
            readback(img);
        };
        std::vector<uint8_t> img;
        scene(true, 0.05f, img);
        writePng(out + "/screenshot_reflexo.png", W, H, img.data());
        float sx, sy, dd;
        v.toScreen(Vec3(0, 0, 0), sx, sy, dd);
        const uint8_t* p = &img[((size_t)sy * W + (size_t)sx) * 4];
        int r1 = p[0], g1 = p[1], b1 = p[2];
        scene(false, 0.05f, img);
        p = &img[((size_t)sy * W + (size_t)sx) * 4];
        int r0 = p[0], g0 = p[1], b0 = p[2];
        scene(true, 0.7f, img);
        p = &img[((size_t)sy * W + (size_t)sx) * 4];
        int r2 = p[0], b2 = p[2];
        bool okr = r1 > 150 && r1 > b1 * 2 && b0 > r0 && r2 < r1 && r2 > b2;
        std::printf("reflexo no metal: com mapa %d,%d,%d; sem mapa %d,%d,%d; áspero %d,_,%d\n", r1, g1, b1, r0, g0, b0, r2, b2);
        std::printf("%s Reflexos com mapa de ambiente\n", okr ? "[ok]   " : "[FALHA]");
        ok = ok && okr;
    }
    // Oclusão de ambiente: só luz ambiente; o chão junto ao pilar fica mais escuro que o chão livre.
    {
        auto scene = [&](double ao, std::vector<uint8_t>& img, View3D& v) {
            Json p = newProject("ao");
            Json& sc = p["scenes"][0];
            sc["cols"] = 9; sc["rows"] = 9; sc["projection"] = "3d";
            normalizeProject(p);
            Json& L = sc["lighting"];
            L["sunIntensity"] = 0.0; L["ambient"] = 1.0; L["shadows"] = false; L["sky"] = false; L["ao"] = ao;
            Json fl = sc["layers"][1];
            fl["solid"] = false; fl["height3d"] = 0.0;
            for (int i = 0; i < 81; ++i) fl["tiles"][(size_t)i] = 0;
            Json pil = fl;
            pil["id"] = "pilar"; pil["solid"] = true; pil["height3d"] = 2.0;
            for (int i = 0; i < 81; ++i) pil["tiles"][(size_t)i] = -1;
            pil["tiles"][(size_t)(4 * 9 + 4)] = 0;
            Json layers = Json::array();
            layers.push(sc["layers"][0]); layers.push(fl); layers.push(pil); layers.push(sc["layers"][2]);
            sc["layers"] = layers;
            normalizeProject(p);
            World w;
            std::string e;
            w.init(p, "", true, e);
            w.loadScene(sc.getStr("id"), e);
            v = makeView3D(World::to3D(4.5f * 32, 4.5f * 32, 0), 0, 75, 360, 60, W, H);
            DrawList3D d;
            buildScene3D(w, v, d);
            gl.render3D(d, W, H);
            readback(img);
        };
        auto lum = [&](const std::vector<uint8_t>& img, const View3D& v, float tx, float ty, float z) {
            float sx, sy, dd;
            v.toScreen(World::to3D(tx * 32, ty * 32, z), sx, sy, dd);
            const uint8_t* px = &img[((size_t)sy * W + (size_t)sx) * 4];
            return (px[0] + px[1] + px[2]) / 3.f;
        };
        std::vector<uint8_t> img;
        View3D v;
        scene(1.0, img, v);
        writePng(out + "/screenshot_oclusao.png", W, H, img.data());
        // Chão ao sul do pilar, encostado (a câmera vê de frente) x chão livre.
        float nearW = lum(img, v, 4.5f, 5.08f, 0), farW = lum(img, v, 7.5f, 4.5f, 0);
        float wallBase = lum(img, v, 4.5f, 5.0f, 2), wallTop = lum(img, v, 4.5f, 5.0f, 62);   // face sul do pilar
        scene(0.0, img, v);
        float nearOff = lum(img, v, 4.5f, 5.08f, 0), farOff = lum(img, v, 7.5f, 4.5f, 0);
        bool oka = nearW < farW * 0.85f && wallBase < wallTop * 0.85f && std::fabs(nearOff - farOff) < 4;
        std::printf("oclusão: chão junto ao pilar %.0f x livre %.0f; base do pilar %.0f x topo %.0f; desligada %.0f x %.0f\n",
                    nearW, farW, wallBase, wallTop, nearOff, farOff);
        std::printf("%s Oclusão de ambiente\n", oka ? "[ok]   " : "[FALHA]");
        ok = ok && oka;
    }
    // Transparência: placa vermelha com alfa 0,4 na frente de um muro azul, nos três modos do glTF.
    {
        View3D v = makeView3D(Vec3(0, 0, 60), 0, 10, 300, 60, W, H);
        auto scene = [&](int mode, std::vector<uint8_t>& img) {   // 0 OPAQUE, 1 MASK (0,5), 2 BLEND
            DrawList3D d;
            d.clear = Color(0, 0, 0, 1);
            d.viewProj = v.viewProj;
            d.lighting.sun = Color(0, 0, 0, 1);
            d.lighting.ambient = Color(1, 1, 1, 1);
            d.lighting.shadows = false;
            d.lighting.sky = false;
            d.lighting.eye = v.eye;
            d.quad(-1, false, Vec3(-400, 200, 0), Vec3(400, 200, 0), Vec3(400, 200, 300), Vec3(-400, 200, 300), 0, 0, 1, 1,
                   Color(0.1f, 0.2f, 0.9f, 1), Vec3(0, -1, 0));
            Material3D m;
            m.blend = mode == 2;
            m.cutoff = mode == 1 ? 0.5f : mode == 0 ? 0.f : -1.f;
            Batch3D& b = d.batch(-1, mode == 2, mode != 2, &m);
            Color c(0.9f, 0.1f, 0.1f, 0.4f);
            auto vx = [&](float x, float z) { return Vertex3D{x, 0, z, 0, 0, c.r, c.g, c.b, c.a, 0, -1, 0}; };
            b.verts = {vx(-100, 0), vx(100, 0), vx(100, 120), vx(-100, 0), vx(100, 120), vx(-100, 120)};
            gl.render3D(d, W, H);
            readback(img);
        };
        float sx, sy, dd;
        v.toScreen(Vec3(0, 0, 60), sx, sy, dd);
        std::vector<uint8_t> img;
        int px[3][3];
        for (int mode = 0; mode < 3; ++mode) {
            scene(mode, img);
            const uint8_t* p = &img[((size_t)sy * W + (size_t)sx) * 4];
            for (int k = 0; k < 3; ++k) px[mode][k] = p[k];
        }
        bool okt = px[0][0] > 200 && px[0][2] < 40           // OPAQUE: alfa ignorado, vermelho cheio
                   && px[1][2] > 200 && px[1][0] < 40        // MASK: 0,4 < 0,5, recortado: aparece o muro
                   && px[2][0] > 80 && px[2][2] > 80;        // BLEND: mistura vermelho e azul
        std::printf("transparência: opaco %d,%d,%d; recorte %d,%d,%d; mistura %d,%d,%d\n", px[0][0], px[0][1], px[0][2],
                    px[1][0], px[1][1], px[1][2], px[2][0], px[2][1], px[2][2]);
        std::printf("%s Transparência dos modelos (opaco, recorte, mistura)\n", okt ? "[ok]   " : "[FALHA]");
        ok = ok && okt;
    }
    // Refração: vidro na frente de um fundo metade vermelho, metade azul (divisa no meio da tela).
    {
        std::vector<uint8_t> nmap(16 * 16 * 4);
        for (size_t i = 0; i < nmap.size(); i += 4) { nmap[i] = 218; nmap[i + 1] = 128; nmap[i + 2] = 218; nmap[i + 3] = 255; }
        std::string nmPath = out + "/normal_vidro.png";
        writePng(nmPath, 16, 16, nmap.data());
        View3D v = makeView3D(Vec3(0, 0, 60), 0, 0.5f, 300, 60, W, H);
        auto scene = [&](float refract, bool tilted, std::vector<uint8_t>& img) {
            DrawList3D d;
            d.clear = Color(0, 0, 0, 1);
            d.viewProj = v.viewProj;
            d.lighting.sun = Color(0, 0, 0, 1);
            d.lighting.ambient = Color(1, 1, 1, 1);
            d.lighting.shadows = false;
            d.lighting.sky = false;
            d.lighting.reflections = false;
            d.lighting.eye = v.eye;
            d.quad(-1, false, Vec3(-600, 300, -200), Vec3(0, 300, -200), Vec3(0, 300, 400), Vec3(-600, 300, 400), 0, 0, 1, 1,
                   Color(0.9f, 0.1f, 0.1f, 1), Vec3(0, -1, 0));
            d.quad(-1, false, Vec3(0, 300, -200), Vec3(600, 300, -200), Vec3(600, 300, 400), Vec3(0, 300, 400), 0, 0, 1, 1,
                   Color(0.1f, 0.2f, 0.9f, 1), Vec3(0, -1, 0));
            Material3D m;
            m.blend = true;
            m.refract = refract;
            if (tilted) m.normalTex = d.texture(nmPath);
            Batch3D& b = d.batch(-1, true, false, &m);
            auto vx = [&](float x, float z, float u, float vv) {
                Vertex3D r{x, 0, z, u, vv, 1, 1, 1, 0.15f, 0, -1, 0};
                r.tx = 1; r.ty = 0; r.tz = 0; r.tw = 1;
                return r;
            };
            b.verts = {vx(-200, -100, 0, 1), vx(200, -100, 1, 1), vx(200, 220, 1, 0), vx(-200, -100, 0, 1), vx(200, 220, 1, 0),
                       vx(-200, 220, 0, 0)};
            gl.render3D(d, W, H);
            readback(img);
        };
        float sx, sy, dd;
        v.toScreen(Vec3(0, 300, 60), sx, sy, dd);   // divisa do fundo
        int x = (int)sx - 15, y = (int)sy;
        std::vector<uint8_t> img;
        auto at = [&](int k) { return (int)img[((size_t)y * W + (size_t)x) * 4 + (size_t)k]; };
        scene(1.f, false, img);
        int flatR = at(0), flatB = at(2);
        scene(0.f, true, img);
        int noRefR = at(0), noRefB = at(2);
        scene(1.f, true, img);
        writePng(out + "/screenshot_refracao.png", W, H, img.data());
        int refR = at(0), refB = at(2);
        bool okf = flatR > flatB && noRefR > noRefB && refB > refR;
        std::printf("refração (15 px à esquerda da divisa): vidro liso %d/%d, sem refração %d/%d, com refração %d/%d (R/B)\n",
                    flatR, flatB, noRefR, noRefB, refR, refB);
        std::printf("%s Refração (água, vidro)\n", okf ? "[ok]   " : "[FALHA]");
        ok = ok && okf;
    }
    // Qualidade gráfica: a Fase 4 nos três níveis; menos passadas (chamadas de desenho) quanto menor.
    {
        std::string dq = out + "/qualidade";
        makeDirs(dq + "/images");
        Editor eq;
        eq.setViewport(W, H, 1);
        std::string e;
        bool okq = eq.createDemo(dq, e);
        int calls[3] = {0, 0, 0};
        if (okq) {
            Json c = Json::object();
            c["cmd"] = "setScene"; c["scene"] = eq.project().get("scenes")[3].getStr("id");
            eq.command(c);
            okq = eq.startPlay("", e);
            for (int q = 0; q < 3 && okq; ++q) {
                setGraphicsQuality(q);
                gl.setQuality(q);
                for (int f = 0; f < 8; ++f) {   // o mapa de ambiente estabiliza (uma face por quadro)
                    DrawList3D d;
                    eq.buildDrawList3D(d);
                    gl.render3D(d, W, H);
                }
                calls[q] = gl.drawCalls();
                okq = okq && glGetError() == GL_NO_ERROR;
            }
            setGraphicsQuality(2);
            gl.setQuality(2);
            eq.stopPlay();
        }
        okq = okq && calls[0] < calls[1] && calls[1] < calls[2];
        std::printf("qualidade: chamadas de desenho baixa %d, média %d, alta %d\n", calls[0], calls[1], calls[2]);
        std::printf("%s Qualidade gráfica\n", okq ? "[ok]   " : "[FALHA]");
        ok = ok && okq;
    }
    // Cáusticas e profundidade: lago 5x5 sobre chão claro, sol alto, câmera de cima.
    {
        auto scene = [&](bool caustics, double depth, float time, std::vector<uint8_t>& img, View3D& v) {
            Json p = newProject("lago");
            Json& sc = p["scenes"][0];
            sc["cols"] = 9; sc["rows"] = 9; sc["projection"] = "3d";
            normalizeProject(p);
            Json& L = sc["lighting"];
            L["sunPitch"] = 85.0; L["sunIntensity"] = 0.8; L["ambient"] = 0.4; L["shadows"] = false; L["sky"] = false;
            L["reflections"] = false; L["ao"] = 0.0;
            Json& fl = sc["layers"][1];
            fl["solid"] = false; fl["height3d"] = 0.0;
            for (int i = 0; i < 81; ++i) fl["tiles"][(size_t)i] = 0;
            Json wt = fl;
            wt["id"] = "agua"; wt["water"] = true; wt["opacity"] = 0.7; wt["elevation3d"] = 0.06;
            wt["waterDepth"] = depth; wt["caustics"] = caustics; wt["waterColor"] = "#0a2a40";
            for (int i = 0; i < 81; ++i) wt["tiles"][(size_t)i] = -1;
            for (int r = 2; r < 7; ++r) for (int c = 2; c < 7; ++c) wt["tiles"][(size_t)(r * 9 + c)] = 0;
            Json layers = Json::array();
            layers.push(sc["layers"][0]); layers.push(fl); layers.push(sc["layers"][2]); layers.push(wt);
            sc["layers"] = layers;
            normalizeProject(p);
            World w;
            std::string e;
            w.init(p, "", true, e);
            w.loadScene(sc.getStr("id"), e);
            w.time = time;
            v = makeView3D(World::to3D(4.5f * 32, 4.5f * 32, 0), 0, 85, 330, 60, W, H);
            DrawList3D d;
            buildScene3D(w, v, d);
            gl.render3D(d, W, H);
            readback(img);
        };
        // Brilho numa faixa de pixels do fundo: média e variação (as cáusticas desenham linhas claras).
        auto stripe = [&](const std::vector<uint8_t>& img, const View3D& v, float& mean, float& var) {
            float sx0, sy0, sx1, sy1, dd;
            v.toScreen(World::to3D(3.f * 32, 4.5f * 32, 0), sx0, sy0, dd);
            v.toScreen(World::to3D(6.f * 32, 4.5f * 32, 0), sx1, sy1, dd);
            std::vector<float> ls;
            for (int x = (int)sx0; x <= (int)sx1; ++x) {
                const uint8_t* px = &img[((size_t)sy0 * W + (size_t)x) * 4];
                ls.push_back((px[0] + px[1] + px[2]) / 3.f);
            }
            mean = 0;
            for (float l : ls) mean += l;
            mean /= (float)ls.size();
            var = 0;
            for (float l : ls) var += (l - mean) * (l - mean);
            var /= (float)ls.size();
        };
        auto lumAt = [&](const std::vector<uint8_t>& img, const View3D& v, float tx, float ty) {
            float sx, sy, dd;
            v.toScreen(World::to3D(tx * 32, ty * 32, 2), sx, sy, dd);
            const uint8_t* px = &img[((size_t)sy * W + (size_t)sx) * 4];
            return (px[0] + px[1] + px[2]) / 3.f;
        };
        std::vector<uint8_t> img, img2;
        View3D v;
        float m0, v0, m1, v1;
        scene(false, 0.0, 1.f, img, v);
        stripe(img, v, m0, v0);
        scene(true, 0.0, 1.f, img, v);
        writePng(out + "/screenshot_causticas.png", W, H, img.data());
        stripe(img, v, m1, v1);
        scene(true, 0.0, 2.f, img2, v);
        int moved = 0;
        for (size_t i = 0; i < img.size(); i += 4) moved += std::abs((int)img[i] - (int)img2[i]) > 12;
        bool okc = v1 > v0 * 4 + 20 && m1 > m0 && moved > 2000;
        std::printf("cáusticas: variação no fundo %.0f (sem: %.0f), brilho médio %.0f (sem: %.0f), %d pixels mudaram com o tempo\n",
                    v1, v0, m1, m0, moved);
        // Profundidade: com 2 tiles, o meio do lago fica mais escuro que a margem; com 0, igual.
        scene(false, 2.0, 1.f, img, v);
        float shore = lumAt(img, v, 2.3f, 4.5f), mid = lumAt(img, v, 4.5f, 4.5f);
        scene(false, 0.0, 1.f, img, v);
        float shore0 = lumAt(img, v, 2.3f, 4.5f), mid0 = lumAt(img, v, 4.5f, 4.5f);
        bool okd = mid < shore * 0.8f && std::fabs(mid0 - shore0) < 8;
        std::printf("profundidade: margem %.0f x meio %.0f (rasa: %.0f x %.0f)\n", shore, mid, shore0, mid0);
        std::printf("%s Cáusticas e profundidade da água\n", okc && okd ? "[ok]   " : "[FALHA]");
        ok = ok && okc && okd;
    }
    // Partículas: fogueira da Fase 4 (fogo com brilho e fumaça) depois de 1 s de jogo.
    {
        Json pf;
        std::string e;
        loadProject(dir, pf, e);
        World wf;
        wf.init(pf, dir, true, e);
        wf.loadScene(pf["scenes"][3].getStr("id"), e);
        for (int i = 0; i < 60; ++i) wf.step(1.f / 60);
        const Instance* fogo = nullptr;
        for (auto& in : wf.instances) if (wf.types[(size_t)in.type].name == "Fogueira") fogo = &in;
        size_t alive = wf.particles.size();
        bool okp = fogo != nullptr && alive > 30;
        float lit = 0, plain = 0;
        if (okp) {
            View3D v = makeView3D(World::to3D(fogo->x, fogo->y, 0), 0, 35, 200, 60, W, H);
            float sx, sy, dd;
            v.toScreen(World::to3D(fogo->x, fogo->y, 14), sx, sy, dd);   // logo acima das pedras, onde o fogo sobe
            std::vector<uint8_t> img;
            auto lumAround = [&]() {
                float sum = 0;
                for (int dy = -6; dy <= 6; ++dy)
                    for (int dx = -6; dx <= 6; ++dx) {
                        const uint8_t* px = &img[((size_t)(sy + dy) * W + (size_t)(sx + dx)) * 4];
                        sum += px[0] + px[1] * 0.5f;
                    }
                return sum / 169.f;
            };
            DrawList3D d;
            buildScene3D(wf, v, d);
            gl.render3D(d, W, H);
            readback(img);
            writePng(out + "/screenshot_fogueira.png", W, H, img.data());
            lit = lumAround();
            wf.particles.clear();
            DrawList3D d2;
            buildScene3D(wf, v, d2);
            gl.render3D(d2, W, H);
            readback(img);
            plain = lumAround();
            okp = lit > plain + 40;
        }
        std::printf("fogueira: %zu partículas; brilho acima das pedras %.0f (sem partículas: %.0f)\n", alive, lit, plain);
        std::printf("%s Partículas (fogo e fumaça)\n", okp ? "[ok]   " : "[FALHA]");
        ok = ok && okp;
    }
    // Relevo: Fase 5 (morros, vale com lago) vista de longe.
    {
        Json pr;
        std::string e;
        loadProject(dir, pr, e);
        World wr;
        wr.init(pr, dir, true, e);
        bool okr = pr["scenes"].size() >= 5 && wr.loadScene(pr["scenes"][4].getStr("id"), e) && wr.hasTerrain;
        if (okr) {
            for (int i = 0; i < 10; ++i) wr.step(1.f / 60);
            View3D v = makeView3D(World::to3D(12 * 32, 12 * 32, 0), 20, 35, 900, 60, W, H);
            DrawList3D d;
            buildScene3D(wr, v, d);
            gl.render3D(d, W, H);
            std::vector<uint8_t> img;
            readback(img);
            writePng(out + "/screenshot_relevo.png", W, H, img.data());
            // O topo do morro (6,7) aparece acima (na tela) do chão plano ao lado.
            float sx0, sy0, sx1, sy1, dd;
            v.toScreen(World::to3D(6 * 32, 7 * 32, wr.terrainCorner(6, 7)), sx0, sy0, dd);
            v.toScreen(World::to3D(6 * 32, 7 * 32, 0), sx1, sy1, dd);
            okr = wr.terrainCorner(6, 7) > 64 && sy0 < sy1 - 20 && glGetError() == GL_NO_ERROR;
            std::printf("relevo: topo do morro %.0f px; na tela %.0f px acima do plano\n", wr.terrainCorner(6, 7), sy1 - sy0);
        }
        std::printf("%s Relevo (Fase 5)\n", okr ? "[ok]   " : "[FALHA]");
        ok = ok && okr;
    }
    // Maratona: todas as fases do exemplo, nas 3 qualidades, com botões aleatórios (sequência fixa),
    // diálogos respondidos, fim de jogo reiniciado, salvar/carregar; cada quadro desenhado é conferido.
    {
        Editor em;
        em.setViewport(W, H, 1);
        std::string e;
        bool okm = em.openProject(dir, e);
        unsigned rng = 12345;
        auto rnd = [&]() { rng = rng * 1103515245u + 12345u; return (rng >> 16) & 0x7fff; };
        int framesDrawn = 0, glErrors = 0, badVerts = 0, dialogs = 0, endings = 0, sceneChanges = 0;
        double worstMs = 0;
        const Json scenes = em.project().get("scenes");
        for (size_t si = 0; si < scenes.size() && okm; ++si) {
            for (int q = 0; q < 3 && okm; ++q) {
                setGraphicsQuality(q);
                gl.setQuality(q);
                Json c = Json::object();
                c["cmd"] = "setScene"; c["scene"] = scenes[si].getStr("id");
                em.command(c);
                if (!em.startPlay("", e)) { okm = false; std::printf("startPlay falhou: %s\n", e.c_str()); break; }
                World* w = em.play();
                w->savePath = out + "/maratona_save.json";
                w->setViewport(W, H);
                std::string startScene = scenes[si].getStr("id");
                const int frames = 360;
                for (int f = 0; f < frames; ++f) {
                    if (f % 12 == 0)
                        for (int in = 0; in < In_Count; ++in) w->setInput(in, (rnd() % 100) < (in == In_Up || in == In_Right ? 45 : 20));
                    if (w->dialog.active) {
                        ++dialogs;
                        w->dialogAdvance(-1);
                        if (w->dialog.active) w->dialogAdvance(0);
                    }
                    if (w->ended) { ++endings; w->newGame(); }
                    if (f == 120) w->saveGame();
                    if (f == 240) w->loadGame();
                    w->update(1.f / 60);
                    if (f % 4 != 0) continue;   // desenha 1 a cada 4 quadros (llvmpipe é lento)
                    auto t0 = std::chrono::steady_clock::now();
                    if (em.wants3D()) {
                        DrawList3D d;
                        em.buildDrawList3D(d);
                        for (auto& b : d.batches)
                            for (auto& vx : b.verts)
                                if (!std::isfinite(vx.x) || !std::isfinite(vx.y) || !std::isfinite(vx.z) || !std::isfinite(vx.nx)) ++badVerts;
                        gl.render3D(d, W, H);
                    } else {
                        DrawList d;
                        em.buildDrawList(d);
                        for (auto& qd : d.quads) if (!std::isfinite(qd.x0) || !std::isfinite(qd.y0)) ++badVerts;
                        gl.render(d, W, H);
                    }
                    glFinish();
                    worstMs = std::max(worstMs, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                    ++framesDrawn;
                    GLenum ge = glGetError();
                    if (ge != GL_NO_ERROR) { ++glErrors; std::printf("erro GL 0x%x na fase %zu, qualidade %d, quadro %d\n", ge, si, q, f); }
                }
                if (em.play() && em.play()->sceneId != startScene) ++sceneChanges;
                em.stopPlay();
            }
        }
        setGraphicsQuality(2);
        gl.setQuality(2);
        okm = okm && glErrors == 0 && badVerts == 0 && framesDrawn > 0;
        std::printf("maratona do jogo: %zu fases x 3 qualidades, %d quadros desenhados (pior %.0f ms no llvmpipe), "
                    "%d erros GL, %d vértices inválidos, %d diálogos, %d fins de jogo, %d trocas de fase\n",
                    scenes.size(), framesDrawn, worstMs, glErrors, badVerts, dialogs, endings, sceneChanges);
        std::printf("%s Maratona do jogo (todas as fases, todas as qualidades)\n", okm ? "[ok]   " : "[FALHA]");
        ok = ok && okm;

        // Editor: toques aleatórios com cada ferramenta, em 2D (fase 1) e na vista 3D (fase 4); desfazer tudo
        // tem de devolver o projeto exatamente como era.
        bool oke = em.openProject(dir, e);
        std::string original = em.project().dump();
        int touches = 0, glErr2 = 0;
        const char* tools[] = {"paint", "erase", "fill", "rect", "pick", "place", "select", "pan"};
        for (int sc : {0, 3}) {
            Json c = Json::object();
            c["cmd"] = "setScene"; c["scene"] = em.project().get("scenes")[(size_t)sc].getStr("id");
            em.command(c);
            Json o = Json::object();
            o["cmd"] = "setOption"; o["view3d"] = sc == 3;
            em.command(o);
            std::string firstType = em.project().get("objectTypes")[0].getStr("id");
            Json pt = Json::object();
            pt["cmd"] = "setPlaceType"; pt["type"] = firstType;
            em.command(pt);
            size_t nLayers = em.project().get("scenes")[(size_t)sc].get("layers").size();
            for (int round = 0; round < 40; ++round) {
                Json t = Json::object();
                t["cmd"] = "setTool"; t["tool"] = tools[rnd() % 8];
                em.command(t);
                Json l = Json::object();
                l["cmd"] = "setLayer"; l["layer"] = (int)(rnd() % nLayers);
                em.command(l);
                Json tl = Json::object();
                tl["cmd"] = "setTile"; tl["tile"] = (int)(rnd() % 4);
                em.command(tl);
                float x = (float)(rnd() % W), y = (float)(rnd() % H);
                em.touch(Touch_Down, 0, x, y);
                for (int m = 0; m < 6; ++m) {
                    x = std::min((float)W - 1, std::max(0.f, x + (float)((int)(rnd() % 81) - 40)));
                    y = std::min((float)H - 1, std::max(0.f, y + (float)((int)(rnd() % 81) - 40)));
                    em.touch(Touch_Move, 0, x, y);
                    ++touches;
                }
                if (rnd() % 5 == 0) {   // às vezes um segundo dedo (pinça)
                    em.touch(Touch_Down, 1, x + 100, y);
                    em.touch(Touch_Move, 1, x + 180, y + 20);
                    em.touch(Touch_Up, 1, x + 180, y + 20);
                }
                em.touch(Touch_Up, 0, x, y);
                if (round % 8 == 0) {
                    if (em.wants3D()) { DrawList3D d; em.buildDrawList3D(d); gl.render3D(d, W, H); }
                    else { DrawList d; em.buildDrawList(d); gl.render(d, W, H); }
                    if (glGetError() != GL_NO_ERROR) ++glErr2;
                }
            }
        }
        int undos = 0;
        while (em.state().getBool("canUndo") && undos < 10000) { em.command(Json::parse(R"({"cmd":"undo"})")); ++undos; }
        bool same = em.project().dump() == original;
        int redos = 0;
        while (em.state().getBool("canRedo") && redos < 10000) { em.command(Json::parse(R"({"cmd":"redo"})")); ++redos; }
        oke = oke && same && glErr2 == 0 && undos > 0 && redos == undos;
        std::printf("maratona do editor: %d movimentos de toque, %d desfazer (projeto %s ao original), %d refazer, %d erros GL\n",
                    touches, undos, same ? "igual" : "DIFERENTE", redos, glErr2);
        std::printf("%s Maratona do editor (2D e 3D, desfazer tudo)\n", oke ? "[ok]   " : "[FALHA]");
        ok = ok && oke;
    }
    // Efeitos de tela, luzes 2D e shader do usuário (pós-processamento).
    {
        bool okp = true;
        auto renderWith = [&](const PostFx& fx, const Lighting2D& L, std::vector<uint8_t>& img) {
            DrawList d;
            d.clear = Color(0.2f, 0.4f, 0.8f, 1);
            d.rect(100, 100, 200, 150, Color(1, 0.2f, 0.2f, 1));      // vermelho
            d.rect(600, 300, 120, 120, Color(1, 1, 1, 1));            // branco (brilha)
            d.post = fx;
            d.lighting = L;
            gl.render(d, W, H);
            img.assign((size_t)W * H * 4, 0);
            glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, img.data());
        };
        auto px = [&](const std::vector<uint8_t>& img, int x, int y) { return &img[((size_t)(H - 1 - y) * W + x) * 4]; };
        std::vector<uint8_t> base, gray, bloom, lit, inv, bad;
        PostFx none;
        Lighting2D noL;
        renderWith(none, noL, base);
        PostFx g; g.grayscale = 1;
        renderWith(g, noL, gray);
        const uint8_t* r0 = px(base, 200, 175), *r1 = px(gray, 200, 175);
        bool grayOk = r0[0] > 200 && r0[1] < 80 && std::abs(r1[0] - r1[1]) < 6 && std::abs(r1[1] - r1[2]) < 6;
        std::printf("preto e branco: vermelho %d,%d,%d -> %d,%d,%d\n", r0[0], r0[1], r0[2], r1[0], r1[1], r1[2]);
        PostFx b; b.bloom = 1.5f;
        renderWith(b, noL, bloom);
        // Logo fora do quadrado branco: mais claro com brilho do que sem.
        const uint8_t* e0 = px(base, 590, 360), *e1 = px(bloom, 590, 360);
        bool bloomOk = e1[0] + e1[1] + e1[2] > e0[0] + e0[1] + e0[2] + 20;
        std::printf("brilho: borda %d -> %d\n", e0[0] + e0[1] + e0[2], e1[0] + e1[1] + e1[2]);
        // Raios de sol: o sol sobre um ponto bem claro da imagem; um pixel escuro perto dele fica mais claro.
        bool raysOk = false;
        {
            int sx = 660, sy = 360, dx = 590, dy = 360;   // sol no meio do quadrado branco; pixel logo fora dele
            if (sx >= 0 && dx >= 0) {
                std::vector<uint8_t> rays;
                PostFx gr; gr.godRays = 1; gr.sunX = (sx + 0.5f) / W; gr.sunY = 1.f - (sy + 0.5f) / H;
                renderWith(gr, noL, rays);
                const uint8_t* a0 = px(base, dx, dy), *a1 = px(rays, dx, dy);
                raysOk = a1[0] + a1[1] + a1[2] > a0[0] + a0[1] + a0[2] + 15;
                std::printf("raios de sol: perto do claro %d -> %d\n", a0[0] + a0[1] + a0[2], a1[0] + a1[1] + a1[2]);
            } else std::printf("raios de sol: sem ponto claro na imagem\n");
        }
        Lighting2D L; L.enabled = true; L.ambient = Color(0.1f, 0.1f, 0.1f, 1);
        Light2D one; one.x = 200; one.y = 175; one.radius = 160; one.color = Color(1, 1, 1, 1);
        L.lights.push_back(one);
        renderWith(none, L, lit);
        const uint8_t* c1 = px(lit, 200, 175), *d1 = px(lit, 900, 500);
        bool lightOk = c1[0] > 150 && d1[0] + d1[1] + d1[2] < 60;
        std::printf("luz 2D: centro %d,%d,%d, longe %d,%d,%d\n", c1[0], c1[1], c1[2], d1[0], d1[1], d1[2]);
        // Sombras: parede à direita da luz; atrás dela fica escuro, do outro lado continua claro.
        std::vector<uint8_t> shadowed;
        Lighting2D LS = L;
        LS.lights[0].radius = 400;
        LS.shadows = true;
        LS.occluders.push_back(Rect(300, 120, 30, 110));
        renderWith(none, LS, shadowed);
        const uint8_t* behind = px(shadowed, 420, 175), *front = px(shadowed, 60, 175), *beside = px(shadowed, 420, 330);
        bool shadowOk = behind[0] + behind[1] + behind[2] < 80 && front[2] > 90 && beside[2] > behind[2] * 1.6;
        std::printf("sombra 2D: atrás da parede %d,%d,%d, do outro lado %d,%d,%d, ao lado %d,%d,%d\n", behind[0], behind[1],
                    behind[2], front[0], front[1], front[2], beside[0], beside[1], beside[2]);
        // Efeitos por objeto: cinza e dissolver total.
        std::vector<uint8_t> fxImg;
        {
            DrawList d;
            d.clear = Color(0.2f, 0.4f, 0.8f, 1);
            d.rect(100, 100, 200, 150, Color(1, 0.2f, 0.2f, 1));
            d.quads.back().fx = 3; d.quads.back().fxAmount = 1;
            d.rect(600, 300, 120, 120, Color(1, 1, 1, 1));
            d.quads.back().fx = 4; d.quads.back().fxAmount = 1.1f;
            gl.render(d, W, H);
            fxImg.assign((size_t)W * H * 4, 0);
            glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, fxImg.data());
        }
        const uint8_t* g1 = px(fxImg, 200, 175), *dz = px(fxImg, 660, 360);
        bool fxOk = std::abs(g1[0] - g1[1]) < 6 && g1[0] > 60 && dz[2] > 180 && dz[0] < 80;   // cinza; dissolvido = fundo azul
        std::printf("efeito por objeto: cinza %d,%d,%d, dissolvido (fundo) %d,%d,%d\n", g1[0], g1[1], g1[2], dz[0], dz[1], dz[2]);
        PostFx u; u.shaderCode = "vec4 efeito(vec2 uv) { vec4 c = cena(uv); return vec4(1.0 - c.rgb, 1.0); }";
        renderWith(u, noL, inv);
        const uint8_t* i1 = px(inv, 200, 175);
        bool userOk = gl.shaderError().empty() && i1[0] < 60 && i1[1] > 180;
        std::printf("shader do usuário (inverter): %d,%d,%d %s\n", i1[0], i1[1], i1[2], gl.shaderError().c_str());
        // Shader montado pelos blocos do editor (todos os blocos de uma vez) compila e desenha.
        bool blocksOk = true;
        if (const char* bf = std::getenv("MG_BLOCKS_GLSL")) {
            std::string code;
            if (readTextFile(bf, code)) {
                PostFx bl; bl.shaderCode = code; bl.time = 1.3f;
                std::vector<uint8_t> bimg;
                renderWith(bl, noL, bimg);
                blocksOk = gl.shaderError().empty();
                std::printf("shader por blocos (%zu bytes): %s\n", code.size(), blocksOk ? "compilou" : gl.shaderError().c_str());
            }
        }
        PostFx bs; bs.shaderCode = "vec4 efeito(vec2 uv) { return isso_nao_existe; }";
        renderWith(bs, noL, bad);
        const uint8_t* b1 = px(bad, 200, 175);
        bool badOk = !gl.shaderError().empty() && b1[0] > 200 && b1[1] < 80;   // erro informado, cena continua
        std::printf("shader com erro: \"%.60s...\" e a cena continua (%d,%d,%d)\n", gl.shaderError().c_str(), b1[0], b1[1], b1[2]);
        // 3D com efeitos: a fase continua aparecendo.
        bool ok3d = true;
        {
            Editor ed;
            ed.setViewport(W, H, 1);
            std::string e2;
            ed.openProject(dir, e2);
            Json c = Json::object();
            c["cmd"] = "setScene";
            c["scene"] = ed.project().get("scenes")[3].getStr("id");
            ed.command(c);
            ed.startPlay("", e2);
            ed.play()->post.vignette = 0.8f;
            ed.play()->post.bloom = 1;
            ed.play()->light3d.hemisphere = true;
            ed.play()->light3d.godRays = 0.7f;
            ed.play()->setPostFx("sepia", 1, 0.5f);
            for (int i = 0; i < 40; ++i) ed.play()->update(1.f / 60);
            DrawList3D d3;
            ed.buildDrawList3D(d3);
            gl.render3D(d3, W, H);
            std::vector<uint8_t> img((size_t)W * H * 4);
            glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, img.data());
            writePng(out + "/screenshot_3d_efeitos.png", W, H, img.data());
            const uint8_t* m = &img[((size_t)(H / 2) * W + W / 2) * 4];
            const uint8_t* corner = &img[((size_t)5 * W + 5) * 4];
            ok3d = ed.play()->post.sepia > 0.99f && m[0] + m[1] + m[2] > 60 && corner[0] + corner[1] + corner[2] < m[0] + m[1] + m[2]
                   && glGetError() == GL_NO_ERROR;
            std::printf("3D com sépia, vinheta e brilho: centro %d,%d,%d, canto %d,%d,%d\n", m[0], m[1], m[2], corner[0], corner[1], corner[2]);
        }
        okp = grayOk && bloomOk && raysOk && lightOk && userOk && badOk && ok3d && shadowOk && fxOk && blocksOk && glGetError() == GL_NO_ERROR;
        std::printf("%s Efeitos de tela, luzes 2D e shader do usuário\n", okp ? "[ok]   " : "[FALHA]");
        ok = ok && okp;
    }
    // Jogo de verdade pelo EngineApi (como no aparelho): ao começar, a fase é carregada em segundo plano
    // (AssetLoader) com a barra na tela; o jogo só anda depois, e as imagens vêm prontas da thread.
    {
        clearModelCache();
        AssetLoader& al = AssetLoader::get();
        al.clear();
        al.setThreaded(true);
        int img0 = al.loadedImages(), mdl0 = al.loadedModels();
        EngineApi& api = EngineApi::get();
        bool oka = api.openProject(dir).empty() && api.surfaceCreated().empty();
        api.surfaceChanged(W, H, 1);
        Json scenes = Json::parse(api.getProject()).get("scenes");
        std::string s3d;
        for (auto& sc : scenes.items()) if (s3d.empty() && sc.getStr("projection") == "3d") s3d = sc.getStr("id");
        oka = oka && api.startPlay(s3d).empty();
        api.drawFrame();
        Json p1 = Json::parse(api.pollGame());
        bool hasKey = p1.has("loading");
        int frames = 0;
        bool sawBar = false;
        double timeWhileLoading = -1;
        auto t0 = std::chrono::steady_clock::now();
        while (al.busy() && std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() < 60) {
            std::this_thread::sleep_for(std::chrono::milliseconds(16));   // ~60 quadros por segundo
            api.drawFrame();
            ++frames;
            double ld = Json::parse(api.pollGame()).getNum("loading", -1);
            if (ld >= 0) sawBar = true;
            if (al.busy() && api.editor().play()) timeWhileLoading = std::max(timeWhileLoading, (double)api.editor().play()->time);
        }
        for (int i = 0; i < 30; ++i) api.drawFrame();
        Json p2 = Json::parse(api.pollGame());
        std::vector<uint8_t> img((size_t)W * H * 4);
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, img.data());
        writePng(out + "/screenshot_carregado.png", W, H, img.data());
        long sum = 0;
        for (size_t i = 0; i < img.size(); i += 4 * 97) sum += img[i] + img[i + 1] + img[i + 2];
        int di = al.loadedImages() - img0, dm = al.loadedModels() - mdl0;
        // Enquanto carregava o jogo não andou (o tempo da fase continuou 0).
        oka = oka && hasKey && (frames < 20 || sawBar) && timeWhileLoading <= 0.001 && p2.getNum("loading") < 0 && di > 0 && dm > 0 && sum > 1000 && glGetError() == GL_NO_ERROR;
        std::printf("carregamento: %d imagens e %d modelos em segundo plano, %d quadros com a barra (barra vista: %d, "
                    "tempo do jogo enquanto carregava: %.3f, depois: %.2f, brilho %ld)\n", di, dm, frames, (int)sawBar,
                    timeWhileLoading, api.editor().play() ? api.editor().play()->time : -1.0, sum);
        std::printf("%s Carregamento em segundo plano no jogo (EngineApi)\n", oka ? "[ok]   " : "[FALHA]");
        api.stopPlay();
        ok = ok && oka;
    }
    eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglTerminate(dpy);
    return ok ? 0 : 1;
}
