// Abre um projeto convertido, joga cada fase com o herói andando para a direita (pulando de vez em quando) e grava
// capturas de tela (desenho por software). Uso: illusia_preview <projeto> <pasta de saída>
#include <cstdio>
#include <string>
#include <vector>

#include "editor/Editor.h"
#include "game/Project.h"
#include "game/World.h"
#include "render/Image.h"
#include "render/SceneRenderer.h"
#include "render/SoftRenderer.h"

using namespace mg;

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    std::string dir = argv[1], out = argv[2], err;
    Json p;
    if (!loadProject(dir, p, err)) { std::printf("erro: %s\n", err.c_str()); return 1; }
    SoftRenderer sr;
    int bad = 0;
    for (auto& sc : p["scenes"].items()) {
        World w;
        if (!w.init(p, dir, true, err) || !w.loadScene(sc.getStr("id"), err)) { std::printf("erro: %s\n", err.c_str()); return 1; }
        w.setViewport(960, 540);
        for (int i = 0; i < 30; ++i) w.update(1.f / 60);
        {   // Vista da fase inteira (2 faixas se for comprida).
            int W = sc.getInt("cols") * sc.getInt("tileSize"), H = sc.getInt("rows") * sc.getInt("tileSize");
            int half = (W + 1) / 2, ow = 1600, oh = (int)(1600.f * H / half);
            for (int part = 0; part < 2; ++part) {
                Camera2D cam = w.camera;
                cam.scale = (float)ow / half;
                cam.x = (float)(part * half);
                cam.y = 0;
                DrawList dl;
                RenderOptions opt;
                buildSceneDrawList(w, cam, ow, oh, opt, dl);
                std::vector<uint8_t> px;
                sr.render(dl, ow, oh, px);
                writePng(out + "/" + sc.getStr("name") + "_mapa" + std::to_string(part) + ".png", ow, oh, px.data());
            }
        }
        int pi = -1;
        for (size_t i = 0; i < w.instances.size(); ++i) if (w.types[(size_t)w.instances[i].type].isPlayer()) pi = (int)i;
        if (pi < 0) { std::printf("%s: sem herói\n", sc.getStr("name").c_str()); ++bad; continue; }
        float startX = w.instances[(size_t)pi].x, maxX = startX;
        bool fell = false;
        w.setInput(In_Right, true);
        int shot = 0;
        for (int f = 0; f < 60 * 14; ++f) {
            // pula a cada ~0,8 s (passa degraus e lagos)
            w.setInput(In_Jump, (f % 48) < 10);
            w.update(1.f / 60);
            if (w.sceneChanged) break;
            const Instance* h = w.findInstance(w.instances[(size_t)pi].uid);
            if (!h) { fell = true; break; }
            maxX = std::max(maxX, h->x);
            if (f == 40 || f == 60 * 6) {
                DrawList dl;
                RenderOptions opt;
                buildSceneDrawList(w, w.camera, 960, 540, opt, dl);
                std::vector<uint8_t> px;
                sr.render(dl, 960, 540, px);
                writePng(out + "/" + sc.getStr("name") + "_" + std::to_string(shot++) + ".png", 960, 540, px.data());
            }
        }
        float width = sc.getInt("cols") * sc.getInt("tileSize");
        std::printf("%-28s andou %5.0f de %5.0f px%s\n", sc.getStr("name").c_str(), maxX - startX, width, fell ? " (caiu)" : "");
    }
    // Portais: herói em cima de cada portal, aperta ✋ (Ação 1): troca para a fase de destino.
    int portals = 0;
    for (auto& sc : p["scenes"].items()) {
        for (auto& in : sc.get("instances").items()) {
            const Json* t = findById(p["objectTypes"], in.getStr("type"));
            if (!t || t->getStr("name").rfind("Portal", 0) != 0) continue;
            World w;
            w.init(p, dir, true, err);
            w.loadScene(sc.getStr("id"), err);
            for (int i = 0; i < 5; ++i) w.update(1.f / 60);
            for (auto& hi : w.instances)
                if (w.types[(size_t)hi.type].isPlayer()) { hi.x = (float)in.getNum("x"); hi.y = (float)in.getNum("y"); }
            w.setInput(In_Action1, true);
            for (int i = 0; i < 90 && !w.sceneChanged; ++i) w.update(1.f / 60);
            for (int i = 0; i < 60; ++i) w.update(1.f / 60);
            bool ok = w.sceneChanged && w.sceneId != sc.getStr("id");
            if (!ok) { std::printf("portal falhou: %s -> %s\n", sc.getStr("name").c_str(), t->getStr("name").c_str()); ++bad; }
            ++portals;
        }
    }
    std::printf("portais testados: %d\n", portals);
    // O editor abre o projeto (validação completa).
    Editor ed;
    ed.setViewport(1280, 800, 2);
    if (!ed.openProject(dir, err)) { std::printf("editor recusou: %s\n", err.c_str()); ++bad; }
    else std::printf("editor abriu: %d fases\n", (int)ed.project().get("scenes").size());
    return bad;
}
