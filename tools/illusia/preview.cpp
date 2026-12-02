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
    // 3º argumento "rapido": pula a caminhada por todas as fases e o teste de todos os portais.
    bool quick = argc > 3 && std::string(argv[3]) == "rapido";
    setvbuf(stdout, nullptr, _IOLBF, 0);
    Json p;
    if (!loadProject(dir, p, err)) { std::printf("erro: %s\n", err.c_str()); return 1; }
    SoftRenderer sr;
    int bad = 0;
    for (auto& sc : p["scenes"].items()) {
        if (quick) break;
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
        if (quick) break;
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
    // Etapa 2: luta na 1-1 (anda atacando), portal trancado até vencer, missão da Ivy e loja da Brida.
    for (auto& sc : p["scenes"].items()) {
        if (sc.getStr("name") != "Bosque Sussurrante 1-1") continue;
        World w;
        w.init(p, dir, true, err);
        w.loadScene(sc.getStr("id"), err);
        w.update(1.f / 60);
        int total = (int)w.state.globals["restam"];
        int heroUid = -1;
        for (auto& hi : w.instances) if (w.types[(size_t)hi.type].isPlayer()) heroUid = hi.uid;
        float minHp = 1e9f, lastX = 0;
        int stuck = 0;
        for (int f = 0; f < 60 * 90 && w.state.globals["restam"] > 0; ++f) {
            Instance* h = w.findInstance(heroUid);
            if (!h) break;
            // vai até o inimigo mais perto, ataca quando encosta, pula se travar ou se ele estiver no alto
            const Instance* tg = nullptr;
            float best = 1e9f;
            for (auto& e : w.instances)
                if (w.types[(size_t)e.type].ai && !e.dead) {
                    float d = std::fabs(e.x - h->x) + std::fabs(e.y - h->y) * 0.5f;
                    if (d < best) { best = d; tg = &e; }
                }
            if (!tg) break;
            float dx = tg->x - h->x;
            bool close = std::fabs(dx) < 34;
            w.setInput(In_Right, dx > 12);
            w.setInput(In_Left, dx < -12);
            w.setInput(In_Attack, close && (f % 12) < 2);
            w.setInput(In_Skill1, close && (f % 90) == 5);        // poder 1 de vez em quando
            w.setInput(In_Skill3, std::fabs(dx) < 120 && (f % 240) == 7);
            stuck = std::fabs(h->x - lastX) < 0.2f ? stuck + 1 : 0;
            lastX = h->x;
            w.setInput(In_Jump, (stuck > 20 || (close && tg->y < h->y - 30)) && (f % 30) < 8);
            w.update(1.f / 60);
            bool fxShot = !w.skillFx.empty() && f > 100 && f < 2000 && (f % 25) == 0 && !getenv("NOFX");
            if (f == 200 || f == 900 || (fxShot && f < 600)) {
                w.setViewport(960, 540);
                DrawList dl;
                RenderOptions opt;
                buildSceneDrawList(w, w.camera, 960, 540, opt, dl);
                std::vector<uint8_t> px;
                sr.render(dl, 960, 540, px);
                writePng(out + "/luta_" + std::to_string(f) + ".png", 960, 540, px.data());
            }
            if ((h = w.findInstance(heroUid))) { minHp = std::min(minHp, h->hp); if (h->hp < 30) h->hp = 111; }
        }
        std::printf("luta 1-1: inimigos %d, restam %d, ouro %d, nível %d (exp %.0f), MP %.0f, vida mínima %.0f, poderes usados: %s\n",
                    total, (int)w.state.globals["restam"], w.state.items["ouro"], w.state.level, w.state.exp, w.state.mp, minHp,
                    w.skillCd.empty() ? "não" : "sim");
        if (w.state.globals["restam"] > 0 || w.state.items["ouro"] <= 0 || (w.rpg.enabled && w.state.level < 2)) ++bad;
        for (int i = 0; i < 5; ++i) w.update(1.f / 60);
        std::printf("fase vencida: %d, espada equipada: %s\n", (int)w.state.globals["venceu_s01"],
                    w.state.equipped.count("weapon") ? w.state.equipped["weapon"].c_str() : "-");
        if (w.state.globals["venceu_s01"] < 1) ++bad;
    }
    {   // Portal trancado: na 1-2 sem vencer, o portal para a 1-3 não leva.
        for (auto& sc : p["scenes"].items()) {
            if (sc.getStr("name") != "Bosque Sussurrante 1-2") continue;
            World w;
            w.init(p, dir, true, err);
            w.loadScene(sc.getStr("id"), err);
            w.update(1.f / 60);
            const Instance* hero = nullptr;
            for (auto& hi : w.instances) if (w.types[(size_t)hi.type].isPlayer()) hero = &hi;
            for (auto& in : w.instances)
                if (w.types[(size_t)in.type].name.find("1-3") != std::string::npos) {
                    const_cast<Instance*>(hero)->x = in.x;
                    const_cast<Instance*>(hero)->y = in.y;
                }
            w.setInput(In_Action1, true);
            for (int i = 0; i < 60; ++i) w.update(1.f / 60);
            bool locked = !w.sceneChanged && !w.messages.empty();
            std::printf("portal trancado sem vencer: %s (%s)\n", locked ? "sim" : "NÃO",
                        w.messages.empty() ? "" : w.messages.back().text.c_str());
            if (!locked) ++bad;
        }
    }
    {   // Vila: Ivy dá a 1ª missão; Brida vende poção com ouro.
        for (auto& sc : p["scenes"].items()) {
            if (sc.getStr("name") != "Vila de Lumen") continue;
            World w;
            w.init(p, dir, true, err);
            w.loadScene(sc.getStr("id"), err);
            w.update(1.f / 60);
            w.startDialog("dlg_ivy");
            for (int i = 0; i < 4; ++i) w.dialogAdvance(-1);
            auto ch = w.dialogChoiceTexts();
            std::printf("Ivy: \"%s\" escolhas:", w.dialogText().c_str());
            for (auto& c : ch) std::printf(" [%s]", c.c_str());
            std::printf("\n");
            w.dialogAdvance(0);   // Missão: O guardião do bosque
            for (int g = 0; g < 50 && w.dialog.active && w.dialogChoiceTexts().empty(); ++g) w.dialogAdvance(-1);
            w.dialogAdvance(0);   // Aceitar
            std::printf("missão ivy1: %d\n", w.state.quests["ivy1"]);
            if (w.state.quests["ivy1"] != 1) ++bad;
            w.state.items["ouro"] = 100;
            w.startDialog("dlg_brida");
            for (int i = 0; i < 2; ++i) w.dialogAdvance(-1);
            ch = w.dialogChoiceTexts();
            for (size_t k = 0; k < ch.size(); ++k) if (ch[k] == "Comprar poções") { w.dialogAdvance((int)k); break; }
            ch = w.dialogChoiceTexts();
            std::printf("loja: %s ...\n", ch.empty() ? "-" : ch[0].c_str());
            w.dialogAdvance(0);
            std::printf("comprou: ouro %d, poção %d\n", w.state.items["ouro"], w.state.items["pot_hp"]);
            if (w.state.items["pot_hp"] != 1 || w.state.items["ouro"] != 40) ++bad;
            // Trocar de classe com a Ivy: Maga.
            w.startDialog("dlg_ivy");
            for (int i = 0; i < 4; ++i) w.dialogAdvance(-1);
            ch = w.dialogChoiceTexts();
            for (size_t k = 0; k < ch.size(); ++k) if (ch[k] == "Trocar de classe") { w.dialogAdvance((int)k); break; }
            w.dialogAdvance(1);   // Maga
            const Instance* hh = nullptr;
            for (auto& hi : w.instances) if (w.types[(size_t)hi.type].isPlayer()) hh = &hi;
            std::printf("classe: %s, aparência: %s, poder 1: %s, classe=%g\n", w.state.cls.c_str(),
                        hh ? w.lookOf(*hh).name.c_str() : "-", w.skillInSlot(0) ? w.skillInSlot(0)->name.c_str() : "-",
                        w.state.globals["classe"]);
            if (w.state.cls != "mage" || !hh || hh->lookType < 0) ++bad;
        }
    }
    // Etapa 4: chefe da 1-10 (Golem Ancião) com o herói no nível 12; a missão da Ivy conclui.
    for (auto& sc : p["scenes"].items()) {
        if (sc.getStr("name") != "Bosque Sussurrante 1-10") continue;
        World w;
        w.init(p, dir, true, err);
        w.state.quests["ivy1"] = 1;
        w.loadScene(sc.getStr("id"), err);
        w.gainExp(5000);
        w.update(1.f / 60);
        int heroUid = -1;
        for (auto& hi : w.instances) if (w.types[(size_t)hi.type].isPlayer()) heroUid = hi.uid;
        int bossUid = -1;
        for (auto& e : w.instances) if (w.types[(size_t)e.type].rpgEnemy && w.types[(size_t)e.type].rpgE.boss) bossUid = e.uid;
        // vai direto ao chefe
        if (Instance* b = w.findInstance(bossUid)) if (Instance* h = w.findInstance(heroUid)) { h->x = b->x - 120; h->y = b->y; }
        bool warned = false, shot = false;
        int frames = 0;
        float minHp = 1e9f;
        for (int f = 0; f < 60 * 120 && w.findInstance(bossUid); ++f, ++frames) {
            Instance* h = w.findInstance(heroUid);
            Instance* b = w.findInstance(bossUid);
            if (!h || !b) break;
            float dx = b->x - h->x;
            bool close = std::fabs(dx) < 40;
            w.setInput(In_Right, dx > 20);
            w.setInput(In_Left, dx < -20);
            w.setInput(In_Attack, close && (f % 12) < 2);
            w.setInput(In_Skill1, close && (f % 60) == 5);
            w.setInput(In_Skill4, close && (f % 200) == 9);
            for (auto& fx : w.skillFx) if (fx.warn) warned = true;
            w.update(1.f / 60);
            if ((h = w.findInstance(heroUid))) { minHp = std::min(minHp, h->hp); if (h->hp < h->maxHp * 0.3f) h->hp = h->maxHp; }
            if (!shot && warned) {
                shot = true;
                w.setViewport(960, 540);
                DrawList dl;
                RenderOptions opt;
                buildSceneDrawList(w, w.camera, 960, 540, opt, dl);
                std::vector<uint8_t> px;
                sr.render(dl, 960, 540, px);
                writePng(out + "/chefe.png", 960, 540, px.data());
            }
        }
        for (int i = 0; i < 10; ++i) w.update(1.f / 60);
        std::printf("chefe 1-10: derrotado %s em %.0f s, aviso visto %s, missão ivy1 %d, nível %d, música %s\n",
                    w.findInstance(bossUid) ? "NÃO" : "sim", frames / 60.f, warned ? "sim" : "não", w.state.quests["ivy1"],
                    w.state.level, w.music.empty() ? "-" : w.music.substr(w.music.rfind('/') + 1).c_str());
        if (w.findInstance(bossUid) || !warned || w.state.quests["ivy1"] != 2 || w.music.empty()) ++bad;
    }
    {   // Mapa do mundo: começa com a 1-1; vencer a 1-1 libera a 1-2; vencer a 1-10 libera a região 2.
        World w;
        w.init(p, dir, true, err);
        w.loadScene(p["settings"].getStr("startScene"), err);
        w.update(1.f / 60);
        w.startDialog("dlg_mapa");
        auto ch = w.dialogChoiceTexts();
        size_t regions = ch.size();
        w.dialogAdvance(1);   // região 1
        size_t s1 = w.dialogChoiceTexts().size();
        w.state.globals["venceu_s01"] = 1;
        w.state.globals["venceu_s10"] = 1;
        w.startDialog("dlg_mapa");
        size_t regions2 = w.dialogChoiceTexts().size();
        w.dialogAdvance(1);
        size_t s2 = w.dialogChoiceTexts().size();
        w.dialogAdvance(1);   // fase 1-2
        for (int i = 0; i < 60; ++i) w.update(1.f / 60);
        std::printf("mapa: regiões %zu -> %zu, fases da região 1 %zu -> %zu, foi para %s\n", regions, regions2, s1, s2,
                    w.sceneName.c_str());
        if (!(regions2 == regions + 1 && s2 == s1 + 1 && w.sceneName == "Bosque Sussurrante 1-2")) ++bad;
    }
    // O editor abre o projeto (validação completa).
    Editor ed;
    ed.setViewport(1280, 800, 2);
    if (!ed.openProject(dir, err)) { std::printf("editor recusou: %s\n", err.c_str()); ++bad; }
    else std::printf("editor abriu: %d fases\n", (int)ed.project().get("scenes").size());
    return bad;
}
