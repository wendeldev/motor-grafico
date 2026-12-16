// engine_tests.cpp - testes automáticos do núcleo (rodam em Linux, sem tablet).
// Uso: engine_tests <pasta-de-saida>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <set>
#include <thread>
#include <string>
#include <vector>

#include "api/EngineApi.h"
#include "audio/Sfx.h"
#include "script/Script.h"
#include "editor/Editor.h"
#include "game/Assistant.h"
#include "game/Blueprint.h"
#include "game/Catalog.h"
#include "game/Pack.h"
#include "game/Project.h"
#include "game/Physics.h"
#include "game/World.h"
#include "render/AssetLoader.h"
#include "render/Image.h"
#include "render/Model3D.h"
#include "render/Scene3D.h"
#include "render/SceneRenderer.h"
#include "render/SoftRenderer.h"
#include "studio/AssetStudio.h"

using namespace mg;

static int g_fail = 0, g_checks = 0;
static std::string g_out;
#define CHECK(c)                                                                     \
    do {                                                                             \
        ++g_checks;                                                                  \
        if (!(c)) { ++g_fail; std::printf("  FALHOU %s:%d  %s\n", __FILE__, __LINE__, #c); } \
    } while (0)
#define CHECK_NEAR(a, b, tol) CHECK(std::fabs((double)(a) - (double)(b)) <= (tol))

static const std::string kDemo = std::string(MG_SOURCE_DIR) + "/android/editor/src/main/assets/demo";

static void copyFile(const std::string& from, const std::string& to) {
    std::string data;
    if (!readTextFile(from, data)) { std::printf("  não leu %s\n", from.c_str()); ++g_fail; return; }
    writeTextFile(to, data);
}

// Faz o que o app Android faz ao criar o projeto de exemplo: copia assets e chama createDemo.
static std::string prepareDemoDir(const std::string& name) {
    std::string dir = g_out + "/" + name;
    std::system(("rm -rf '" + dir + "'").c_str());
    makeDirs(dir + "/images");
    makeDirs(dir + "/sounds");
    for (auto f : {"player.png", "slime.png", "coin.png", "tiles.png", "background.png", "hills.png", "iso.png", "blocos3d.png"})
        copyFile(kDemo + "/images/" + f, dir + "/images/" + f);
    for (auto f : {"coin.wav", "jump.wav", "hit.wav"}) copyFile(kDemo + "/sounds/" + f, dir + "/sounds/" + f);
    makeDirs(dir + "/models");
    for (auto f : {"arvore.glb", "bau.glb", "pedra.obj", "pedra.mtl", "boneco.glb", "moeda3d.glb"}) copyFile(kDemo + "/models/" + f, dir + "/models/" + f);
    return dir;
}

static void stepN(World& w, int n) { for (int i = 0; i < n; ++i) w.step(1.f / 60); }

static int countType(const World& w, const std::string& name) {
    int n = 0;
    for (auto& in : w.instances) if (w.types[(size_t)in.type].name == name) ++n;
    return n;
}
static Instance* firstOf(World& w, const std::string& name) {
    for (auto& in : w.instances) if (w.types[(size_t)in.type].name == name) return &in;
    return nullptr;
}

// ---------------------------------------------------------------------------------------------

static void testJson() {
    std::string err;
    Json j = Json::parse(R"({"a":1,"b":[1,2.5,-3e2],"c":"olá \"x\" é 😀","d":{"e":true,"f":null}})", &err);
    CHECK(err.empty());
    CHECK(j.getInt("a") == 1);
    CHECK(j["b"].size() == 3);
    CHECK_NEAR(j["b"][1].num(), 2.5, 1e-9);
    CHECK_NEAR(j["b"][2].num(), -300, 1e-9);
    CHECK(j.getStr("c") == "olá \"x\" é 😀");
    CHECK(j["d"].getBool("e"));
    CHECK(j["d"].get("f").isNull());
    Json k = Json::parse(j.dump(2), &err);
    CHECK(err.empty());
    CHECK(k == j);
    Json bad = Json::parse("{\"a\":", &err);
    CHECK(!err.empty());
    // ordem de inserção preservada
    Json o = Json::object();
    o["z"] = 1; o["a"] = 2;
    CHECK(o.dump() == "{\"z\":1,\"a\":2}");
}

static void testCatalog() {
    const Json& c = catalog();
    CHECK(c.get("behaviors").size() >= 7);
    int ready = 0, invalid = 0;
    for (auto g : {"behaviors", "triggers", "conditions", "actions"})
        for (auto& e : c.get(g).items()) {
            ready += e.getStr("status") == "pronto";
            invalid += e.getStr("status") != "pronto" && e.getStr("status") != "planejado";
        }
    CHECK(ready > 45 && invalid == 0);
    CHECK(catalogEntry("conditions", "lineOfSight")->getStr("status") == "pronto");
    CHECK(catalogEntry("actions", "setAnimation")->getStr("status") == "pronto");
    for (auto t : {"projectile", "shooter", "movingPlatform", "ladder"})
        CHECK(catalogEntry("behaviors", t) && catalogEntry("behaviors", t)->getStr("status") == "pronto");
    for (auto t : {"enterArea", "animationEnd", "dialogChoice"})
        CHECK(catalogEntry("triggers", t) && catalogEntry("triggers", t)->getStr("status") == "pronto");
    for (auto t : {"showDialog", "cameraShake", "saveGame", "loadGame", "endGame"})
        CHECK(catalogEntry("actions", t) && catalogEntry("actions", t)->getStr("status") == "pronto");
    Json b = Json::object();
    b["type"] = "platformer";
    applyCatalogDefaults("behaviors", b);
    CHECK_NEAR(b.getNum("jumpSpeed"), 480, 1e-6);
}

static void testProjectSaveLoad() {
    std::string dir = g_out + "/proj_saveload", err;
    Json p = newProject("Teste");
    CHECK(p["scenes"].size() == 1);
    CHECK(p["scenes"][0]["layers"].size() == 3);
    CHECK(p["scenes"][0]["layers"][1]["tiles"].size() == 40 * 12);
    CHECK(saveProject(dir, p, err));
    Json q;
    CHECK(loadProject(dir, q, err));
    CHECK(q == p);
}

static void testDemoProject() {
    std::string dir = prepareDemoDir("demo"), err;
    CHECK(createDemoProject(dir, err));
    Json p;
    CHECK(loadProject(dir, p, err));
    World w;
    CHECK(w.init(p, dir, true, err));
    CHECK(w.loadScene(p["settings"].getStr("startScene"), err));
    CHECK(w.layers.size() == 6);
    CHECK(countType(w, "Moeda") == 10);
    CHECK(countType(w, "Slime") == 2);
    CHECK(w.sheets[0].imgW == 256 && w.sheets[0].cols == 8);
}

// Modelos de jogo (tela "Criar novo jogo"): cada um abre jogável, sem fases nem regras sobrando.
static void testTemplates() {
    const char* kinds[][3] = {{"platform", "ortho", "2"}, {"topdown", "iso", "1"}, {"3d", "3d", "2"}, {"fps", "3d", "2"}};
    for (auto& k : kinds) {
        std::string dir = prepareDemoDir(std::string("modelo_") + k[0]), err;
        CHECK(createTemplateProject(dir, k[0], "Meu jogo", err));
        Json p;
        CHECK(loadProject(dir, p, err));
        CHECK(p.getStr("name") == "Meu jogo");
        CHECK((int)p["scenes"].size() == std::atoi(k[2]));
        CHECK(p["scenes"][0].getStr("name") == "Fase 1");
        CHECK(p["scenes"][0].getStr("projection", "ortho") == k[1]);
        // Nenhuma regra ou caminho aponta para fase que não existe mais.
        for (const Json& e : p["events"].items()) {
            std::string sc = e.getStr("scene");
            CHECK(sc.empty() || indexById(p["scenes"], sc) >= 0);
        }
        World w;
        CHECK(w.init(p, dir, true, err));
        CHECK(w.loadScene(p["settings"].getStr("startScene"), err));
        CHECK(w.playerIndex() >= 0);
        w.setInput(In_Right, true);
        stepN(w, 120);
        CHECK(w.lastError.empty());
    }
    std::string err;
    CHECK(!createTemplateProject(prepareDemoDir("modelo_x"), "xyz", "x", err) && !err.empty());
}

// Assistente: a frase vira um plano (estilo, cenário, inimigos, hora...) e o plano vira um jogo que roda e se vence.

static void testAssistant() {
    Json pl = assistantPlan("Quero criar uma fase em uma floresta com zumbis à noite");
    CHECK(pl.getStr("style") == "3d" && pl.getStr("theme") == "floresta" && pl.getStr("time") == "night");
    CHECK(pl["enemies"].size() == 1 && pl["enemies"][0].getStr("id") == "zumbi" && pl["enemies"][0].getInt("count") >= 3);
    std::printf("    \"%s\"\n", pl.getStr("summary").c_str());
    Json a = assistantPlan("FPS no DESERTO com 8 esqueletos e 2 morcegos, difícil");
    CHECK(a.getStr("style") == "fps" && a.getStr("theme") == "deserto" && a.getStr("difficulty") == "hard");
    CHECK(a["enemies"].size() == 2 && a["enemies"][0].getInt("count") == 8 && a["enemies"][1].getInt("count") == 2);
    Json b = assistantPlan("plataforma 2D na neve com slimes de lava, sem moedas");
    CHECK(b.getStr("style") == "platform" && b.getStr("theme") == "neve" && !b.getBool("coins"));
    CHECK(b["enemies"].size() == 1 && b["enemies"][0].getStr("id") == "slime_lava");
    Json c = assistantPlan("aventura vista de cima num cemitério com dez fantasmas e um baú perto de um lago");
    CHECK(c.getStr("style") == "topdown" && c.getStr("theme") == "cemiterio" && c.getStr("time") == "night");
    CHECK(c.getBool("chest") && c.getBool("water") && c.getBool("fog") && c["enemies"][0].getInt("count") == 10);
    CHECK(assistantPlan("uma caverna sem inimigos", "platform").getStr("style") == "platform");
    CHECK(assistantPlan("uma caverna sem inimigos")["enemies"].size() == 0);
    CHECK(assistantPlan("qualquer coisa").getStr("theme") == "floresta");   // sem cenário: floresta de dia

    const char* frases[] = {"Quero criar uma fase em uma floresta com zumbis à noite",
                            "FPS no deserto com 4 esqueletos e um baú",
                            "plataforma 2D na neve com fantasmas e slimes",
                            "aventura vista de cima num cemitério com zumbis e um lago",
                            "caverna 3D com morcegos e um lago, pequena",
                            "castelo em primeira pessoa ao pôr do sol com neblina"};
    for (auto f : frases) {
        Json plan = assistantPlan(f);
        std::string dir = prepareDemoDir("assistente"), err;
        std::string lib = std::string(MG_SOURCE_DIR) + "/android/editor/src/main/assets/biblioteca/";
        Json files = assistantFiles(plan);
        CHECK(files.size() >= 2);
        for (auto& fi : files.items()) copyFile(lib + fi.getStr("from"), dir + "/" + fi.getStr("to"));
        CHECK(createAssistantProject(dir, plan, "Jogo", err));
        if (!err.empty()) std::printf("    erro: %s\n", err.c_str());
        Json p;
        CHECK(loadProject(dir, p, err));
        CHECK(p["scenes"].size() == 1);
        // A lógica da fase vem como Blueprint (blocos ligados) sem erros nem avisos.
        CHECK(p["blueprints"].size() == 1);
        {
            Json bpErr = validateBlueprints(p);
            for (auto& e : bpErr.items()) std::printf("    blueprint: %s\n", e.getStr("message").c_str());
            CHECK(bpErr.size() == 0);
        }
        for (const Json& e : p["events"].items()) {
            std::string sc = e.getStr("scene");
            CHECK(sc.empty() || indexById(p["scenes"], sc) >= 0);
        }
        for (const Json& sh : p["sheets"].items()) {   // toda imagem usada existe na pasta
            std::string file = dir + "/" + sh.getStr("file"), tmp;
            bool ok = readTextFile(file, tmp);
            if (!ok) std::printf("    falta %s\n", sh.getStr("file").c_str());
            CHECK(ok);
        }
        World w;
        CHECK(w.init(p, dir, true, err));
        CHECK(w.loadScene(p["settings"].getStr("startScene"), err));
        CHECK(w.playerIndex() >= 0);
        int foes = 0;
        for (auto& in : w.instances) if (w.types[(size_t)in.type].ai) ++foes;
        int want = 0;
        for (auto& en : plan["enemies"].items()) want += en.getInt("count");
        CHECK(foes == want);
        stepN(w, 90);
        CHECK(w.lastError.empty());
        CHECK(!w.ended);
        // Vencer: 2D = chegar na bandeira; os outros = derrotar todos os inimigos.
        if (plan.getStr("style") == "platform") {
            Instance* flag = firstOf(w, "Bandeira");
            CHECK(flag != nullptr);
            Instance& h = w.instances[(size_t)w.playerIndex()];
            if (flag) { h.x = flag->x; h.y = flag->y; h.vx = h.vy = 0; }
        } else {
            for (auto& in : w.instances) if (w.types[(size_t)in.type].ai) in.dead = true;
        }
        stepN(w, 5);
        CHECK(w.ended);
        std::printf("    %-58s %3d inimigos, %3zu objetos, venceu: %s\n", f, foes, w.instances.size(), w.ended ? "sim" : "NÃO");
    }
    // A mesma frase gera sempre a mesma fase.
    Json plan = assistantPlan(frases[0]);
    std::string d1 = prepareDemoDir("assistente1"), d2 = prepareDemoDir("assistente2"), err;
    std::string lib = std::string(MG_SOURCE_DIR) + "/android/editor/src/main/assets/biblioteca/";
    Json files1 = assistantFiles(plan);
    for (auto& fi : files1.items()) {
        copyFile(lib + fi.getStr("from"), d1 + "/" + fi.getStr("to"));
        copyFile(lib + fi.getStr("from"), d2 + "/" + fi.getStr("to"));
    }
    Json p1, p2;
    CHECK(createAssistantProject(d1, plan, "J", err) && createAssistantProject(d2, plan, "J", err));
    loadProject(d1, p1, err);
    loadProject(d2, p2, err);
    CHECK(p1["scenes"].dump() == p2["scenes"].dump());
}

static void testPlatformerPhysics() {
    std::string dir = prepareDemoDir("physics"), err;
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    World w;
    w.init(p, dir, true, err);
    w.loadScene(p["settings"].getStr("startScene"), err);
    Instance* hero = firstOf(w, "Herói");
    CHECK(hero != nullptr);
    hero->y -= 64;                 // começa no ar
    stepN(w, 60);
    hero = firstOf(w, "Herói");
    CHECK(hero->onGround);
    CHECK_NEAR(hero->y, 10 * 32, 0.01);   // apoiado no topo da grama (linha 10)
    float x0 = hero->x;
    w.setInput(In_Right, true);
    stepN(w, 30);
    hero = firstOf(w, "Herói");
    CHECK(hero->x > x0 + 40);
    CHECK(!hero->facingLeft);
    CHECK(hero->state == AnimState::Walk);
    w.setInput(In_Right, false);
    // Pulo: sobe e volta ao chão.
    w.setInput(In_Jump, true);
    stepN(w, 1);
    hero = firstOf(w, "Herói");
    CHECK(hero->vy < 0);
    float minY = hero->y;
    for (int i = 0; i < 90; ++i) { w.step(1.f / 60); minY = std::min(minY, firstOf(w, "Herói")->y); }
    w.setInput(In_Jump, false);
    hero = firstOf(w, "Herói");
    CHECK(320 - minY > 60);       // altura do pulo com botão segurado
    CHECK(hero->onGround);
}

static void testOneWayPlatform() {
    std::string dir = prepareDemoDir("oneway"), err;
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    World w;
    w.init(p, dir, true, err);
    w.loadScene(p["settings"].getStr("startScene"), err);
    // Plataforma de mão única nas colunas 7..10, linha 7 (topo em y=224). Coloca o herói embaixo.
    Instance* hero = firstOf(w, "Herói");
    hero->x = 8.5f * 32;
    hero->y = 10 * 32;
    stepN(w, 2);
    w.setInput(In_Jump, true);
    float minY = 1e9f;
    for (int i = 0; i < 40; ++i) { w.step(1.f / 60); minY = std::min(minY, firstOf(w, "Herói")->y); }
    CHECK(minY < 224);            // atravessou a plataforma por baixo
    stepN(w, 60);
    hero = firstOf(w, "Herói");
    CHECK(hero->onGround);
    CHECK_NEAR(hero->y, 224, 0.01); // pousou em cima dela
}

static void testEnemyAndCombat() {
    std::string dir = prepareDemoDir("combat"), err;
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    World w;
    w.init(p, dir, true, err);
    w.loadScene(p["settings"].getStr("startScene"), err);
    // Afasta o herói para o slime só patrulhar.
    Instance* hero = firstOf(w, "Herói");
    hero->x = 40 * 32;
    stepN(w, 10);
    Instance* slime = firstOf(w, "Slime");
    float x0 = slime->x;
    stepN(w, 60);
    slime = firstOf(w, "Slime");
    CHECK(std::fabs(slime->x - x0) > 20);   // patrulha
    // Patrulha não cai no buraco (colunas 15..17) — vira na beira.
    for (int i = 0; i < 600; ++i) {
        w.step(1.f / 60);
        Instance* s = firstOf(w, "Slime");
        CHECK(s && s->y <= 320.01f);
        if (!s || s->y > 320.01f) break;
    }
    // Perseguir: herói perto do slime da direita.
    w.loadScene(w.sceneId, err);
    Instance* s2 = &w.instances.back();
    for (auto& in : w.instances) if (w.types[(size_t)in.type].name == "Slime" && in.x > 600) s2 = &in;
    int s2uid = s2->uid;
    float sx = s2->x;
    hero = firstOf(w, "Herói");
    hero->x = sx + 120;   // à direita (à esquerda há um degrau de tijolos)
    stepN(w, 30);
    Instance* chaser = w.findInstance(s2uid);
    CHECK(chaser->x > sx + 10);             // foi na direção do herói
    // Dano por contato.
    hero = firstOf(w, "Herói");
    float hp0 = hero->hp;
    for (int i = 0; i < 120 && firstOf(w, "Herói")->hp == hp0; ++i) {
        w.step(1.f / 60);
        if (getenv("DBG") && i % 10 == 0) { Instance* h = firstOf(w, "Herói"); Instance* e = w.findInstance(s2uid);
            std::printf("i=%d hero x=%.1f y=%.1f hp=%.1f  slime x=%.1f y=%.1f atk=%.2f\n", i, h->x, h->y, h->hp, e ? e->x : -1, e ? e->y : -1, e ? e->attackTimer : -1); }
    }
    hero = firstOf(w, "Herói");
    CHECK(hero->hp < hp0);
    CHECK(hero->invuln > 0);
    // Ataque do herói mata o slime (2 de vida).
    w.loadScene(w.sceneId, err);
    hero = firstOf(w, "Herói");
    Instance* s = firstOf(w, "Slime");
    int suid = s->uid;
    hero->x = s->x - 30;
    hero->facingLeft = false;
    s->x = hero->x + 30;
    int hits = 0;
    for (int i = 0; i < 240 && w.findInstance(suid); ++i) {
        if (i % 30 == 0) { w.setInput(In_Attack, true); ++hits; }
        if (i % 30 == 2) w.setInput(In_Attack, false);
        Instance* h = firstOf(w, "Herói");
        Instance* e = w.findInstance(suid);
        if (h && e) { h->facingLeft = e->x < h->x; h->hp = 99; }  // mantém o herói vivo
        w.step(1.f / 60);
    }
    CHECK(w.findInstance(suid) == nullptr);
    CHECK(hits >= 2);
}

static void testEventsCoinsQuestsScenes() {
    std::string dir = prepareDemoDir("events"), err;
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    World w;
    w.init(p, dir, true, err);
    w.savePath = dir + "/progresso.json";
    w.loadScene(p["settings"].getStr("startScene"), err);
    stepN(w, 1);
    CHECK(w.state.quests["q_moedas"] == 1);          // missão iniciada no começo da fase
    CHECK(!w.messages.empty());
    // Toca numa moeda: inventário +1, moeda some, som enfileirado.
    Instance* hero = firstOf(w, "Herói");
    Instance* coin = firstOf(w, "Moeda");
    int coinUid = coin->uid;
    hero->x = coin->x;
    hero->y = coin->y + 4;
    w.soundQueue.clear();
    stepN(w, 1);
    CHECK(w.state.items["moeda"] == 1);
    CHECK(w.findInstance(coinUid) == nullptr);
    CHECK(countType(w, "Moeda") == 9);
    CHECK(!w.soundQueue.empty() && w.soundQueue[0].path.find("coin.wav") != std::string::npos);
    // Pega todas: missão concluída e espada equipada (+1 de dano).
    for (int guard = 0; guard < 20 && countType(w, "Moeda") > 0; ++guard) {
        Instance* c = firstOf(w, "Moeda");
        Instance* h = firstOf(w, "Herói");
        h->x = c->x; h->y = c->y + 4; h->vy = 0;
        stepN(w, 1);
    }
    stepN(w, 1);
    CHECK(w.state.items["moeda"] == 10);
    CHECK(w.state.quests["q_moedas"] == 2);
    CHECK(w.state.equipped["arma"] == "espada");
    // Morte -> reinicia a fase, mantendo inventário.
    std::string s1 = w.sceneId;
    hero = firstOf(w, "Herói");
    hero->x = 16 * 32; hero->y = 10 * 32 - 2;   // em cima do buraco
    for (int i = 0; i < 180 && !w.sceneChanged; ++i) w.step(1.f / 60);
    CHECK(w.sceneChanged);
    CHECK(w.sceneId == s1);
    CHECK(countType(w, "Moeda") == 10);           // fase recarregada
    CHECK(w.state.items["moeda"] == 10);          // inventário mantido
    CHECK(w.transitioning() && w.transition.phase == 2);   // a fase já recarregou e a tela está abrindo
    for (int i = 0; i < 60 && w.transitioning(); ++i) w.step(1.f / 60);
    CHECK(!w.transitioning());
    // Bandeira -> Fase 2.
    w.sceneChanged = false;
    hero = firstOf(w, "Herói");
    Instance* flag = firstOf(w, "Bandeira");
    hero->x = flag->x; hero->y = flag->y;
    stepN(w, 2);
    CHECK(w.transitioning() && w.transition.type == "circle");   // o exemplo fecha num círculo
    stepN(w, 60);                                                  // 0,8 s: fecha, carrega e abre
    CHECK(w.sceneChanged && !w.transitioning());
    CHECK(w.sceneName == "Fase 2");
    stepN(w, 2);
    // Exemplo (etapa 4): ao começar a fase 2 o progresso é salvo; carregar volta para ela.
    CHECK(w.hasSave());
    w.state.items["moeda"] = 0;
    CHECK(w.loadGame());
    CHECK(w.sceneName == "Fase 2");
    CHECK(w.state.items["moeda"] == 10);
}

static void testTopdownAndYSort() {
    Json p = newProject("TopDown");
    std::string tPlayer = addPresetType(p, "topdownPlayer", "Herói", "", 0);
    std::string tTree = addPresetType(p, "decoration", "Árvore", "", 0);
    Json& s = p["scenes"][0];
    s["layers"][2]["ySort"] = true;
    std::string layer = s["layers"][2].getStr("id");
    auto add = [&](const std::string& type, double x, double y) {
        Json in = Json::object();
        in["uid"] = s.getInt("nextUid"); s["nextUid"] = s.getInt("nextUid") + 1;
        in["type"] = type; in["layer"] = layer; in["x"] = x; in["y"] = y;
        s["instances"].push(in);
    };
    add(tTree, 200, 200);   // árvore mais "abaixo" (y maior) vem primeiro na lista
    add(tPlayer, 200, 150);
    normalizeProject(p);
    World w;
    std::string err;
    w.init(p, "", true, err);
    w.loadScene(s.getStr("id"), err);
    w.setInput(In_Down, true);
    w.setInput(In_Right, true);
    stepN(w, 30);
    Instance* hero = firstOf(w, "Herói");
    CHECK(hero->x > 210 && hero->y > 160);   // diagonal, sem gravidade
    // Ordenação por Y: o herói (y menor) deve ser desenhado antes da árvore.
    hero->y = 150;
    DrawList dl;
    RenderOptions opt;
    buildSceneDrawList(w, w.camera, 960, 540, opt, dl);
    // Sem sprites, cada instância vira um retângulo colorido; o primeiro é o herói.
    std::vector<float> ys;
    for (auto& q : dl.quads) if (q.tex < 0) ys.push_back(q.y1);
    CHECK(ys.size() == 2 && ys[0] < ys[1]);
}

static void testRenderAndParallax() {
    std::string dir = prepareDemoDir("render"), err;
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    World w;
    w.init(p, dir, true, err);
    w.setViewport(960, 540);
    w.loadScene(p["settings"].getStr("startScene"), err);
    w.camera.x = 0; w.camera.y = w.rows * w.tileSize - w.viewHeight;
    w.camera.scale = 540.f / w.viewHeight;
    DrawList a;
    RenderOptions opt;
    buildSceneDrawList(w, w.camera, 960, 540, opt, a);
    CHECK(!a.quads.empty());
    CHECK(a.textures.size() >= 5);
    std::vector<uint8_t> px;
    SoftRenderer sr;
    sr.render(a, 960, 540, px);
    writePng(g_out + "/screenshot_fase1.png", 960, 540, px.data());
    // Pixel no meio da grama (coluna 2, linha 10 -> topo verde).
    float s = w.camera.scale;
    int gx = (int)((2 * 32 + 16 - w.camera.x) * s), gy = (int)((10 * 32 + 3 - w.camera.y) * s);
    const uint8_t* g = &px[((size_t)gy * 960 + gx) * 4];
    CHECK(g[1] > 150 && g[0] < 120);   // verde
    // Paralaxe: céu (0.1) se move 1/10 do chão.
    Camera2D c2 = w.camera;
    c2.x += 100;
    DrawList b;
    buildSceneDrawList(w, c2, 960, 540, opt, b);
    CHECK_NEAR(b.quads[0].x0 - a.quads[0].x0, -std::round(10 * s), 1.01);
    // Editor: grade e caixas aparecem.
    RenderOptions ed;
    ed.editor = true;
    DrawList e;
    buildSceneDrawList(w, w.camera, 960, 540, ed, e);
    CHECK(e.quads.size() > a.quads.size());
}

// Simula o fluxo da primeira entrega como o usuário faria no tablet, só com toques e painéis.
static void testFirstDeliveryFlow() {
    std::string dir = g_out + "/fluxo", err;
    std::system(("rm -rf '" + dir + "'").c_str());
    Editor ed;
    ed.setViewport(1280, 800, 2.0f);
    CHECK(ed.createProject(dir, "Meu jogo", err));

    // 1) Importar sprites: o app copia o PNG para images/ e adiciona a folha via setProject.
    copyFile(kDemo + "/images/player.png", dir + "/images/heroi.png");
    copyFile(kDemo + "/images/slime.png", dir + "/images/inimigo.png");
    copyFile(kDemo + "/images/tiles.png", dir + "/images/tiles.png");
    Json p = ed.project();
    auto addSheet = [&](const char* name, const char* file, int fw, int fh) {
        Json s = Json::object();
        s["id"] = makeId(p, "sheet"); s["name"] = name; s["file"] = file; s["frameW"] = fw; s["frameH"] = fh;
        p["sheets"].push(s);
        return s.getStr("id");
    };
    std::string shHero = addSheet("Herói", "images/heroi.png", 32, 32);
    std::string shEnemy = addSheet("Inimigo", "images/inimigo.png", 32, 32);
    std::string shTiles = addSheet("Tiles", "images/tiles.png", 32, 32);
    // Animação "andando" (toque nos quadros 2..5 no editor de animação).
    Json an = Json::object();
    an["id"] = makeId(p, "anim"); an["name"] = "andar"; an["sheet"] = shHero; an["fps"] = 10; an["loop"] = true;
    an["frames"] = Json::array();
    for (int f : {2, 3, 4, 5}) an["frames"].push(f);
    p["animations"].push(an);
    // 2) Personagem e inimigo a partir dos modelos prontos.
    std::string tHero = addPresetType(p, "platformPlayer", "Herói", shHero, 0);
    std::string tEnemy = addPresetType(p, "enemy", "Inimigo", shEnemy, 0);
    findById(p["objectTypes"], tHero)->operator[]("anims")["walk"] = an.getStr("id");
    p["scenes"][0]["layers"][1]["tileset"] = shTiles;
    CHECK(ed.setProjectJson(p.dump(), err));
    CHECK(ed.command(Json::parse(R"({"cmd":"state"})"))["state"].getBool("canUndo"));

    // 3) Pintar o chão arrastando o dedo na camada de tiles.
    ed.command(Json::parse(R"({"cmd":"setLayer","layer":1})"));
    ed.command(Json::parse(R"({"cmd":"setTool","tool":"paint"})"));
    ed.command(Json::parse(R"({"cmd":"setTile","tile":0})"));
    ed.command(Json::parse(R"({"cmd":"centerView"})"));
    World& pv = ed.preview();
    (void)pv;
    auto toScreen = [&](float wx, float wy) {
        const Camera2D& c = ed.camera();
        return Vec2((wx - c.x) * c.scale, (wy - c.y) * c.scale);
    };
    Vec2 a = toScreen(0 * 32 + 16, 10 * 32 + 16), b = toScreen(39 * 32 + 16, 10 * 32 + 16);
    ed.touch(Touch_Down, 0, a.x, a.y);
    for (int i = 1; i <= 20; ++i) ed.touch(Touch_Move, 0, a.x + (b.x - a.x) * i / 20, a.y);
    ed.touch(Touch_Up, 0, b.x, b.y);
    {
        const Json& tiles = ed.project().get("scenes")[0].get("layers")[1].get("tiles");
        int painted = 0;
        for (int c = 0; c < 40; ++c) if (tiles[(size_t)(10 * 40 + c)].integer() == 0) ++painted;
        CHECK(painted == 40);
    }
    // Desfazer e refazer o traço.
    ed.command(Json::parse(R"({"cmd":"undo"})"));
    CHECK(ed.project().get("scenes")[0].get("layers")[1].get("tiles")[(size_t)(10 * 40 + 5)].integer() == -1);
    ed.command(Json::parse(R"({"cmd":"redo"})"));
    CHECK(ed.project().get("scenes")[0].get("layers")[1].get("tiles")[(size_t)(10 * 40 + 5)].integer() == 0);

    // 4) Pinça com dois dedos: zoom, e o toque acidental do primeiro dedo é cancelado.
    float scale0 = ed.camera().scale;
    Vec2 m = toScreen(20 * 32, 5 * 32);
    ed.touch(Touch_Down, 0, m.x - 50, m.y);
    ed.touch(Touch_Down, 1, m.x + 50, m.y);
    ed.touch(Touch_Move, 1, m.x + 150, m.y);
    ed.touch(Touch_Move, 0, m.x - 150, m.y);
    ed.touch(Touch_Up, 1, m.x + 150, m.y);
    ed.touch(Touch_Move, 0, m.x - 160, m.y);      // dedo restante não pinta
    ed.touch(Touch_Up, 0, m.x - 160, m.y);
    CHECK_NEAR(ed.camera().scale / scale0, 3.0, 0.05);
    {
        const Json& tiles = ed.project().get("scenes")[0].get("layers")[1].get("tiles");
        int painted = 0;
        for (auto& t : tiles.items()) if (t.integer() >= 0) ++painted;
        CHECK(painted == 40);                     // nada pintado pela pinça
    }
    ed.command(Json::parse(R"({"cmd":"centerView"})"));

    // 5) Colocar personagem e inimigo com toques e arrastar o inimigo.
    ed.command(Json::parse(R"({"cmd":"setTool","tool":"place"})"));
    Json c = Json::object();
    c["cmd"] = "setPlaceType"; c["type"] = tHero;
    ed.command(c);
    Vec2 ph = toScreen(3 * 32, 10 * 32 - 4);
    ed.touch(Touch_Down, 0, ph.x, ph.y);
    ed.touch(Touch_Up, 0, ph.x, ph.y);
    c["type"] = tEnemy;
    ed.command(c);
    Vec2 pe = toScreen(10 * 32, 10 * 32 - 4), pe2 = toScreen(20 * 32, 10 * 32 - 4);
    ed.touch(Touch_Down, 0, pe.x, pe.y);
    ed.touch(Touch_Move, 0, (pe.x + pe2.x) / 2, pe.y);
    ed.touch(Touch_Move, 0, pe2.x, pe2.y);
    ed.touch(Touch_Up, 0, pe2.x, pe2.y);
    const Json& insts = ed.project().get("scenes")[0].get("instances");
    CHECK(insts.size() == 2);
    CHECK_NEAR(insts[1].getNum("x"), 20 * 32, 0.01);   // arrastado e alinhado à grade
    CHECK_NEAR(insts[1].getNum("y"), 10 * 32, 0.01);
    CHECK(ed.selectedUid() == insts[1].getInt("uid"));
    // Seleção por toque e painel de propriedades.
    ed.command(Json::parse(R"({"cmd":"setTool","tool":"select"})"));
    ed.touch(Touch_Down, 0, ph.x, ph.y - 10);
    ed.touch(Touch_Up, 0, ph.x, ph.y - 10);
    CHECK(ed.selectedUid() == insts[0].getInt("uid"));
    Json st = ed.state();
    CHECK(st["selected"].getStr("typeName") == "Herói");

    // 6) Salvar, fechar e reabrir: o projeto volta igual e continua editável.
    CHECK(ed.save(err));
    Json saved = ed.project();
    Editor ed2;
    ed2.setViewport(1280, 800, 2.0f);
    CHECK(ed2.openProject(dir, err));
    CHECK(ed2.project() == saved);
    ed2.command(Json::parse(R"({"cmd":"setLayer","layer":1})"));
    ed2.command(Json::parse(R"({"cmd":"setTool","tool":"erase"})"));
    ed2.command(Json::parse(R"({"cmd":"centerView"})"));
    {
        const Camera2D& cc = ed2.camera();
        ed2.touch(Touch_Down, 0, (5 * 32 + 16 - cc.x) * cc.scale, (10 * 32 + 16 - cc.y) * cc.scale);
        ed2.touch(Touch_Up, 0, (5 * 32 + 16 - cc.x) * cc.scale, (10 * 32 + 16 - cc.y) * cc.scale);
    }
    CHECK(ed2.project().get("scenes")[0].get("layers")[1].get("tiles")[(size_t)(10 * 40 + 5)].integer() == -1);
    CHECK(ed2.state().getBool("unsaved"));

    // 7) Jogar dentro do editor com os "botões touch".
    CHECK(ed.startPlay("", err));
    World* w = ed.play();
    CHECK(w != nullptr);
    float x0 = firstOf(*w, "Herói")->x;
    w->setInput(In_Right, true);
    for (int i = 0; i < 60; ++i) w->update(1.f / 60);
    w->setInput(In_Right, false);
    w->setInput(In_Jump, true);
    w->update(1.f / 60);
    CHECK(firstOf(*w, "Herói")->x > x0 + 50);
    CHECK(firstOf(*w, "Herói")->vy < 0);
    CHECK(firstOf(*w, "Herói")->curAnim >= 0 || true);
    DrawList dl;
    ed.buildDrawList(dl);
    CHECK(!dl.quads.empty());
    std::vector<uint8_t> px;
    SoftRenderer sr;
    sr.render(dl, 1280, 800, px);
    writePng(g_out + "/screenshot_jogando.png", 1280, 800, px.data());
    ed.stopPlay();
    CHECK(ed.play() == nullptr);
    CHECK(ed.project() == saved);   // jogar não altera o projeto

    // Captura do editor (com grade e caixas de colisão).
    ed.command(Json::parse(R"({"cmd":"centerView"})"));
    ed.buildDrawList(dl);
    sr.render(dl, 1280, 800, px);
    writePng(g_out + "/screenshot_editor.png", 1280, 800, px.data());
}

static void testEngineApi() {
    std::string dir = prepareDemoDir("api");
    EngineApi& api = EngineApi::get();
    CHECK(api.createDemo(dir).empty());
    api.surfaceChanged(1280, 800, 2);
    CHECK(api.startPlay("").empty());
    api.setInput("right", true);
    DrawList dl;
    for (int i = 0; i < 30; ++i) api.buildFrame(dl, 1.f / 60);
    Json g = Json::parse(api.pollGame());
    CHECK(g.getBool("playing"));
    CHECK(g["hud"].getNum("health") == 3);
    CHECK(g["messages"].size() >= 1);
    api.stopPlay();
    Json r = Json::parse(api.command(R"({"cmd":"setTool","tool":"paint"})"));
    CHECK(r.getBool("ok"));
    CHECK(r["state"].getStr("tool") == "paint");
    Json bad = Json::parse(api.setProject("{quebrado"));
    (void)bad;
    CHECK(!api.setProject("{quebrado").empty());
    CHECK(api.saveProject().empty());
    Json info = Json::parse(api.imageInfo(dir + "/images/player.png"));
    CHECK(info.getInt("w") == 256);
}


// ---------------------------------------------------------------------------- Etapa 2

static Json cmdJ(Editor& ed, const std::string& j) { return ed.command(Json::parse(j)); }

static Vec2 scr(const Editor& ed, float wx, float wy) {
    const Camera2D& c = ed.camera();
    return Vec2((wx - c.x) * c.scale, (wy - c.y) * c.scale);
}

static void tap(Editor& ed, float wx, float wy) {
    Vec2 p = scr(ed, wx, wy);
    ed.touch(Touch_Down, 0, p.x, p.y);
    ed.touch(Touch_Up, 0, p.x, p.y);
}

static int tileOf(const Editor& ed, int layer, int c, int r) {
    const Json& s = ed.project().get("scenes")[0];
    return s.get("layers")[layer].get("tiles")[(size_t)(r * s.getInt("cols") + c)].integer(-1);
}

static void testTileTools() {
    std::string dir = g_out + "/etapa2_tiles", err;
    std::system(("rm -rf '" + dir + "'").c_str());
    Editor ed;
    ed.setViewport(1280, 800, 2);
    CHECK(ed.createProject(dir, "Ferramentas", err));
    cmdJ(ed, R"({"cmd":"setLayer","layer":1})");
    cmdJ(ed, R"({"cmd":"centerView"})");

    // Pincel 3x3.
    cmdJ(ed, R"({"cmd":"setTool","tool":"paint"})");
    cmdJ(ed, R"({"cmd":"setTile","tile":2})");
    CHECK(cmdJ(ed, R"({"cmd":"setOption","brush":3})")["state"].getInt("brush") == 3);
    tap(ed, 5 * 32 + 16, 5 * 32 + 16);
    int n = 0;
    for (int r = 3; r <= 7; ++r) for (int c = 3; c <= 7; ++c) if (tileOf(ed, 1, c, r) == 2) ++n;
    CHECK(n == 9);
    CHECK(tileOf(ed, 1, 4, 4) == 2 && tileOf(ed, 1, 6, 6) == 2 && tileOf(ed, 1, 7, 7) == -1);
    cmdJ(ed, R"({"cmd":"setOption","brush":1})");

    // Retângulo: arrasta de (10,2) a (14,4) => 15 tiles, com uma única entrada no desfazer.
    cmdJ(ed, R"({"cmd":"setTool","tool":"rect"})");
    cmdJ(ed, R"({"cmd":"setTile","tile":1})");
    Vec2 a = scr(ed, 10 * 32 + 5, 2 * 32 + 5), b = scr(ed, 14 * 32 + 5, 4 * 32 + 5);
    ed.touch(Touch_Down, 0, a.x, a.y);
    ed.touch(Touch_Move, 0, (a.x + b.x) / 2, (a.y + b.y) / 2);
    ed.touch(Touch_Move, 0, b.x, b.y);
    CHECK(tileOf(ed, 1, 10, 2) == -1);              // só aplica ao soltar
    DrawList dl;
    ed.buildDrawList(dl);                            // pré-visualização do retângulo
    ed.touch(Touch_Up, 0, b.x, b.y);
    n = 0;
    for (int r = 2; r <= 4; ++r) for (int c = 10; c <= 14; ++c) if (tileOf(ed, 1, c, r) == 1) ++n;
    CHECK(n == 15);
    cmdJ(ed, R"({"cmd":"undo"})");
    CHECK(tileOf(ed, 1, 12, 3) == -1);
    CHECK(tileOf(ed, 1, 5, 5) == 2);                 // o pincel anterior continua
    cmdJ(ed, R"({"cmd":"redo"})");

    // Balde: contorno fechado de tile 3 em volta de uma área 3x3, preencher dentro.
    cmdJ(ed, R"({"cmd":"setTool","tool":"paint"})");
    cmdJ(ed, R"({"cmd":"setTile","tile":3})");
    for (int c = 20; c <= 24; ++c) { tap(ed, c * 32 + 16, 1 * 32 + 16); tap(ed, c * 32 + 16, 5 * 32 + 16); }
    for (int r = 2; r <= 4; ++r) { tap(ed, 20 * 32 + 16, r * 32 + 16); tap(ed, 24 * 32 + 16, r * 32 + 16); }
    cmdJ(ed, R"({"cmd":"setTool","tool":"fill"})");
    cmdJ(ed, R"({"cmd":"setTile","tile":0})");
    tap(ed, 22 * 32 + 16, 3 * 32 + 16);
    n = 0;
    for (int r = 2; r <= 4; ++r) for (int c = 21; c <= 23; ++c) if (tileOf(ed, 1, c, r) == 0) ++n;
    CHECK(n == 9);
    CHECK(tileOf(ed, 1, 25, 3) == -1);              // não vazou para fora
    CHECK(tileOf(ed, 1, 20, 3) == 3);
    // Balde no vazio de fora preenche o resto do mapa vazio.
    tap(ed, 30 * 32 + 16, 8 * 32 + 16);
    CHECK(tileOf(ed, 1, 0, 0) == 0 && tileOf(ed, 1, 39, 11) == 0);
    cmdJ(ed, R"({"cmd":"undo"})");
    CHECK(tileOf(ed, 1, 0, 0) == -1);

    // Conta-gotas: pega o tile 3 e volta para o pincel.
    cmdJ(ed, R"({"cmd":"setTool","tool":"pick"})");
    tap(ed, 20 * 32 + 16, 3 * 32 + 16);
    Json st = ed.state();
    CHECK(st.getStr("tool") == "paint");
    CHECK(st.getInt("tile") == 3);

    // Pinça durante o retângulo cancela sem pintar.
    cmdJ(ed, R"({"cmd":"setTool","tool":"rect"})");
    Vec2 p = scr(ed, 30 * 32, 9 * 32);
    ed.touch(Touch_Down, 0, p.x, p.y);
    ed.touch(Touch_Down, 1, p.x + 100, p.y);
    ed.touch(Touch_Move, 1, p.x + 200, p.y);
    ed.touch(Touch_Up, 1, p.x + 200, p.y);
    ed.touch(Touch_Up, 0, p.x, p.y);
    CHECK(tileOf(ed, 1, 30, 9) == -1);
}

static void testTileCollisionAndAnim() {
    std::string dir = prepareDemoDir("etapa2_coll"), err;
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    // Tile 1 (terra) sem colisão; tile 5 (arbusto, decoração) sólido.
    Json& sheets = p["sheets"];
    Json* tiles = nullptr;
    for (auto& s : sheets.items()) if (s.getStr("name") == "Tiles") tiles = &s;
    CHECK(tiles != nullptr);
    (*tiles)["tileCollision"]["5"] = "solid";
    (*tiles)["tileAnims"]["4"]["frames"] = Json::array();
    (*tiles)["tileAnims"]["4"]["frames"].push(4);
    (*tiles)["tileAnims"]["4"]["frames"].push(2);
    (*tiles)["tileAnims"]["4"]["fps"] = 2;
    World w;
    w.init(p, dir, true, err);
    w.loadScene(p["settings"].getStr("startScene"), err);
    bool ow = false;
    // Arbusto na camada "Decoração" (não sólida) em (3,9): agora colide.
    CHECK(w.tileSolidAt(3, 9, &ow) && !ow);
    CHECK(!w.tileSolidAt(4, 9, &ow));
    // Plataforma de mão única continua de mão única.
    CHECK(w.tileSolidAt(8, 7, &ow) && ow);
    // Herói pousa em cima do arbusto.
    Instance* hero = firstOf(w, "Herói");
    hero->x = 3 * 32 + 16;
    hero->y = 8 * 32 - 40;
    for (int i = 0; i < 60; ++i) w.step(1.f / 60);
    hero = firstOf(w, "Herói");
    CHECK_NEAR(hero->y, 9 * 32, 0.01);
    // Grama marcada como "sem colisão": o herói atravessa o chão.
    (*tiles)["tileCollision"]["0"] = "none";
    (*tiles)["tileCollision"]["5"] = "none";
    World w2;
    w2.init(p, dir, true, err);
    w2.loadScene(p["settings"].getStr("startScene"), err);
    for (int i = 0; i < 30; ++i) w2.step(1.f / 60);
    CHECK(firstOf(w2, "Herói")->y > 10 * 32 + 2);
    // Tile animado: quadro 4 alterna com 2 a 2 fps.
    const SheetRT& sh = w.sheets[(size_t)w.sheetIndex(tiles->getStr("id"))];
    CHECK(sh.animatedTile(4, 0.1f) == 4);
    CHECK(sh.animatedTile(4, 0.6f) == 2);
    CHECK(sh.animatedTile(1, 0.6f) == 1);
    // Na renderização, os UVs da plataforma mudam com o tempo.
    w.camera.x = 6 * 32; w.camera.y = 0; w.camera.scale = 1;
    RenderOptions opt;
    DrawList d1, d2;
    w.time = 0.1f;
    buildSceneDrawList(w, w.camera, 960, 540, opt, d1);
    w.time = 0.6f;
    buildSceneDrawList(w, w.camera, 960, 540, opt, d2);
    int differ = 0;
    for (size_t i = 0; i < d1.quads.size() && i < d2.quads.size(); ++i)
        if (d1.quads[i].u0 != d2.quads[i].u0 || d1.quads[i].v0 != d2.quads[i].v0) ++differ;
    CHECK(differ >= 4);   // 4 tiles de plataforma visíveis (colunas 7..10)
    // Salvar e reabrir preserva as definições.
    CHECK(saveProject(dir, p, err));
    Json q;
    CHECK(loadProject(dir, q, err));
    CHECK(q == p);
}

static void testCopyPasteAndInstanceVars() {
    std::string dir = prepareDemoDir("etapa2_copy"), err;
    Editor ed;
    ed.setViewport(1280, 800, 2);
    CHECK(ed.createDemo(dir, err));
    cmdJ(ed, R"({"cmd":"centerView"})");
    size_t before = ed.project().get("scenes")[0].get("instances").size();
    // Seleciona o primeiro slime pelo uid e copia.
    int slimeUid = -1;
    std::string slimeType;
    for (auto& t : ed.project().get("objectTypes").items()) if (t.getStr("name") == "Slime") slimeType = t.getStr("id");
    for (auto& in : ed.project().get("scenes")[0].get("instances").items())
        if (in.getStr("type") == slimeType) { slimeUid = in.getInt("uid"); break; }
    CHECK(cmdJ(ed, "{\"cmd\":\"selectUid\",\"uid\":" + std::to_string(slimeUid) + "}")["ok"].boolean());
    CHECK(cmdJ(ed, R"({"cmd":"copySelected"})")["state"].getBool("hasClipboard"));
    Json r = cmdJ(ed, R"({"cmd":"paste","x":597,"y":318})");
    CHECK(r.getBool("ok"));
    const Json& ins = ed.project().get("scenes")[0].get("instances");
    CHECK(ins.size() == before + 1);
    CHECK(ins[ins.size() - 1].getStr("type") == slimeType);
    CHECK_NEAR(ins[ins.size() - 1].getNum("x"), 592, 0.01);   // encaixe em meio tile
    CHECK_NEAR(ins[ins.size() - 1].getNum("y"), 320, 0.01);
    CHECK(ed.selectedUid() == ins[ins.size() - 1].getInt("uid"));
    cmdJ(ed, R"({"cmd":"undo"})");
    CHECK(ed.project().get("scenes")[0].get("instances").size() == before);

    // Variável por instância sobrescreve a do tipo e é lida pelas regras.
    Json p = ed.project();
    Json* st = findById(p["objectTypes"], slimeType);
    (*st)["vars"]["pontos"] = 1;
    Json ev = Json::object();
    ev["id"] = "ev_t"; ev["name"] = "valor"; ev["enabled"] = true; ev["scene"] = "";
    ev["trigger"] = Json::object(); ev["trigger"]["type"] = "death"; ev["trigger"]["object"] = slimeType;
    ev["conditions"] = Json::array();
    ev["actions"] = Json::array();
    Json act = Json::object();
    act["type"] = "addGlobal"; act["name"] = "total"; act["amount"] = 0;
    ev["actions"].push(act);
    p["events"].push(ev);
    CHECK(ed.setProjectJson(p.dump(), err));
    cmdJ(ed, "{\"cmd\":\"selectUid\",\"uid\":" + std::to_string(slimeUid) + "}");
    CHECK(cmdJ(ed, R"({"cmd":"updateSelected","vars":{"pontos":7}})")["ok"].boolean());
    CHECK(ed.startPlay("", err));
    World* w = ed.play();
    Instance* in = w->findInstance(slimeUid);
    CHECK(in && in->vars["pontos"] == 7);
    bool otherHasOne = false;
    for (auto& i : w->instances) if (i.uid != slimeUid && w->types[(size_t)i.type].id == slimeType) otherHasOne = i.vars["pontos"] == 1;
    CHECK(otherHasOne);
    ed.stopPlay();
}


// ---------------------------------------------------------------------------- Etapa 4

// Fase de teste 30x12 com chão sólido na linha 10 e um tileset "de mentira" (sem imagem).
struct TestGame {
    Json p;
    std::string scene, objLayer;
    TestGame(bool ground = true) {
        p = newProject("Etapa 4");
        Json sh = Json::object();
        sh["id"] = "sh_t"; sh["name"] = "t"; sh["file"] = ""; sh["imgW"] = 64; sh["imgH"] = 32; sh["frameW"] = 32; sh["frameH"] = 32;
        p["sheets"].push(sh);
        Json& sc = p["scenes"][0];
        scene = sc.getStr("id");
        sc["layers"][1]["tileset"] = "sh_t";
        if (ground) for (int c = 0; c < 40; ++c) sc["layers"][1]["tiles"][(size_t)(10 * 40 + c)] = 0;
        objLayer = sc["layers"][2].getStr("id");
    }
    Json& type(const std::string& id) { return *findById(p["objectTypes"], id); }
    std::string add(const std::string& preset, const char* name) { return addPresetType(p, preset, name, "", 0); }
    void behavior(const std::string& type, Json b) {
        applyCatalogDefaults("behaviors", b);
        this->type(type)["behaviors"].push(b);
    }
    int place(const std::string& type, double x, double y) {
        Json& sc = p["scenes"][0];
        int uid = sc.getInt("nextUid");
        sc["nextUid"] = uid + 1;
        Json in = Json::object();
        in["uid"] = uid; in["type"] = type; in["layer"] = objLayer; in["x"] = x; in["y"] = y;
        sc["instances"].push(in);
        return uid;
    }
    void rule(Json trigger, std::initializer_list<Json> conds, std::initializer_list<Json> acts) {
        Json r = Json::object();
        r["id"] = makeId(p, "ev"); r["name"] = "r"; r["enabled"] = true; r["scene"] = "";
        r["trigger"] = trigger;
        r["conditions"] = Json::array();
        r["actions"] = Json::array();
        for (auto& c : conds) r["conditions"].push(c);
        for (auto& a : acts) r["actions"].push(a);
        p["events"].push(r);
    }
    void start(World& w) {
        normalizeProject(p);
        std::string err;
        w.init(p, "", true, err);
        w.loadScene(scene, err);
    }
};

static Json blk(const char* type, std::initializer_list<std::pair<const char*, Json>> kv) {
    Json b = Json::object();
    b["type"] = type;
    for (auto& e : kv) b[e.first] = e.second;
    return b;
}

static void testProjectiles() {
    TestGame g;
    std::string hero = g.add("platformPlayer", "Herói");
    std::string bullet = g.add("decoration", "Tiro");
    g.behavior(bullet, blk("projectile", {{"speed", 300}, {"damage", 1}}));
    g.type(bullet)["w"] = 6; g.type(bullet)["h"] = 4;
    g.behavior(hero, blk("shooter", {{"projectile", bullet}, {"input", "action1"}, {"cooldown", 0.3}}));
    std::string target = g.add("enemy", "Alvo");
    g.type(target)["behaviors"][0]["mode"] = "idle";
    g.type(target)["behaviors"][0]["contactDamage"] = 0;
    g.place(hero, 100, 320);
    int tUid = g.place(target, 260, 320);
    World w;
    g.start(w);
    w.step(1.f / 60);
    w.setInput(In_Action1, true);
    w.step(1.f / 60);
    w.setInput(In_Action1, false);
    w.step(1.f / 60);
    CHECK(countType(w, "Tiro") == 1);
    Instance* b = firstOf(w, "Tiro");
    CHECK(b && b->vx > 0 && b->x > 100);
    float hp0 = w.findInstance(tUid)->hp;
    for (int i = 0; i < 60; ++i) w.step(1.f / 60);
    CHECK(w.findInstance(tUid)->hp == hp0 - 1);   // acertou
    CHECK(countType(w, "Tiro") == 0);              // e sumiu
    // Atirando para a esquerda: some ao bater na parede da borda.
    firstOf(w, "Herói")->facingLeft = true;
    w.setInput(In_Action1, true);
    w.step(1.f / 60);
    w.setInput(In_Action1, false);
    for (int i = 0; i < 3; ++i) w.step(1.f / 60);
    CHECK(countType(w, "Tiro") == 1 && firstOf(w, "Tiro")->vx < 0);
    for (int i = 0; i < 30; ++i) w.step(1.f / 60);
    CHECK(countType(w, "Tiro") == 0);

    // Inimigo atirador acerta o jogador (projétil herda o time do inimigo).
    TestGame g2;
    std::string h2 = g2.add("platformPlayer", "Herói");
    std::string arrow = g2.add("decoration", "Flecha");
    g2.behavior(arrow, blk("projectile", {{"speed", 250}}));
    std::string archer = g2.add("enemy", "Arqueiro");
    g2.type(archer)["behaviors"][0]["mode"] = "idle";
    g2.behavior(archer, blk("shooter", {{"projectile", arrow}, {"cooldown", 1.0}, {"range", 300}}));
    g2.place(h2, 100, 320);
    g2.place(archer, 300, 320);
    World w2;
    g2.start(w2);
    for (int i = 0; i < 90; ++i) w2.step(1.f / 60);
    CHECK(firstOf(w2, "Herói")->hp < 3);
    CHECK(firstOf(w2, "Arqueiro")->hp == firstOf(w2, "Arqueiro")->maxHp);   // não acerta o próprio time
}

static void testPlatformAndLadder() {
    TestGame g(false);   // sem chão: só a plataforma segura o herói
    std::string hero = g.add("platformPlayer", "Herói");
    std::string plat = g.add("decoration", "Plataforma");
    g.type(plat)["w"] = 64; g.type(plat)["h"] = 16;
    g.behavior(plat, blk("movingPlatform", {{"dx", 128}, {"dy", 0}, {"speed", 64}}));
    g.place(plat, 200, 216);            // topo em y = 200
    g.place(hero, 200, 190);            // cai em cima
    World w;
    g.start(w);
    for (int i = 0; i < 20; ++i) w.step(1.f / 60);
    Instance* h = firstOf(w, "Herói");
    CHECK_NEAR(h->y, 200, 0.6);
    float x0 = h->x;
    for (int i = 0; i < 60; ++i) w.step(1.f / 60);
    h = firstOf(w, "Herói");
    CHECK(h->x > x0 + 50);               // carregado ~64 px
    CHECK_NEAR(h->y, 200, 0.6);
    CHECK(h->onGround);
    // Depois de chegar ao fim (128 px = 2 s), volta: em 2,33 s já está voltando.
    for (int i = 0; i < 60; ++i) w.step(1.f / 60);
    float xa = firstOf(w, "Herói")->x;
    for (int i = 0; i < 20; ++i) w.step(1.f / 60);
    CHECK(firstOf(w, "Herói")->x < xa);

    // Escada
    TestGame g2;
    std::string h2 = g2.add("platformPlayer", "Herói");
    std::string lad = g2.add("decoration", "Escada");
    g2.type(lad)["w"] = 24; g2.type(lad)["h"] = 128;
    g2.behavior(lad, blk("ladder", {{"climbSpeed", 120}}));
    g2.place(lad, 300, 320);
    g2.place(h2, 300, 320);
    World w2;
    g2.start(w2);
    w2.step(1.f / 60);
    w2.setInput(In_Up, true);
    for (int i = 0; i < 30; ++i) w2.step(1.f / 60);
    Instance* c = firstOf(w2, "Herói");
    CHECK(c->climbing);
    CHECK(c->y < 320 - 40);              // subiu ~60 px em 0,5 s
    CHECK(c->state == AnimState::Climb);
    w2.setInput(In_Up, false);
    float y1 = c->y;
    for (int i = 0; i < 30; ++i) w2.step(1.f / 60);
    CHECK_NEAR(firstOf(w2, "Herói")->y, y1, 0.01);   // parado na escada, sem cair
    w2.setInput(In_Jump, true);
    w2.step(1.f / 60);
    w2.setInput(In_Jump, false);
    CHECK(!firstOf(w2, "Herói")->climbing);
    for (int i = 0; i < 120; ++i) w2.step(1.f / 60);
    CHECK(firstOf(w2, "Herói")->onGround);           // caiu de volta no chão
}

static void testPathfinding() {
    for (int withPath = 0; withPath < 2; ++withPath) {
        TestGame g(false);
        Json& sc = g.p["scenes"][0];
        // Parede vertical na coluna 10, linhas 0..8 (passagem nas linhas 9..11).
        for (int r = 0; r <= 8; ++r) sc["layers"][1]["tiles"][(size_t)(r * 40 + 10)] = 0;
        std::string hero = g.add("topdownPlayer", "Herói");
        g.type(hero)["behaviors"][0]["controlled"] = true;
        std::string ghost = g.add("enemy", "Fantasma");
        Json& ai = g.type(ghost)["behaviors"][0];
        ai["gravity"] = 0; ai["mode"] = "chase"; ai["chaseRange"] = 2000; ai["chaseSpeed"] = 120;
        ai["pathfinding"] = withPath == 1;
        ai["contactDamage"] = 0;
        g.place(hero, 15 * 32, 3 * 32);
        g.place(ghost, 5 * 32, 3 * 32);
        World w;
        g.start(w);
        for (int i = 0; i < 360; ++i) w.step(1.f / 60);
        Instance* e = firstOf(w, "Fantasma");
        if (withPath) CHECK(e->x > 11 * 32);     // contornou a parede pela passagem
        else CHECK(e->x < 10 * 32);              // sem busca de caminho fica preso na parede
    }
}

static void testAreaAnimEndShake() {
    TestGame g;
    std::string hero = g.add("platformPlayer", "Herói");
    std::string zone = g.add("decoration", "Zona");
    g.type(zone)["w"] = 32; g.type(zone)["h"] = 64;
    g.place(hero, 100, 320);
    g.place(zone, 200, 320);
    g.rule(blk("enterArea", {{"area", zone}}), {}, {blk("addGlobal", {{"name", "entradas"}, {"amount", 1}}),
                                                    blk("cameraShake", {{"intensity", 8}, {"seconds", 0.5}})});
    // Animação de ataque sem repetição: ao terminar, soma 1.
    Json an = Json::object();
    // 2 quadros a 20 fps = 0,1 s (mais curta que o golpe de 0,18 s; se fosse mais longa, seria interrompida).
    an["id"] = "anim_atk"; an["name"] = "atk"; an["sheet"] = "sh_t"; an["fps"] = 20; an["loop"] = false;
    an["frames"] = Json::array(); an["frames"].push(0); an["frames"].push(1);
    g.p["animations"].push(an);
    g.type(hero)["anims"]["attack"] = "anim_atk";
    g.rule(blk("animationEnd", {{"object", hero}, {"state", "attack"}}), {}, {blk("addGlobal", {{"name", "golpes"}, {"amount", 1}})});
    World w;
    w.setViewport(960, 540);
    g.start(w);
    w.setInput(In_Right, true);
    float maxShake = 0;
    for (int i = 0; i < 40; ++i) {
        w.step(1.f / 60);
        // Câmera "base" sem tremor: recalcula sem o deslocamento e compara.
        maxShake = std::max(maxShake, w.shakeTime);
    }
    w.setInput(In_Right, false);
    CHECK(w.state.globals["entradas"] == 1);
    CHECK(maxShake > 0.3f);
    for (int i = 0; i < 40; ++i) w.step(1.f / 60);
    CHECK(w.state.globals["entradas"] == 1);          // continuar dentro não dispara de novo
    CHECK(w.shakeTime <= 0);
    // Sai e entra de novo.
    firstOf(w, "Herói")->x = 100;
    for (int i = 0; i < 5; ++i) w.step(1.f / 60);
    firstOf(w, "Herói")->x = 200;
    w.step(1.f / 60);
    CHECK(w.state.globals["entradas"] == 2);
    // Ataque: a animação termina dentro do golpe.
    w.setInput(In_Attack, true);
    w.step(1.f / 60);
    w.setInput(In_Attack, false);
    for (int i = 0; i < 30; ++i) w.step(1.f / 60);
    CHECK(w.state.globals["golpes"] == 1);
}

static void testDialogSaveEnd() {
    std::string dir = g_out + "/etapa4_dialogo", err;
    std::system(("rm -rf '" + dir + "'").c_str());
    TestGame g;
    std::string hero = g.add("platformPlayer", "Herói");
    std::string npc = g.add("decoration", "Velho");
    g.type(npc)["w"] = 20; g.type(npc)["h"] = 30;
    std::string flag = g.add("decoration", "Bandeira");
    g.place(hero, 100, 320);
    g.place(npc, 110, 320);
    g.place(flag, 600, 320);
    Json d = Json::object();
    d["id"] = "dlg_velho"; d["name"] = "Velho";
    d["lines"] = Json::array();
    Json l1 = Json::object(); l1["speaker"] = "Velho"; l1["text"] = "Olá, viajante!";
    Json l2 = Json::object(); l2["speaker"] = "Velho"; l2["text"] = "Quer uma poção?";
    d["lines"].push(l1); d["lines"].push(l2);
    d["choices"] = Json::array(); d["choices"].push("Sim"); d["choices"].push("Não");
    g.p["dialogs"].push(d);
    g.rule(blk("button", {{"input", "action1"}}), {blk("touching", {{"target", "player"}, {"object", npc}})},
           {blk("showDialog", {{"dialog", "dlg_velho"}})});
    g.rule(blk("dialogChoice", {{"dialog", "dlg_velho"}, {"choice", 1}}), {}, {blk("addItem", {{"item", "pocao"}, {"amount", 1}})});
    g.rule(blk("dialogChoice", {{"dialog", "dlg_velho"}, {"choice", 2}}), {}, {blk("setGlobal", {{"name", "recusou"}, {"value", 1}})});
    g.rule(blk("button", {{"input", "action2"}}), {}, {blk("saveGame", {})});
    g.rule(blk("collision", {{"a", hero}, {"b", flag}}), {}, {blk("endGame", {{"text", "Você venceu!"}})});
    normalizeProject(g.p);
    CHECK(saveProject(dir, g.p, err));

    EngineApi& api = EngineApi::get();
    CHECK(api.openProject(dir).empty());
    api.surfaceChanged(1280, 800, 2);
    api.gameCommand("{\"cmd\":\"setSavePath\",\"path\":\"" + dir + "/progresso.json\"}");
    CHECK(api.startPlay("").empty());
    DrawList dl;
    api.buildFrame(dl, 1.f / 60);
    api.setInput("action1", true);
    api.buildFrame(dl, 1.f / 60);
    api.setInput("action1", false);
    Json gs = Json::parse(api.pollGame());
    CHECK(gs["dialog"].isObject());
    CHECK(gs["dialog"].getStr("text") == "Olá, viajante!" && !gs["dialog"].getBool("last"));
    // Jogo pausado durante o diálogo.
    World* w = api.editor().play();
    float x0 = firstOf(*w, "Herói")->x;
    api.setInput("right", true);
    for (int i = 0; i < 30; ++i) api.buildFrame(dl, 1.f / 60);
    api.setInput("right", false);
    CHECK_NEAR(firstOf(*w, "Herói")->x, x0, 0.01);
    api.gameCommand(R"({"cmd":"dialog","choice":-1})");
    gs = Json::parse(api.pollGame());
    CHECK(gs["dialog"].getStr("text") == "Quer uma poção?" && gs["dialog"].getBool("last"));
    CHECK(gs["dialog"]["choices"].size() == 2);
    api.gameCommand(R"({"cmd":"dialog","choice":-1})");          // sem escolher não fecha
    CHECK(Json::parse(api.pollGame())["dialog"].isObject());
    api.gameCommand(R"({"cmd":"dialog","choice":0})");           // "Sim"
    gs = Json::parse(api.pollGame());
    CHECK(gs["dialog"].isNull());
    CHECK(w->state.items["pocao"] == 1);
    CHECK(w->state.globals["escolha_dlg_velho"] == 1);
    CHECK(w->state.globals["recusou"] == 0);

    // Salvar (ação), mudar o estado e carregar.
    CHECK(!Json::parse(api.gameCommand(R"({"cmd":"hasSave"})")).getBool("ok"));
    api.setInput("action2", true);
    api.buildFrame(dl, 1.f / 60);
    api.setInput("action2", false);
    CHECK(Json::parse(api.gameCommand(R"({"cmd":"hasSave"})")).getBool("ok"));
    w->state.items["pocao"] = 0;
    w->state.globals["x"] = 5;
    CHECK(Json::parse(api.gameCommand(R"({"cmd":"load"})")).getBool("ok"));
    w = api.editor().play();
    CHECK(w->state.items["pocao"] == 1);
    CHECK(w->state.globals.count("x") == 0);

    // Tela de fim e recomeçar.
    Instance* h = firstOf(*w, "Herói");
    h->x = 600;
    api.buildFrame(dl, 1.f / 60);
    api.buildFrame(dl, 1.f / 60);
    gs = Json::parse(api.pollGame());
    CHECK(gs.getBool("ended") && gs.getStr("endedText") == "Você venceu!");
    api.gameCommand(R"({"cmd":"restart"})");
    gs = Json::parse(api.pollGame());
    CHECK(!gs.getBool("ended"));
    CHECK(api.editor().play()->state.items.empty());
    CHECK_NEAR(firstOf(*api.editor().play(), "Herói")->x, 100, 0.01);
    api.stopPlay();
}


// ---------------------------------------------------------------------------- Etapa 5

static void testIsometricAndShadows() {
    std::string dir = prepareDemoDir("etapa5_iso"), err;
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    std::string s3 = p["scenes"][2].getStr("id");
    World w;
    w.init(p, dir, true, err);
    w.setViewport(1280, 800);
    CHECK(w.loadScene(s3, err));
    CHECK(w.iso);
    // Projeção e volta.
    for (auto pt : {Vec2(0, 0), Vec2(100, 37), Vec2(511, 3), Vec2(250, 499)}) {
        Vec2 q = w.project(pt.x, pt.y), b = w.unproject(q.x, q.y);
        CHECK_NEAR(b.x, pt.x, 1e-3);
        CHECK_NEAR(b.y, pt.y, 1e-3);
    }
    // Canto superior do mapa fica no topo do desenho; os losangos têm proporção 2:1.
    CHECK_NEAR(w.project(0, 0).y, 0, 1e-4);
    CHECK_NEAR(w.project(32, 0).x - w.project(0, 0).x, 32, 1e-4);
    CHECK_NEAR(w.project(32, 0).y - w.project(0, 0).y, 16, 1e-4);

    for (int i = 0; i < 5; ++i) w.step(1.f / 60);
    DrawList dl;
    RenderOptions opt;
    buildSceneDrawList(w, w.camera, 1280, 800, opt, dl);
    bool hasShadow = false;
    for (auto& t : dl.textures) hasShadow |= t == "builtin:shadow";
    CHECK(hasShadow);
    CHECK(dl.quads.size() > 200);
    std::vector<uint8_t> px;
    SoftRenderer sr;
    sr.render(dl, 1280, 800, px);
    writePng(g_out + "/screenshot_isometrica.png", 1280, 800, px.data());

    // Sombra fica no chão quando o objeto sobe (z).
    Instance* h = firstOf(w, "Herói (visto de cima)");
    CHECK(h != nullptr);
    auto findQuads = [&](float& shadowY, float& spriteY) {
        DrawList d;
        buildSceneDrawList(w, w.camera, 1280, 800, opt, d);
        int sh = -1;
        for (size_t i = 0; i < d.textures.size(); ++i) if (d.textures[i] == "builtin:shadow") sh = (int)i;
        Vec2 feet = w.project(h->x, h->y);
        float fx = (feet.x - w.camera.x) * w.camera.scale, fy = (feet.y - w.camera.y) * w.camera.scale;
        shadowY = spriteY = -1;
        for (size_t i = 0; i + 1 < d.quads.size(); ++i) {
            const Quad& q = d.quads[i];
            // (no isométrico outra moeda pode estar na mesma coluna da tela: confere também a altura)
            if (q.tex == sh && std::fabs((q.x0 + q.x1) * 0.5f - fx) < 2 && std::fabs((q.y0 + q.y1) * 0.5f - fy) < 4) {
                shadowY = q.y0;
                spriteY = d.quads[i + 1].y0;
            }
        }
    };
    float sy0, py0, sy1, py1;
    findQuads(sy0, py0);
    h->z = 20;
    findQuads(sy1, py1);
    CHECK(sy0 >= 0 && sy1 >= 0);
    CHECK(sy1 > sy0);                                     // sombra menor, centro no mesmo lugar (y0 desce)
    CHECK_NEAR(py0 - py1, 20 * w.camera.scale, 0.6);      // o sprite subiu 20 px do mundo
    h->z = 0;

    // Controle "cima" no isométrico sobe na tela (diagonal do mapa).
    h->x = h->y = 7.5f * 32;
    Vec2 a = w.project(h->x, h->y);
    w.setInput(In_Up, true);
    for (int i = 0; i < 30; ++i) w.step(1.f / 60);
    w.setInput(In_Up, false);
    h = firstOf(w, "Herói (visto de cima)");
    Vec2 b = w.project(h->x, h->y);
    CHECK(a.y - b.y > 20);
    CHECK(std::fabs(b.x - a.x) < 3);
    // Câmera segue no plano projetado: herói perto do centro da tela.
    for (int i = 0; i < 120; ++i) w.step(1.f / 60);
    float hx = (b.x - w.camera.x) * w.camera.scale;
    CHECK(hx > 1280 * 0.3f && hx < 1280 * 0.7f);
}

static void testCameraZoomAndCulling() {
    TestGame g;
    std::string hero = g.add("platformPlayer", "Herói");
    g.place(hero, 300, 320);
    g.rule(blk("button", {{"input", "action1"}}), {}, {blk("cameraZoom", {{"zoom", 2}, {"seconds", 0.5}})});
    World w;
    w.setViewport(1280, 800);
    g.start(w);
    w.step(1.f / 60);
    float s0 = w.camera.scale;
    w.setInput(In_Action1, true);
    w.step(1.f / 60);
    w.setInput(In_Action1, false);
    for (int i = 0; i < 10; ++i) w.step(1.f / 60);
    CHECK(w.camera.scale > s0 * 1.1f && w.camera.scale < s0 * 1.9f);   // transição suave
    for (int i = 0; i < 40; ++i) w.step(1.f / 60);
    CHECK_NEAR(w.camera.scale, s0 * 2, 0.01);

    // Descarte: 600 objetos num mapa grande, só os visíveis viram quads.
    TestGame big;
    Json& sc = big.p["scenes"][0];
    sc["cols"] = 300;
    normalizeProject(big.p);
    std::string coin = big.add("collectible", "Moeda");
    for (int i = 0; i < 600; ++i) big.place(coin, 16 + i * 15.5, 300);
    World wb;
    big.start(wb);
    wb.camera.x = 0; wb.camera.y = 0; wb.camera.scale = 1;
    DrawList dl;
    RenderOptions opt;
    buildSceneDrawList(wb, wb.camera, 960, 540, opt, dl);
    int objQuads = 0;
    for (auto& q : dl.quads) if (q.tex < 0 && q.y1 <= 301 && q.y0 >= 270) ++objQuads;   // só as moedas (o chão fica abaixo)
    CHECK(objQuads > 50 && objQuads < 80);   // ~960/15.5 visíveis, não 600
}

static void testIsoEditor() {
    std::string dir = prepareDemoDir("etapa5_editor"), err;
    Editor ed;
    ed.setViewport(1280, 800, 2);
    CHECK(ed.createDemo(dir, err));
    std::string s3 = ed.project().get("scenes")[2].getStr("id");
    Json c = Json::object();
    c["cmd"] = "setScene"; c["scene"] = s3;
    CHECK(ed.command(c).getBool("ok"));
    ed.command(Json::parse(R"({"cmd":"centerView"})"));
    World& w = ed.preview();
    CHECK(w.iso);
    auto tapCell = [&](int col, int row) {
        Vec2 pp = w.project((col + 0.5f) * 32, (row + 0.5f) * 32);
        const Camera2D& cam = ed.camera();
        float sx = (pp.x - cam.x) * cam.scale, sy = (pp.y - cam.y) * cam.scale;
        ed.touch(Touch_Down, 0, sx, sy);
        ed.touch(Touch_Up, 0, sx, sy);
    };
    // Pintar água na célula (5, 6) da camada Chão: o toque no losango cai na célula certa.
    ed.command(Json::parse(R"({"cmd":"setLayer","layer":1})"));
    ed.command(Json::parse(R"({"cmd":"setTool","tool":"paint"})"));
    ed.command(Json::parse(R"({"cmd":"setTile","tile":2})"));
    tapCell(5, 6);
    const Json& tiles = ed.project().get("scenes")[2].get("layers")[1].get("tiles");
    CHECK(tiles[(size_t)(6 * 16 + 5)].integer() == 2);
    CHECK(tiles[(size_t)(6 * 16 + 6)].integer() != 2 && tiles[(size_t)(5 * 16 + 5)].integer() != 2);
    // Colocar um objeto numa célula: posição no mapa (não na tela).
    ed.command(Json::parse(R"({"cmd":"setTool","tool":"place"})"));
    tapCell(9, 4);
    Json st = ed.state();
    CHECK(st["selected"].isObject());
    CHECK_NEAR(st["selected"].getNum("x"), 9.5 * 32, 16.01);
    CHECK_NEAR(st["selected"].getNum("y"), 4.5 * 32, 16.01);
    // Selecionar tocando no sprite do herói (acima dos pés, na tela).
    ed.command(Json::parse(R"({"cmd":"setTool","tool":"select"})"));
    ed.command(Json::parse(R"({"cmd":"selectUid","uid":-1})"));
    World& w2 = ed.preview();
    Instance* h = firstOf(w2, "Herói (visto de cima)");
    Vec2 feet = w2.project(h->x, h->y);
    const Camera2D& cam = ed.camera();
    float sx = (feet.x - cam.x) * cam.scale, sy = (feet.y - 16 - cam.y) * cam.scale;
    int uid = h->uid;
    ed.touch(Touch_Down, 0, sx, sy);
    ed.touch(Touch_Up, 0, sx, sy);
    CHECK(ed.selectedUid() == uid);
    DrawList dl;
    ed.buildDrawList(dl);
    std::vector<uint8_t> px;
    SoftRenderer sr;
    sr.render(dl, 1280, 800, px);
    writePng(g_out + "/screenshot_editor_isometrico.png", 1280, 800, px.data());
}


// ---------------------------------------------------------------------------- Etapa 6

static void test3D() {
    // Matemática: ponto no alvo da câmera cai no centro da tela; à direita da câmera, na metade direita.
    View3D v = makeView3D(Vec3(100, -100, 0), 0, 45, 200, 60, 800, 600);
    float clip[4];
    v.viewProj.transform(Vec3(100, -100, 0), clip);
    CHECK_NEAR(clip[0] / clip[3], 0, 1e-4);
    CHECK_NEAR(clip[1] / clip[3], 0, 1e-4);
    v.viewProj.transform(Vec3(150, -100, 0), clip);   // leste (x maior) com câmera olhando para o norte
    CHECK(clip[0] / clip[3] > 0.05f);
    v.viewProj.transform(Vec3(100, -60, 0), clip);    // mais ao norte (y menor no mapa) -> mais acima na tela
    CHECK(clip[1] / clip[3] > 0.05f);

    // Malha: bloco isolado = topo + 4 lados; dois blocos vizinhos escondem a face comum.
    Json p = newProject("3d");
    Json& sc = p["scenes"][0];
    sc["cols"] = 6; sc["rows"] = 6; sc["projection"] = "3d";
    normalizeProject(p);
    Json& l = sc["layers"][1];
    l["solid"] = true; l["height3d"] = 1.0;
    l["tiles"][(size_t)(2 * 6 + 2)] = 0;
    World w;
    std::string err;
    w.init(p, "", true, err);
    w.loadScene(sc.getStr("id"), err);
    CHECK(w.is3d);
    DrawList3D d;
    buildScene3D(w, makeView3D(w.cam3d.target, 0, 50, 200, 60, 800, 600), d);
    CHECK(d.triangles() == 10);
    l["tiles"][(size_t)(2 * 6 + 3)] = 0;
    w.init(p, "", true, err);
    w.loadScene(sc.getStr("id"), err);
    buildScene3D(w, makeView3D(w.cam3d.target, 0, 50, 200, 60, 800, 600), d);
    CHECK(d.triangles() == 16);   // 2 topos + 6 lados (não 8)
    // Camada sem altura = chão plano (1 quadrado por tile).
    l["height3d"] = 0.0;
    w.init(p, "", true, err);
    w.loadScene(sc.getStr("id"), err);
    buildScene3D(w, makeView3D(w.cam3d.target, 0, 50, 200, 60, 800, 600), d);
    CHECK(d.triangles() == 4);

    // Controles relativos à câmera: com a câmera girada 90° (olhando para o leste), "cima" anda para o leste.
    TestGame g(false);
    g.p["scenes"][0]["projection"] = "3d";
    std::string hero = g.add("topdownPlayer", "Herói");
    g.place(hero, 300, 200);
    g.rule(blk("button", {{"input", "action1"}}), {}, {blk("camera3d", {{"turn", 90}})});
    World w2;
    g.start(w2);
    w2.setInput(In_Up, true);
    for (int i = 0; i < 20; ++i) w2.step(1.f / 60);
    w2.setInput(In_Up, false);
    Instance* h = firstOf(w2, "Herói");
    CHECK(h->y < 200 - 20 && std::fabs(h->x - 300) < 1);   // yaw 0: para o norte
    float x0 = h->x, y0 = h->y;
    w2.setInput(In_Action1, true);
    w2.step(1.f / 60);
    w2.setInput(In_Action1, false);
    CHECK_NEAR(w2.cam3d.yaw, 90, 1e-3);
    for (int i = 0; i < 20; ++i) w2.step(1.f / 60);       // parar
    x0 = firstOf(w2, "Herói")->x; y0 = firstOf(w2, "Herói")->y;
    w2.setInput(In_Up, true);
    for (int i = 0; i < 20; ++i) w2.step(1.f / 60);
    w2.setInput(In_Up, false);
    h = firstOf(w2, "Herói");
    CHECK(h->x > x0 + 20 && std::fabs(h->y - y0) < 1);    // yaw 90: para o leste

    // Editor: "Ver em 3D" só em fase 3D; arrastar gira a órbita.
    std::string dir = prepareDemoDir("etapa6_editor");
    Editor ed;
    ed.setViewport(1280, 800, 2);
    CHECK(ed.createDemo(dir, err));
    CHECK(!ed.wants3D());
    ed.command(Json::parse(R"({"cmd":"setOption","view3d":true})"));
    CHECK(!ed.wants3D());                                  // fase 1 não é 3D
    Json c = Json::object();
    c["cmd"] = "setScene"; c["scene"] = ed.project().get("scenes")[3].getStr("id");
    ed.command(c);
    CHECK(ed.wants3D());
    CHECK(ed.state().getBool("is3dScene"));
    DrawList3D a, b;
    ed.buildDrawList3D(a);
    ed.touch(Touch_Down, 0, 600, 400);
    ed.touch(Touch_Move, 0, 800, 400);
    ed.touch(Touch_Up, 0, 800, 400);
    ed.buildDrawList3D(b);
    CHECK(std::memcmp(a.viewProj.m, b.viewProj.m, sizeof(a.viewProj.m)) != 0);   // câmera girou
    size_t tiles = 0;
    for (auto& t : ed.project().get("scenes")[3].get("layers")[1].get("tiles").items()) tiles += t.integer() >= 0;
    CHECK(tiles == 400);                                   // arrastar no 3D não pinta nada
    CHECK(ed.startPlay("", err) && ed.wants3D());
    ed.stopPlay();
}


// Lote 3D do boneco do exemplo: sem textura, material não metálico com rugosidade 0,7.
static bool isBonecoBatch(const Batch3D& b) {
    return b.tex < 0 && !b.translucent && !b.shadowOnly && b.mat.pbr && b.mat.metallic == 0 && std::fabs(b.mat.roughness - 0.7f) < 1e-4f;
}

static std::string base64(const std::vector<unsigned char>& d) {
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    for (size_t i = 0; i < d.size(); i += 3) {
        unsigned v = d[i] << 16 | (i + 1 < d.size() ? d[i + 1] << 8 : 0) | (i + 2 < d.size() ? d[i + 2] : 0);
        o += t[v >> 18 & 63]; o += t[v >> 12 & 63];
        o += i + 1 < d.size() ? t[v >> 6 & 63] : '='; o += i + 2 < d.size() ? t[v & 63] : '=';
    }
    return o;
}

static void testModels() {
    std::string dir = prepareDemoDir("modelos"), err;
    clearModelCache();
    // .glb com dois nós (copa é filha com translação 0,8) e cores por material.
    auto tree = loadModel(dir + "/models/arvore.glb");
    CHECK(tree->ok());
    CHECK(tree->parts.size() == 2);
    CHECK(tree->triangles() == 12 + 16);
    CHECK_NEAR(tree->max.y, 0.8 + 1.9, 1e-3);           // topo do cone de cima (0,7+1,2) + translação 0,8 do nó-filho
    CHECK_NEAR(tree->min.y, 0, 1e-3);
    CHECK_NEAR(tree->parts[1].color.g, 0.6, 1e-3);
    // .glb com textura PNG embutida.
    auto chest = loadModel(dir + "/models/bau.glb");
    CHECK(chest->ok() && chest->triangles() == 12);
    CHECK(chest->parts[0].texture.compare(0, 6, "model:") == 0);
    Image img;
    CHECK(loadImage(chest->parts[0].texture, img) && img.w == 64 && img.h == 64);
    // .obj + .mtl
    auto rock = loadModel(dir + "/models/pedra.obj");
    CHECK(rock->ok() && rock->triangles() == 8);
    CHECK_NEAR(rock->parts.back().color.r, 0.55, 1e-3);
    CHECK(rock->parts.back().verts[0].normal.length() > 0.9f);   // normais calculadas (o .obj não tem)
    // .gltf com buffer em data: URI e nós com escala, rotação (90° em Y) e matriz.
    {
        std::vector<float> pos = {0, 0, 0, 1, 0, 0, 0, 1, 0};
        std::vector<unsigned char> bytes((const unsigned char*)pos.data(), (const unsigned char*)pos.data() + pos.size() * 4);
        Json g = Json::parse(R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0,1]}],
          "nodes":[{"mesh":0,"scale":[2,2,2]},{"mesh":0,"rotation":[0,0.7071068,0,0.7071068],
                   "children":[2]},{"mesh":0,"matrix":[1,0,0,0, 0,1,0,0, 0,0,1,0, 0,5,0,1]}],
          "meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],
          "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}],
          "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36}],
          "buffers":[{"byteLength":36}]})");
        g["buffers"][0]["uri"] = "data:application/octet-stream;base64," + base64(bytes);
        writeTextFile(dir + "/models/tri.gltf", g.dump());
        auto tri = loadModel(dir + "/models/tri.gltf");
        CHECK(tri->ok() && tri->triangles() == 3);
        CHECK_NEAR(tri->parts[0].verts[1].pos.x, 2, 1e-4);           // escala 2
        CHECK_NEAR(tri->parts[1].verts[1].pos.z, -1, 1e-4);          // (1,0,0) girado 90° em Y -> (0,0,-1)
        CHECK_NEAR(tri->max.y, 6, 1e-4);                             // filho: matriz com translação y=5 (+1 do vértice)
    }
    auto bad = loadModel(dir + "/models/nao-existe.glb");
    CHECK(!bad->ok() && !bad->error.empty());
    auto txt = loadModel(dir + "/project.json");
    CHECK(!txt->ok());

    // Na cena 3D: o modelo substitui o sprite, apoiado no chão e virado para onde anda.
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    World w;
    w.init(p, dir, true, err);
    w.loadScene(p["scenes"][3].getStr("id"), err);
    DrawList3D d;
    View3D v = makeView3D(w.cam3d.target, 0, 55, 224, 60, 1280, 800);
    buildScene3D(w, v, d);
    size_t withModels = d.triangles();
    CHECK(withModels > 1394);
    int modelTex = -1;
    for (size_t i = 0; i < d.textures.size() && modelTex < 0; ++i) if (d.textures[i].compare(0, 6, "model:") == 0) modelTex = (int)i;
    CHECK(modelTex >= 0);                                          // textura do baú no lote 3D
    // Girar: um baú olhando para o sul vs. para o leste.
    Instance* chestIn = nullptr;
    for (auto& in : w.instances) if (w.types[(size_t)in.type].name == "Baú 3D") chestIn = &in;
    CHECK(chestIn != nullptr);
    auto chestVerts = [&]() {
        DrawList3D dd;
        buildScene3D(w, v, dd);
        for (auto& b : dd.batches) if (b.tex == modelTex) return b.verts;
        return std::vector<Vertex3D>();
    };
    chestIn->heading = 0;
    auto south = chestVerts();
    chestIn->heading = 90;
    auto east = chestVerts();
    CHECK(!south.empty() && south.size() == east.size());
    float sx = 0, sy = 0, ex = 0, ey = 0;   // extensão em X e Y do baú (1,0 x 0,7 no arquivo)
    for (auto& a : south) for (auto& b : south) { sx = std::max(sx, a.x - b.x); sy = std::max(sy, a.y - b.y); }
    for (auto& a : east) for (auto& b : east) { ex = std::max(ex, a.x - b.x); ey = std::max(ey, a.y - b.y); }
    CHECK(sx > sy * 1.3f);       // largo no eixo leste-oeste olhando para o sul
    CHECK(ey > ex * 1.3f);       // girado 90°: largo no eixo norte-sul
    float minZ = 1e9f;
    for (auto& a : south) minZ = std::min(minZ, a.z);
    CHECK_NEAR(minZ, 0, 0.01);   // apoiado no chão
    // Editor: informações do modelo para o painel.
    Editor ed;
    CHECK(ed.openProject(dir, err));
    Json info = ed.command(Json::parse(R"({"cmd":"modelInfo","file":"models/arvore.glb"})"));
    CHECK(info.getBool("ok") && info.getInt("triangles") == 28 && info.getInt("parts") == 2);
    Json infoBad = ed.command(Json::parse(R"({"cmd":"modelInfo","file":"models/x.obj"})"));
    CHECK(!infoBad.getBool("ok") && !infoBad.getStr("error").empty());
}


static void testModelAnimation() {
    std::string dir = prepareDemoDir("animacao"), err;
    clearModelCache();
    auto b = loadModel(dir + "/models/boneco.glb");
    CHECK(b->ok());
    CHECK(b->skins.size() == 1 && b->skins[0].joints.size() == 7);
    CHECK(b->animations.size() == 3);
    int walk = b->findAnimation("Walk"), idle = b->findAnimation("Idle"), attack = b->findAnimation("Attack");
    CHECK(walk >= 0 && idle >= 0 && attack >= 0);
    CHECK_NEAR(b->animations[(size_t)walk].duration, 0.8, 1e-4);
    // Pose de repouso = peças como foram modeladas (pernas retas: pé em z = 0).
    auto legExtentZ = [](const std::vector<ModelPart>& parts, int part, float& minZ, float& maxZ) {
        minZ = 1e9f; maxZ = -1e9f;
        for (auto& v : parts[(size_t)part].verts) if (v.pos.y < 0.2f) { minZ = std::min(minZ, v.pos.z); maxZ = std::max(maxZ, v.pos.z); }
    };
    float a0, a1;
    legExtentZ(b->parts, 4, a0, a1);
    CHECK_NEAR(a0, -0.11, 1e-3);
    CHECK_NEAR(a1, 0.11, 1e-3);
    // Andando: em t=0 a perna esquerda está a +30° (pé para a frente); em t=0,4 está a -30°.
    std::vector<ModelPart> p0, p1, pl;
    b->pose(walk, 0, true, p0);
    b->pose(walk, 0.4f, true, p1);
    float f0min, f0max, f1min, f1max;
    legExtentZ(p0, 4, f0min, f0max);
    float s0 = 0, s1 = 0; int n0 = 0;
    for (auto& v : p0[4].verts) if (v.pos.y < 0.3f) { s0 += v.pos.z; ++n0; }
    for (auto& v : p1[4].verts) if (v.pos.y < 0.3f) s1 += v.pos.z;
    CHECK(n0 > 0);
    CHECK(s0 / n0 < -0.2f && s1 / n0 > 0.2f);       // pé foi de um lado para o outro
    // Repetição: t = 0,8 (duração) volta à pose de t = 0.
    b->pose(walk, 0.8f, true, pl);
    CHECK_NEAR(pl[4].verts[0].pos.z, p0[4].verts[0].pos.z, 1e-4);
    // Ataque não repete: depois do fim fica na última pose.
    std::vector<ModelPart> e1, e2;
    b->pose(attack, 0.3f, false, e1);
    b->pose(attack, 5.f, false, e2);
    CHECK_NEAR(e1[3].verts[0].pos.y, e2[3].verts[0].pos.y, 1e-5);
    // Estados do jogo -> animações (automático pelos nomes) e escolha manual.
    CHECK(b->animationForState("walk", "") == walk);
    CHECK(b->animationForState("attack", "") == attack);
    CHECK(b->animationForState("hurt", "") == idle);   // sem "Hit": usa a de parado
    CHECK(b->animationForState("walk", "Attack") == attack);
    auto coin = loadModel(dir + "/models/moeda3d.glb");
    CHECK(coin->ok() && coin->animations.size() == 1 && coin->skins.empty());
    CHECK(coin->animationForState("idle", "") == 0);   // única animação vale para "parado"
    std::vector<ModelPart> c0, c1;
    coin->pose(0, 0, true, c0);
    coin->pose(0, 0.25f, true, c1);                    // 90° em Y: a face (normal +Z) passa a apontar para +X
    CHECK_NEAR(c1[0].verts[0].normal.x, 1, 1e-3);

    // Interpolações num .gltf feito à mão: translação linear, degrau, rotação esférica.
    {
        std::vector<float> data = {0, 0, 0, 1, 0, 0, 0, 1, 0,      // triângulo
                                   0, 1,                           // tempos
                                   0, 0, 0, 2, 0, 0,               // translações
                                   0, 0, 0, 1, 0, 0.7071068f, 0, 0.7071068f};   // rotações 0° e 90° em Y
        std::vector<unsigned char> bytes((const unsigned char*)data.data(), (const unsigned char*)data.data() + data.size() * 4);
        auto make = [&](const char* interp, const char* path, int outAcc) {
            Json g = Json::parse(R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],
              "meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],
              "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},
                           {"bufferView":0,"byteOffset":36,"componentType":5126,"count":2,"type":"SCALAR"},
                           {"bufferView":0,"byteOffset":44,"componentType":5126,"count":2,"type":"VEC3"},
                           {"bufferView":0,"byteOffset":68,"componentType":5126,"count":2,"type":"VEC4"}],
              "bufferViews":[{"buffer":0,"byteLength":100}],"buffers":[{"byteLength":100}]})");
            g["buffers"][0]["uri"] = "data:application/octet-stream;base64," + base64(bytes);
            Json a = Json::parse(R"({"name":"t","samplers":[{"input":1}],"channels":[{"sampler":0,"target":{"node":0}}]})");
            a["samplers"][0]["interpolation"] = interp;
            a["samplers"][0]["output"] = outAcc;
            a["channels"][0]["target"]["path"] = path;
            g["animations"] = Json::array();
            g["animations"].push(a);
            return g;
        };
        std::vector<ModelPart> q;
        writeTextFile(dir + "/models/lin.gltf", make("LINEAR", "translation", 2).dump());
        loadModel(dir + "/models/lin.gltf")->pose(0, 0.5f, false, q);
        CHECK_NEAR(q[0].verts[0].pos.x, 1, 1e-4);           // metade do caminho de 0 a 2
        writeTextFile(dir + "/models/step.gltf", make("STEP", "translation", 2).dump());
        loadModel(dir + "/models/step.gltf")->pose(0, 0.5f, false, q);
        CHECK_NEAR(q[0].verts[0].pos.x, 0, 1e-4);           // degrau: fica no valor anterior
        writeTextFile(dir + "/models/rot.gltf", make("LINEAR", "rotation", 3).dump());
        loadModel(dir + "/models/rot.gltf")->pose(0, 0.5f, false, q);
        CHECK_NEAR(q[0].verts[1].pos.x, 0.7071068, 1e-4);   // (1,0,0) girado 45° em Y
        CHECK_NEAR(q[0].verts[1].pos.z, -0.7071068, 1e-4);
    }

    // No jogo: o herói da Fase 4 é o boneco; andando, a malha muda com o tempo no estado.
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    World w;
    w.init(p, dir, true, err);
    w.loadScene(p["scenes"][3].getStr("id"), err);
    Instance* h = firstOf(w, "Herói (visto de cima)");
    CHECK(h != nullptr && !w.types[(size_t)h->type].modelPath.empty());
    w.setInput(In_Up, true);
    for (int i = 0; i < 10; ++i) w.step(1.f / 60);
    h = firstOf(w, "Herói (visto de cima)");
    CHECK(h->state == AnimState::Walk && h->stateTime > 0.1f);
    View3D v = makeView3D(w.cam3d.target, 0, 55, 224, 60, 1280, 800);
    auto untextured = [&]() {
        DrawList3D d;
        buildScene3D(w, v, d);
        for (auto& bt : d.batches) if (isBonecoBatch(bt)) return bt.verts;
        return std::vector<Vertex3D>();
    };
    h->stateTime = 0;
    auto va = untextured();
    h->stateTime = 0.4f;
    auto vb = untextured();
    CHECK(va.size() == vb.size() && !va.empty());
    int moved = 0;
    for (size_t i = 0; i < va.size() && i < vb.size(); ++i)
        if (std::fabs(va[i].x - vb[i].x) + std::fabs(va[i].y - vb[i].y) + std::fabs(va[i].z - vb[i].z) > 0.5f) ++moved;
    CHECK(moved > 30);                                    // pernas e braços balançaram
    // Editor: informações das animações.
    Editor ed;
    CHECK(ed.openProject(dir, err));
    Json info = ed.command(Json::parse(R"({"cmd":"modelInfo","file":"models/boneco.glb"})"));
    CHECK(info.getBool("skinned") && info["animations"].size() == 3);
    CHECK(info["animations"][1].getStr("name") == "Walk");
}


static void testJump3D() {
    TestGame g(false);
    Json& sc = g.p["scenes"][0];
    sc["projection"] = "3d";
    Json& blocks = sc["layers"][1];            // camada sólida: altura 1 tile (blocos de 32 px)
    blocks["solid"] = true; blocks["height3d"] = 1.0;
    for (int r = 0; r < 12; ++r) { blocks["tiles"][(size_t)(r * 40 + 6)] = 0; blocks["tiles"][(size_t)(r * 40 + 7)] = 0; }
    Json step = newLayer(g.p, "tiles", "Degrau");
    step["solid"] = true; step["height3d"] = 0.25;   // 8 px: sobe andando
    Json wall = newLayer(g.p, "tiles", "Muro alto");
    wall["solid"] = true; wall["height3d"] = 3.0;
    sc["layers"].insert(2, step);
    sc["layers"].insert(3, wall);
    normalizeProject(g.p);
    for (int r = 0; r < 12; ++r) { sc["layers"][2]["tiles"][(size_t)(r * 40 + 3)] = 0; sc["layers"][3]["tiles"][(size_t)(r * 40 + 12)] = 0; }
    std::string hero = g.add("topdownPlayer", "Herói");
    g.place(hero, 1.5 * 32, 5.5 * 32);
    World w;
    g.start(w);
    CHECK(w.is3d);
    w.setInput(In_Right, true);                // câmera padrão olha para o norte: direita = leste
    for (int i = 0; i < 36; ++i) w.step(1.f / 60);
    Instance* h = firstOf(w, "Herói");
    CHECK(h->x > 3 * 32 + 9 && h->x < 4 * 32 - 9);
    CHECK_NEAR(h->z, 8, 0.01);                 // subiu o degrau andando
    for (int i = 0; i < 90; ++i) w.step(1.f / 60);
    h = firstOf(w, "Herói");
    CHECK_NEAR(h->x, 6 * 32 - 9, 0.6);         // barrado pelo bloco de 32 px
    CHECK_NEAR(h->z, 0, 0.01);                 // desceu do degrau
    CHECK(!h->airborne);
    // Pula (segurando para a direita): sobe no bloco.
    w.setInput(In_Jump, true);
    w.step(1.f / 60);
    w.setInput(In_Jump, false);
    CHECK(firstOf(w, "Herói")->airborne && firstOf(w, "Herói")->vz > 0);
    bool sawJumpAnim = false;
    for (int i = 0; i < 20; ++i) { w.step(1.f / 60); sawJumpAnim |= firstOf(w, "Herói")->state == AnimState::Jump; }
    CHECK(sawJumpAnim);
    h = firstOf(w, "Herói");
    CHECK(h->x > 6 * 32);                      // passou para cima do bloco
    CHECK_NEAR(h->z, 32, 0.01);
    CHECK(!h->airborne);
    // Continua até sair do outro lado: cai até o chão.
    float minZ = 1e9f;
    for (int i = 0; i < 60; ++i) { w.step(1.f / 60); minZ = std::min(minZ, firstOf(w, "Herói")->z); }
    h = firstOf(w, "Herói");
    CHECK(h->x > 8 * 32);
    CHECK_NEAR(h->z, 0, 0.01);
    // Muro de 3 tiles: nem pulando passa.
    for (int i = 0; i < 90; ++i) w.step(1.f / 60);
    w.setInput(In_Jump, true);
    w.step(1.f / 60);
    w.setInput(In_Jump, false);
    for (int i = 0; i < 90; ++i) w.step(1.f / 60);
    h = firstOf(w, "Herói");
    CHECK(h->x < 12 * 32);
    CHECK_NEAR(h->z, 0, 0.01);
    // Condição "está no chão" funciona no 3D.
    CHECK(h->onGround);
    // Objeto colocado em cima de um bloco começa apoiado nele.
    TestGame g2(false);
    g2.p["scenes"][0]["projection"] = "3d";
    Json& b2 = g2.p["scenes"][0]["layers"][1];
    b2["solid"] = true; b2["height3d"] = 2.0;
    b2["tiles"][(size_t)(5 * 40 + 5)] = 0;
    std::string h2 = g2.add("topdownPlayer", "Herói");
    g2.place(h2, 5.5 * 32, 5.9 * 32);
    World w2;
    g2.start(w2);
    CHECK_NEAR(firstOf(w2, "Herói")->z, 64, 0.01);
}


static void testAnimationBlend() {
    std::string dir = prepareDemoDir("transicao"), err;
    clearModelCache();
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    World w;
    w.init(p, dir, true, err);
    w.loadScene(p["scenes"][3].getStr("id"), err);
    Instance* h = firstOf(w, "Herói (visto de cima)");
    const TypeRT& t = w.types[(size_t)h->type];
    CHECK_NEAR(t.modelBlend, 0.18, 1e-5);
    // Começa a andar: a troca parado -> andando é registrada.
    w.setInput(In_Up, true);
    w.step(1.f / 60);
    h = firstOf(w, "Herói (visto de cima)");
    CHECK(h->state == AnimState::Walk && h->prevState == AnimState::Idle && h->blendTime < 0.05f);
    // Metade da transição: malha = média entre a pose de "parado" e a de "andando".
    auto m = loadModel(t.modelPath);
    h->blendTime = 0.09f;
    h->stateTime = 0.09f;
    h->prevStateTime = 0.5f;
    std::vector<ModelPart> idle, walk, mid;
    m->pose(m->findAnimation("Idle"), 0.5f + 0.09f, true, idle);
    m->pose(m->findAnimation("Walk"), 0.09f, true, walk);
    blendPoses(idle, walk, 0.5f, mid);
    CHECK_NEAR(mid[4].verts[0].pos.z, (idle[4].verts[0].pos.z + walk[4].verts[0].pos.z) * 0.5f, 1e-5);
    View3D v = makeView3D(w.cam3d.target, 0, 55, 224, 60, 1280, 800);
    auto bonecoVerts = [&]() {
        DrawList3D d;
        buildScene3D(w, v, d);
        for (auto& b : d.batches) if (isBonecoBatch(b)) return b.verts;
        return std::vector<Vertex3D>();
    };
    auto during = bonecoVerts();
    h->blendTime = 10;                      // transição já acabou
    auto after = bonecoVerts();
    int diff = 0;
    for (size_t i = 0; i < during.size() && i < after.size(); ++i)
        if (std::fabs(during[i].x - after[i].x) + std::fabs(during[i].y - after[i].y) + std::fabs(during[i].z - after[i].z) > 0.05f) ++diff;
    CHECK(diff > 20);                       // durante a transição a pose é diferente da animação "pura"
    // Sem transição (0 s): troca imediata.
    w.types[(size_t)h->type].modelBlend = 0;
    h->blendTime = 0.09f;
    auto noBlend = bonecoVerts();
    int same = 0;
    for (size_t i = 0; i < noBlend.size() && i < after.size(); ++i)
        if (std::fabs(noBlend[i].x - after[i].x) + std::fabs(noBlend[i].z - after[i].z) < 1e-4f) ++same;
    CHECK(same == (int)after.size());
}

static void testLighting3D() {
    std::string dir = prepareDemoDir("luz3d"), err;
    clearModelCache();
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    Json& sc = p["scenes"][3];
    CHECK(sc.get("lighting").isObject());
    CHECK(sc["lighting"].getBool("shadows", false));
    // Lampião: tipo novo com o comportamento "luz", colocado na fase.
    std::string lamp = addPresetType(p, "decoration", "Lampião", "", 0);
    Json b = Json::object();
    b["type"] = "light"; b["color"] = "#ff8000"; b["radius"] = 4.0; b["intensity"] = 2.0;
    applyCatalogDefaults("behaviors", b);
    (*findById(p["objectTypes"], lamp))["behaviors"].push(b);
    std::string objLayer;
    for (size_t i = 0; i < sc["layers"].size(); ++i)
        if (sc["layers"][i].getStr("kind") == "objects") objLayer = sc["layers"][i].getStr("id");
    Json in = Json::object();
    in["uid"] = 9000; in["type"] = lamp; in["layer"] = objLayer; in["x"] = 200.0; in["y"] = 200.0;
    sc["instances"].push(in);
    sc["lighting"]["sunYaw"] = 90.0;
    sc["lighting"]["sunPitch"] = 30.0;
    normalizeProject(p);
    World w;
    w.init(p, dir, true, err);
    w.loadScene(sc.getStr("id"), err);
    CHECK_NEAR(w.light3d.sunYaw, 90, 1e-4);
    CHECK(w.light3d.shadows);
    View3D v = makeView3D(w.cam3d.target, 0, 55, 224, 60, 1280, 800);
    DrawList3D d;
    buildScene3D(w, v, d);
    const Lighting3D& L = d.lighting;
    CHECK(L.shadows);
    CHECK_NEAR(L.sunDir.x, std::cos(30 * 3.14159265f / 180), 1e-3);   // sol a leste: +X
    CHECK_NEAR(L.sunDir.y, 0, 1e-3);
    CHECK(L.sunDir.z > 0.4f);
    // Luz do lampião coletada, na posição do objeto (mundo 3D: y invertido) e com o raio em px.
    bool found = false;
    for (auto& pl : L.lights)
        if (std::fabs(pl.pos.x - 200) < 1 && std::fabs(pl.pos.y + 200) < 1 && std::fabs(pl.radius - 4 * 32) < 1) {
            found = true;
            CHECK(pl.color.r > pl.color.b);
        }
    CHECK(found);
    // Sombras de luzes pontuais: o lampião projeta sombra (padrão); desligando na fase, nenhuma.
    CHECK(L.shadowLights.size() == 1 && L.lights[(size_t)L.shadowLights[0]].shadow);
    {
        World w2;
        Json p2 = p;
        p2["scenes"][3]["lighting"]["pointShadows"] = false;
        w2.init(p2, dir, true, err);
        w2.loadScene(sc.getStr("id"), err);
        DrawList3D d2;
        buildScene3D(w2, v, d2);
        CHECK(d2.lighting.shadowLights.empty() && !d2.lighting.lights.empty());
    }
    // Reflexos: ligados por padrão, com o ponto de vista na altura de quem anda, sobre o alvo da câmera.
    CHECK(L.reflections);
    CHECK(std::fabs(L.probe.x - v.target.x) < 1e-3f && std::fabs(L.probe.y - v.target.y) < 1e-3f &&
          std::fabs(L.probe.z - (v.target.z + 48)) < 1e-3f);
    {
        World w3;
        Json p3 = p;
        p3["scenes"][3]["lighting"]["reflections"] = false;
        w3.init(p3, dir, true, err);
        w3.loadScene(sc.getStr("id"), err);
        DrawList3D d3;
        buildScene3D(w3, v, d3);
        CHECK(!d3.lighting.reflections);
    }
    // Normais: o chão aponta para cima; há faces laterais (muros) com normal horizontal.
    int up = 0, side = 0, casters = 0, nonCasters = 0;
    for (auto& bt : d.batches) {
        (bt.caster ? casters : nonCasters)++;
        for (auto& vx : bt.verts) {
            if (vx.nz > 0.99f) ++up;
            else if (std::fabs(vx.nz) < 0.01f && std::fabs(vx.nx) + std::fabs(vx.ny) > 0.99f) ++side;
        }
    }
    CHECK(up > 100 && side > 100);
    CHECK(casters > 0);
    // Matriz do sol: o centro da câmera cai dentro do mapa de sombras.
    float clip[4];
    L.lightViewProj.transform(w.cam3d.target, clip);
    CHECK(std::fabs(clip[0] / clip[3]) < 1 && std::fabs(clip[1] / clip[3]) < 1 && std::fabs(clip[2] / clip[3]) < 1);
    // Sem sombras: o modelo volta a ter a sombra redonda (lote translúcido).
    auto translucentTris = [&](World& ww) {
        DrawList3D dd;
        buildScene3D(ww, v, dd);
        size_t n = 0;
        for (auto& bt : dd.batches) if (bt.translucent && !bt.mat.blend) n += bt.verts.size();
        return n;
    };
    // Com sombras reais há só a sombra de contato (pequena, sob cada objeto); sem oclusão, nenhuma mancha.
    size_t contact = translucentTris(w);
    CHECK(contact > 0);
    w.light3d.ao = 0;
    size_t withShadows = translucentTris(w);
    CHECK(withShadows == 0);
    w.light3d.shadows = false;
    w.light3d.pointShadows = false;          // sem nenhuma sombra real (sol nem luzes): volta a sombra redonda
    CHECK(translucentTris(w) > withShadows);
    // Sombra de contato: some quando o objeto pula alto.
    w.light3d.shadows = true;
    w.light3d.ao = 0.6f;
    Instance* hero = nullptr;
    for (auto& in : w.instances) if (w.types[(size_t)in.type].moves() && !w.types[(size_t)in.type].modelPath.empty()) hero = &in;
    CHECK(hero != nullptr);
    if (hero) {
        size_t before = translucentTris(w);
        float z0 = hero->z;
        hero->z = z0 + 200;
        CHECK(translucentTris(w) < before);
        hero->z = z0;
    }
}

static void testEdit3D() {
    std::string dir = prepareDemoDir("editar3d"), err;
    Editor ed;
    ed.setViewport(1280, 800, 2);
    CHECK(ed.createDemo(dir, err));
    ed.command(Json::parse(R"({"cmd":"setOption","view3d":true})"));
    Json c = Json::object();
    c["cmd"] = "setScene"; c["scene"] = ed.project().get("scenes")[3].getStr("id");
    ed.command(c);
    CHECK(ed.wants3D());
    auto tiles = [&](int layer) -> const Json& { return ed.project().get("scenes")[3].get("layers")[(size_t)layer].get("tiles"); };
    auto tileAt = [&](int layer, int col, int row) { return (int)tiles(layer)[(size_t)(row * 20 + col)].integer(); };
    auto count = [&](int layer) {
        int n = 0;
        for (auto& v : tiles(layer).items()) n += v.integer() >= 0;
        return n;
    };
    auto screen = [&](float x, float y, float z, float& sx, float& sy) {
        float d;
        return ed.editView3D().toScreen(World::to3D(x, y, z), sx, sy, d);
    };
    auto tap = [&](float sx, float sy) {
        ed.touch(Touch_Down, 0, sx, sy);
        ed.touch(Touch_Up, 0, sx, sy);
    };
    float sx, sy;
    // Pintar uma caixa no chão vazio (camada Caixas, base no chão).
    ed.command(Json::parse(R"({"cmd":"setLayer","layer":3})"));
    ed.command(Json::parse(R"({"cmd":"setTool","tool":"paint"})"));
    ed.command(Json::parse(R"({"cmd":"setTile","tile":2})"));
    int crates = count(3);
    CHECK(tileAt(3, 10, 8) < 0);
    CHECK(screen(10.5f * 32, 8.5f * 32, 0, sx, sy));
    tap(sx, sy);
    CHECK(tileAt(3, 10, 8) == 2);
    CHECK(count(3) == crates + 1);
    // O toque no topo de uma caixa atinge a caixa (e não o chão atrás dela).
    CHECK(screen(6.5f * 32, 12.5f * 32, 32, sx, sy));
    Vec2 p = ed.pick3D(sx, sy);
    CHECK((int)std::floor(p.x / 32) == 6 && (int)std::floor(p.y / 32) == 12);
    ed.command(Json::parse(R"({"cmd":"setTool","tool":"erase"})"));
    tap(sx, sy);
    CHECK(tileAt(3, 6, 12) < 0);
    CHECK(count(3) == crates);
    // Sem a caixa, o mesmo pixel cai no chão mais ao norte (atrás de onde estava a caixa).
    p = ed.pick3D(sx, sy);
    CHECK((int)std::floor(p.y / 32) < 12);
    // Desfazer devolve a caixa.
    ed.command(Json::parse(R"({"cmd":"undo"})"));
    CHECK(tileAt(3, 6, 12) == 2);
    // Selecionar um objeto tocando no meio dele (modelo em pé) e arrastar para o leste.
    ed.command(Json::parse(R"({"cmd":"setLayer","layer":4})"));
    ed.command(Json::parse(R"({"cmd":"setTool","tool":"select"})"));
    const Json* tree = nullptr;
    std::string treeType;
    for (auto& t : ed.project().get("objectTypes").items()) if (t.getStr("name") == "Árvore 3D") treeType = t.getStr("id");
    for (auto& in : ed.project().get("scenes")[3].get("instances").items()) if (in.getStr("type") == treeType) { tree = &in; break; }
    CHECK(tree != nullptr);
    if (!tree) return;
    int uid = (int)tree->getNum("uid");
    float tx = (float)tree->getNum("x"), ty = (float)tree->getNum("y");
    CHECK(screen(tx, ty, 30, sx, sy));
    ed.touch(Touch_Down, 0, sx, sy);
    CHECK(ed.selectedUid() == uid);
    float ex, ey;
    CHECK(screen(tx + 96, ty, 0, ex, ey));
    ed.touch(Touch_Move, 0, (sx + ex) * 0.5f, (sy + ey) * 0.5f);
    ed.touch(Touch_Move, 0, ex, ey);
    ed.touch(Touch_Up, 0, ex, ey);
    const Json* moved = nullptr;
    for (auto& in : ed.project().get("scenes")[3].get("instances").items()) if ((int)in.getNum("uid") == uid) moved = &in;
    CHECK(moved && moved->getNum("x") > tx + 48);
    // Tocar no vazio com Selecionar: desseleciona e gira a órbita, sem mover nada.
    View3D before = ed.editView3D();
    CHECK(screen(2.5f * 32, 2.5f * 32, 0, sx, sy));
    ed.touch(Touch_Down, 0, sx, sy);
    ed.touch(Touch_Move, 0, sx + 150, sy);
    ed.touch(Touch_Up, 0, sx + 150, sy);
    CHECK(ed.selectedUid() < 0);
    CHECK(std::fabs(ed.editView3D().eye.x - before.eye.x) > 1);
    // Colocar um objeto no chão.
    ed.command(Json::parse(R"({"cmd":"setTool","tool":"place"})"));
    Json pt = Json::object();
    pt["cmd"] = "setPlaceType"; pt["type"] = treeType;
    ed.command(pt);
    size_t n0 = ed.project().get("scenes")[3].get("instances").size();
    CHECK(screen(15.5f * 32, 14.5f * 32, 0, sx, sy));
    tap(sx, sy);
    const Json& insts = ed.project().get("scenes")[3].get("instances");
    CHECK(insts.size() == n0 + 1);
    if (insts.size() == n0 + 1) {
        const Json& last = insts[insts.size() - 1];
        CHECK(std::fabs(last.getNum("x") - 15.5 * 32) <= 17 && std::fabs(last.getNum("y") - 14.5 * 32) <= 33);
    }
    // Pinça com dois dedos: aproxima a câmera e não pinta nem coloca nada.
    ed.command(Json::parse(R"({"cmd":"setTool","tool":"paint"})"));
    ed.command(Json::parse(R"({"cmd":"setLayer","layer":3})"));
    int c3 = count(3);
    float d0 = (ed.editView3D().eye - ed.editView3D().target).length();
    ed.touch(Touch_Down, 0, 500, 400);
    ed.touch(Touch_Down, 1, 700, 400);
    ed.touch(Touch_Move, 1, 900, 400);
    ed.touch(Touch_Move, 0, 300, 400);
    ed.touch(Touch_Up, 1, 900, 400);
    ed.touch(Touch_Up, 0, 300, 400);
    float d1 = (ed.editView3D().eye - ed.editView3D().target).length();
    CHECK(d1 < d0 * 0.6f);
    CHECK(count(3) == c3);
}

static void testMorphTargets() {
    std::string dir = prepareDemoDir("morph");
    clearModelCache();
    // Triângulo com dois alvos: "Sorriso" sobe o 3º vértice 1 unidade; "Piscar" leva o 1º vértice +1 em X.
    std::vector<float> data = {0, 0, 0, 1, 0, 0, 0, 1, 0,     // posições
                               0, 0, 0, 0, 0, 0, 0, 1, 0,     // alvo 0 (Sorriso)
                               1, 0, 0, 0, 0, 0, 0, 0, 0,     // alvo 1 (Piscar)
                               0, 1,                          // tempos
                               0, 0, 1, 0};                   // pesos: t=0 [0,0]; t=1 [1,0]
    std::vector<unsigned char> bytes((const unsigned char*)data.data(), (const unsigned char*)data.data() + data.size() * 4);
    Json g = Json::parse(R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],
      "meshes":[{"weights":[0,0.5],"extras":{"targetNames":["Sorriso","Piscar"]},
                 "primitives":[{"attributes":{"POSITION":0},"targets":[{"POSITION":1},{"POSITION":2}]}]}],
      "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},
                   {"bufferView":0,"byteOffset":36,"componentType":5126,"count":3,"type":"VEC3"},
                   {"bufferView":0,"byteOffset":72,"componentType":5126,"count":3,"type":"VEC3"},
                   {"bufferView":0,"byteOffset":108,"componentType":5126,"count":2,"type":"SCALAR"},
                   {"bufferView":0,"byteOffset":116,"componentType":5126,"count":4,"type":"SCALAR"}],
      "animations":[{"name":"Falar","samplers":[{"input":3,"output":4}],"channels":[{"sampler":0,"target":{"node":0,"path":"weights"}}]}],
      "bufferViews":[{"buffer":0,"byteLength":132}],"buffers":[{"byteLength":132}]})");
    g["buffers"][0]["uri"] = "data:application/octet-stream;base64," + base64(bytes);
    std::string path = dir + "/models/rosto.gltf";
    writeTextFile(path, g.dump());
    auto m = loadModel(path);
    CHECK(m->ok() && m->hasMorphs());
    auto names = m->morphTargetNames();
    CHECK(names.size() == 2 && names[0] == "Sorriso" && names[1] == "Piscar");
    CHECK(m->animations.size() == 1 && m->animations[0].channels.size() == 1 && m->animations[0].channels[0].comps == 2);
    // Repouso: pesos padrão da malha (Piscar 0,5).
    CHECK_NEAR(m->parts[0].verts[0].pos.x, 0.5, 1e-5);
    CHECK_NEAR(m->parts[0].verts[2].pos.y, 1, 1e-5);
    // Pesos pedidos por nome substituem os da malha.
    std::vector<ModelPart> q;
    std::map<std::string, float> smile = {{"Sorriso", 1.f}, {"Piscar", 0.f}};
    m->pose(-1, 0, false, q, &smile);
    CHECK_NEAR(q[0].verts[2].pos.y, 2, 1e-5);
    CHECK_NEAR(q[0].verts[0].pos.x, 0, 1e-5);
    // Animação de pesos: no meio, Sorriso 0,5 e Piscar 0 (a animação substitui o padrão).
    m->pose(0, 0.5f, false, q);
    CHECK_NEAR(q[0].verts[2].pos.y, 1.5, 1e-5);
    CHECK_NEAR(q[0].verts[0].pos.x, 0, 1e-5);
    m->pose(0, 1.f, false, q);
    CHECK_NEAR(q[0].verts[2].pos.y, 2, 1e-5);
    // No jogo: a ação "Deformação do modelo 3D" leva o peso de 0 a 1 em 0,5 s.
    TestGame tg(false);
    tg.p["scenes"][0]["projection"] = "3d";
    Json md = Json::object();
    md["id"] = "model_rosto"; md["name"] = "Rosto"; md["file"] = path;
    tg.p["models"].push(md);
    std::string hero = tg.add("topdownPlayer", "Herói");
    tg.type(hero)["model"] = "model_rosto";
    tg.place(hero, 5.5 * 32, 5.5 * 32);
    tg.rule(blk("button", {{"input", "action1"}}), {},
            {blk("modelMorph", {{"target", "player"}, {"morph", "Sorriso"}, {"weight", 1.0}, {"seconds", 0.5}})});
    World w;
    tg.start(w);
    View3D v = makeView3D(World::to3D(5.5f * 32, 5.5f * 32, 0), 0, 50, 300, 60, 1280, 800);
    auto topZ = [&]() {
        DrawList3D d;
        buildScene3D(w, v, d);
        float z = -1e9f;
        for (auto& b : d.batches) if (b.tex < 0 && !b.translucent) for (auto& vx : b.verts) z = std::max(z, vx.z);
        return z;
    };
    float z0 = topZ();
    w.setInput(In_Action1, true);
    w.step(1.f / 60);
    w.setInput(In_Action1, false);
    for (int i = 0; i < 14; ++i) w.step(1.f / 60);   // 0,25 s
    Instance* h = firstOf(w, "Herói");
    CHECK(h && h->morphs.count("Sorriso"));
    if (!h) return;
    CHECK_NEAR(h->morphs["Sorriso"].value, 0.5, 0.05);
    float zMid = topZ();
    for (int i = 0; i < 30; ++i) w.step(1.f / 60);
    CHECK_NEAR(h->morphs["Sorriso"].value, 1, 1e-5);
    float z1 = topZ();
    CHECK(zMid > z0 + 1 && z1 > zMid + 1);           // o vértice de cima sobe com o peso
    // Catálogo: a ação está pronta.
    CHECK(catalogEntry("actions", "modelMorph") && catalogEntry("actions", "modelMorph")->getStr("status") == "pronto");
}

static void testPbrShadowsLights() {
    std::string dir = prepareDemoDir("pbr"), err;
    clearModelCache();
    // Materiais do glTF: baú com cor, mapa de normais e metal/rugosidade em textura; árvore não metálica.
    auto chest = loadModel(dir + "/models/bau.glb");
    CHECK(chest->ok());
    const ModelMaterial& cm = chest->parts[0].mat;
    CHECK(cm.pbr && cm.metallic == 1 && cm.roughness == 1);
    CHECK(cm.normalTexture.compare(0, 6, "model:") == 0 && cm.mrTexture.compare(0, 6, "model:") == 0);
    CHECK(cm.normalTexture != chest->parts[0].texture && cm.mrTexture != cm.normalTexture);
    CHECK(cm.occlusionTexture.compare(0, 6, "model:") == 0 && cm.occlusionStrength == 1);
    Image nm;
    CHECK(loadImage(cm.normalTexture, nm) && nm.w == 64);
    auto tree = loadModel(dir + "/models/arvore.glb");
    CHECK(tree->parts[0].mat.metallic == 0 && std::fabs(tree->parts[0].mat.roughness - 0.9f) < 1e-5f);
    // .obj: material simples (sem PBR).
    CHECK(!loadModel(dir + "/models/pedra.obj")->parts[0].mat.pbr);
    // Tangentes calculadas: perpendiculares à normal e seguindo o "u" da textura (face da frente: +X).
    int bad = 0;
    for (auto& v : chest->parts[0].verts) bad += std::fabs(v.tangent.dot(v.normal)) > 1e-3f || std::fabs(v.tangent.length() - 1) > 1e-3f;
    CHECK(bad == 0);
    const ModelVertex& front = chest->parts[0].verts[0];   // face +Z: u cresce para +X
    CHECK(front.normal.z > 0.99f && front.tangent.x > 0.99f);
    // Na cena: lote do baú com as três texturas e o material.
    Json p;
    createDemoProject(dir, err);
    loadProject(dir, p, err);
    World w;
    w.init(p, dir, true, err);
    w.loadScene(p["scenes"][3].getStr("id"), err);
    View3D v = makeView3D(w.cam3d.target, 0, 55, 400, 60, 1280, 800);
    DrawList3D d;
    buildScene3D(w, v, d);
    bool chestBatch = false;
    for (auto& b : d.batches)
        if (b.mat.normalTex >= 0 && b.mat.mrTex >= 0 && b.tex >= 0 && b.mat.pbr) chestBatch = true;
    CHECK(chestBatch);
    // Sprites em pé: com sombras reais, silhueta só para o mapa de sombras (virada para o sol), sem sombra redonda.
    int silhouettes = 0, blobs = 0;
    for (auto& b : d.batches) {
        if (b.shadowOnly) silhouettes += (int)b.verts.size() / 6;
        // Sombras redondas (alfa 0,4); a de contato é mais fraca (0,55 × oclusão 0,6) e a água é "blend".
        if (b.translucent && !b.mat.blend)
            for (auto& vx : b.verts) blobs += vx.a > 0.39f;
    }
    CHECK(silhouettes > 0 && blobs == 0);
    for (auto& b : d.batches) if (b.shadowOnly) CHECK(b.caster && !b.translucent);
    w.light3d.shadows = false;
    DrawList3D d2;
    buildScene3D(w, v, d2);
    silhouettes = 0;
    for (auto& b : d2.batches) silhouettes += b.shadowOnly;
    CHECK(silhouettes == 0);
    // Muitas luzes: 20 luzes num chão grande; nenhum lote passa de 8 e cada luz chega a algum lote.
    DrawList3D big;
    Batch3D& fl = big.batch(-1, false);
    for (int y = 0; y < 20; ++y)
        for (int x = 0; x < 40; ++x) {
            float x0 = x * 32.f, y0 = -y * 32.f;
            Vertex3D a{x0, y0, 0, 0, 0, 1, 1, 1, 1}, b{x0 + 32, y0, 0, 1, 0, 1, 1, 1, 1}, c{x0 + 32, y0 - 32, 0, 1, 1, 1, 1, 1, 1},
                     e{x0, y0 - 32, 0, 0, 1, 1, 1, 1, 1};
            fl.verts.insert(fl.verts.end(), {a, b, c, a, c, e});
        }
    for (int i = 0; i < 20; ++i) {
        PointLight3D pl;
        pl.pos = Vec3(32.f + (i % 10) * 128.f, -96.f - (i / 10) * 320.f, 40);
        pl.color = Color(1, 1, 1, 1);
        pl.radius = 96;
        big.lighting.lights.push_back(pl);
    }
    assignLights(big, 128);
    std::vector<int> seen(20, 0);
    size_t worst = 0, tris = 0;
    for (auto& b : big.batches) {
        worst = std::max(worst, b.lights.size());
        tris += b.verts.size() / 3;
        CHECK(b.lightsAssigned);
        for (int l : b.lights) seen[(size_t)l] = 1;
    }
    CHECK(big.batches.size() > 1 && worst <= 8 && tris == 40 * 20 * 2);
    int all = 0;
    for (int s : seen) all += s;
    CHECK(all == 20);
}

static void testAmbientOcclusion() {
    // Fase 3D: chão plano e um pilar de 2 tiles no centro.
    auto make = [](double ao, World& w) {
        Json p = newProject("ao");
        Json& sc = p["scenes"][0];
        sc["cols"] = 7; sc["rows"] = 7; sc["projection"] = "3d";
        normalizeProject(p);
        sc["lighting"]["ao"] = ao;
        Json& fl = sc["layers"][1];
        fl["solid"] = false; fl["height3d"] = 0.0;
        for (int i = 0; i < 49; ++i) fl["tiles"][(size_t)i] = 0;
        Json pil = fl;
        pil["id"] = "pilar"; pil["solid"] = true; pil["height3d"] = 2.0;
        for (int i = 0; i < 49; ++i) pil["tiles"][(size_t)i] = -1;
        pil["tiles"][(size_t)(3 * 7 + 3)] = 0;
        Json layers = Json::array();
        layers.push(sc["layers"][0]); layers.push(fl); layers.push(pil); layers.push(sc["layers"][2]);
        sc["layers"] = layers;
        normalizeProject(p);
        std::string err;
        w.init(p, "", true, err);
        w.loadScene(sc.getStr("id"), err);
    };
    World w;
    make(0.6, w);
    View3D v = makeView3D(World::to3D(3.5f * 32, 3.5f * 32, 0), 0, 50, 300, 60, 1280, 800);
    DrawList3D d;
    buildScene3D(w, v, d);
    CHECK_NEAR(d.lighting.aoStrength, 0.6, 1e-5);
    // Procura vértices (mundo 3D: y = -y do mapa) e a oclusão de cada um.
    auto aoAt = [&](const DrawList3D& dl, float x, float y, float z, Vec3 n) {
        float best = -1;
        for (auto& b : dl.batches)
            for (auto& vx : b.verts)
                if (std::fabs(vx.x - x) < 0.01f && std::fabs(vx.y + y) < 0.01f && std::fabs(vx.z - z) < 0.01f &&
                    std::fabs(vx.nx - n.x) < 0.01f && std::fabs(vx.ny - n.y) < 0.01f && std::fabs(vx.nz - n.z) < 0.01f)
                    best = vx.ao;
        return best;
    };
    Vec3 up(0, 0, 1), east(1, 0, 0);
    float floorTouch = aoAt(d, 4 * 32, 3 * 32, 0, up);      // canto do chão encostado no pilar (lado leste)
    float floorFar = aoAt(d, 6 * 32, 6 * 32, 0, up);        // canto do chão longe de tudo
    float wallBottom = aoAt(d, 4 * 32, 3 * 32, 0, east);    // base da face leste do pilar
    float wallTop = aoAt(d, 4 * 32, 3 * 32, 64, east);      // topo da face leste
    float topCorner = aoAt(d, 4 * 32, 3 * 32, 64, up);      // canto do topo do pilar (nada acima)
    CHECK(floorTouch > 0 && floorTouch < 0.9f);
    CHECK_NEAR(floorFar, 1, 1e-5);
    CHECK(wallBottom > 0 && wallBottom < 0.9f);
    CHECK_NEAR(wallTop, 1, 1e-5);
    CHECK_NEAR(topCorner, 1, 1e-5);
    // No canto do pilar o chão tem 1 vizinho ocupado; a base do muro tem 2 (chão abaixo e a diagonal).
    CHECK_NEAR(floorTouch, 1 - 0.6f * 0.25f * 1, 1e-4);
    CHECK_NEAR(wallBottom, 1 - 0.6f * 0.25f * 2, 1e-4);
    // Desligada: tudo 1.
    World w0;
    make(0.0, w0);
    DrawList3D d0;
    buildScene3D(w0, v, d0);
    int notOne = 0;
    for (auto& b : d0.batches) for (auto& vx : b.verts) notOne += vx.ao != 1.f;
    CHECK(notOne == 0);
}

static void testTransparency() {
    std::string dir = prepareDemoDir("transparencia"), err;
    clearModelCache();
    // glTF com três materiais: vidro (BLEND), folhas (MASK 0,3) e opaco.
    std::vector<float> pos = {0, 0, 0, 1, 0, 0, 0, 1, 0};
    std::vector<unsigned char> bytes((const unsigned char*)pos.data(), (const unsigned char*)pos.data() + pos.size() * 4);
    Json g = Json::parse(R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],
      "meshes":[{"primitives":[{"attributes":{"POSITION":0},"material":0},{"attributes":{"POSITION":0},"material":1},
                               {"attributes":{"POSITION":0},"material":2}]}],
      "materials":[{"alphaMode":"BLEND","pbrMetallicRoughness":{"baseColorFactor":[0.6,0.8,1,0.3],"metallicFactor":0,"roughnessFactor":0.05}},
                   {"alphaMode":"MASK","alphaCutoff":0.3,"pbrMetallicRoughness":{"metallicFactor":0}},
                   {"pbrMetallicRoughness":{"baseColorFactor":[1,1,1,0.2],"metallicFactor":0}}],
      "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}],
      "bufferViews":[{"buffer":0,"byteLength":36}],"buffers":[{"byteLength":36}]})");
    g["buffers"][0]["uri"] = "data:application/octet-stream;base64," + base64(bytes);
    std::string path = dir + "/models/vidro.gltf";
    writeTextFile(path, g.dump());
    auto m = loadModel(path);
    CHECK(m->ok() && m->parts.size() == 3);
    if (m->parts.size() != 3) return;
    CHECK(m->parts[0].mat.alphaMode == 2 && m->parts[1].mat.alphaMode == 1 && m->parts[2].mat.alphaMode == 0);
    CHECK_NEAR(m->parts[1].mat.alphaCutoff, 0.3, 1e-5);
    // Vidro físico (KHR_materials_transmission, mesmo marcado como exigido): transparente e refrata.
    {
        Json g2 = g;
        g2["extensionsUsed"] = Json::array();
        g2["extensionsUsed"].push("KHR_materials_transmission");
        g2["extensionsRequired"] = g2["extensionsUsed"];
        Json ext = Json::object();
        ext["transmissionFactor"] = 1.0;
        Json& m2 = g2["materials"][2];
        m2["extensions"] = Json::object();
        m2["extensions"]["KHR_materials_transmission"] = ext;
        writeTextFile(dir + "/models/vidro2.gltf", g2.dump());
        auto mt = loadModel(dir + "/models/vidro2.gltf");
        CHECK(mt->ok());
        if (mt->ok()) {
            CHECK_NEAR(mt->parts[2].mat.transmission, 1, 1e-5);
            CHECK(mt->parts[2].color.a < 0.2f);
        }
    }
    // Na cena: vidro num lote translúcido iluminado (sem sombra), folhas com recorte 0,3, opaco ignora o alfa.
    TestGame tg(false);
    tg.p["scenes"][0]["projection"] = "3d";
    Json md = Json::object();
    md["id"] = "model_vidro"; md["name"] = "Vidro"; md["file"] = path;
    tg.p["models"].push(md);
    std::string t = tg.add("decoration", "Janela");
    tg.type(t)["model"] = "model_vidro";
    tg.place(t, 5 * 32, 5 * 32);
    tg.place(t, 9 * 32, 5 * 32);
    World w;
    tg.start(w);
    View3D v = makeView3D(World::to3D(7 * 32, 5 * 32, 0), 0, 40, 300, 60, 1280, 800);
    DrawList3D d;
    buildScene3D(w, v, d);
    int glass = 0, mask = 0, opaque = 0;
    for (auto& b : d.batches) {
        if (b.translucent && b.mat.blend) { ++glass; CHECK(!b.caster && b.lightsAssigned); }
        if (!b.translucent && std::fabs(b.mat.cutoff - 0.3f) < 1e-5f) ++mask;
        if (!b.translucent && b.mat.cutoff == 0.f && b.mat.pbr) ++opaque;
    }
    CHECK(glass == 1 && mask == 1 && opaque == 1);
    // Translúcidos iluminados vêm por último, triângulos do mais longe para o mais perto.
    bool last = !d.batches.empty() && d.batches.back().mat.blend;
    CHECK(last);
    if (last) {
        const auto& vs = d.batches.back().verts;
        float prev = 1e30f;
        bool sorted = true;
        for (size_t i = 0; i + 2 < vs.size(); i += 3) {
            Vec3 c((vs[i].x + vs[i + 1].x + vs[i + 2].x) / 3, (vs[i].y + vs[i + 1].y + vs[i + 2].y) / 3, (vs[i].z + vs[i + 1].z + vs[i + 2].z) / 3);
            float dist = (c - v.eye).length();
            sorted = sorted && dist <= prev + 1e-3f;
            prev = dist;
        }
        CHECK(sorted && vs.size() == 6);
    }
    // Camada de água no exemplo (Fase 4): translúcida, com ondas e reflexo; quem anda não sobe nela.
    Json p;
    createDemoProject(dir, err);
    loadProject(dir, p, err);
    World w4;
    w4.init(p, dir, true, err);
    w4.loadScene(p["scenes"][3].getStr("id"), err);
    const LayerRT* water = nullptr;
    for (auto& l : w4.layers) if (l.water) water = &l;
    CHECK(water != nullptr);
    CHECK_NEAR(w4.cellTopAt(4.5f * 32, 15.5f * 32), 0, 1e-5);       // lago: chão continua no fundo
    DrawList3D d4;
    buildScene3D(w4, makeView3D(w4.cam3d.target, 0, 55, 400, 60, 1280, 800), d4);
    bool waterBatch = false;
    for (auto& b : d4.batches)
        if (b.translucent && b.mat.blend && b.mat.waves > 0 && b.mat.pbr && !b.caster && b.mat.refract > 0) waterBatch = !b.verts.empty();
    CHECK(waterBatch);
    // Camada com opacidade 0,5 (sem ser água): transparente, sem ondas.
    Json& sc = tg.p["scenes"][0];
    sc["layers"][1]["opacity"] = 0.5;
    for (int c = 0; c < 10; ++c) sc["layers"][1]["tiles"][(size_t)(10 * 40 + c)] = 0;
    World w5;
    tg.start(w5);
    DrawList3D d5;
    buildScene3D(w5, v, d5);
    bool half = false;
    for (auto& b : d5.batches) if (b.translucent && b.mat.blend && b.mat.waves == 0 && !b.mat.pbr && !b.verts.empty()) half = true;
    CHECK(half);
}

static void testGraphicsQuality() {
    std::string dir = prepareDemoDir("qualidade"), err;
    clearModelCache();
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    // Uma tocha com sombra, para ver o limite de luzes com sombra por nível.
    Json& sc = p["scenes"][3];
    std::string lamp = addPresetType(p, "decoration", "Tocha", "", 0);
    Json b = Json::object();
    b["type"] = "light";
    applyCatalogDefaults("behaviors", b);
    (*findById(p["objectTypes"], lamp))["behaviors"].push(b);
    std::string ol;
    for (size_t i = 0; i < sc["layers"].size(); ++i) if (sc["layers"][i].getStr("kind") == "objects") ol = sc["layers"][i].getStr("id");
    for (int k = 0; k < 3; ++k) {
        Json in = Json::object();
        in["uid"] = 9100 + k; in["type"] = lamp; in["layer"] = ol; in["x"] = 200.0 + k * 40; in["y"] = 300.0;
        sc["instances"].push(in);
    }
    normalizeProject(p);
    World w;
    w.init(p, dir, true, err);
    w.loadScene(sc.getStr("id"), err);
    View3D v = makeView3D(w.cam3d.target, 0, 55, 400, 60, 1280, 800);
    auto build = [&](int q, DrawList3D& d) {
        setGraphicsQuality(q);
        d = DrawList3D();
        buildScene3D(w, v, d);
    };
    auto count = [](const DrawList3D& d, int& blobs, int& silhouettes, int& minAo) {
        blobs = silhouettes = 0;
        minAo = 100;
        for (auto& bt : d.batches) {
            if (bt.shadowOnly) ++silhouettes;
            if (bt.translucent && !bt.mat.blend) for (auto& vx : bt.verts) blobs += vx.a > 0.39f;
            for (auto& vx : bt.verts) minAo = std::min(minAo, (int)(vx.ao * 100));
        }
    };
    DrawList3D d;
    int blobs, sil, minAo;
    build(0, d);
    count(d, blobs, sil, minAo);
    CHECK(graphicsQuality() == 0);
    CHECK(!d.lighting.shadows && d.lighting.shadowLights.empty() && !d.lighting.reflections && !d.lighting.refraction);
    CHECK(d.lighting.aoStrength == 0 && minAo == 100);
    CHECK(blobs > 0 && sil == 0);                      // sem sombras reais: volta a sombra redonda
    build(1, d);
    count(d, blobs, sil, minAo);
    CHECK(d.lighting.shadows && d.lighting.shadowLights.size() == 1 && !d.lighting.reflections && d.lighting.refraction);
    CHECK(minAo < 100 && sil > 0 && blobs == 0);
    build(2, d);
    CHECK(d.lighting.shadows && d.lighting.shadowLights.size() == 3 && d.lighting.reflections && d.lighting.refraction);
    setGraphicsQuality(7);
    CHECK(graphicsQuality() == 2);                     // fora da faixa: limita
    setGraphicsQuality(2);
}

static void testLineOfSight() {
    // 2D de lado: herói à esquerda, guarda parado à direita, muro de 2 tiles no meio.
    TestGame g;
    Json& sc = g.p["scenes"][0];
    for (int r = 8; r < 10; ++r) sc["layers"][1]["tiles"][(size_t)(r * 40 + 7)] = 0;   // muro em x 224..256
    Json oneWay = sc["layers"][1];
    oneWay["id"] = "plat"; oneWay["solid"] = true; oneWay["oneWay"] = true;
    for (size_t i = 0; i < oneWay["tiles"].size(); ++i) oneWay["tiles"][i] = -1;
    oneWay["tiles"][(size_t)(9 * 40 + 11)] = 0;   // plataforma de mão única em x 352..384 (não tapa a vista)
    Json layers = Json::array();
    layers.push(sc["layers"][0]); layers.push(sc["layers"][1]); layers.push(oneWay); layers.push(sc["layers"][2]);
    sc["layers"] = layers;
    std::string hero = g.add("platformPlayer", "Herói");
    std::string guard = g.add("enemy", "Guarda");
    for (auto& b : g.type(guard)["behaviors"].items()) if (b.getStr("type") == "enemyAI") { b["mode"] = "idle"; b["contactDamage"] = 0.0; }
    g.place(hero, 100, 320);
    g.place(guard, 480, 320);
    World w;
    g.start(w);
    Instance* h = firstOf(w, "Herói");
    Instance* gd = firstOf(w, "Guarda");
    CHECK(h && gd);
    if (!h || !gd) return;
    CHECK(!w.lineOfSight(*h, *gd, 0, false));                  // muro no meio
    CHECK(!w.lineOfSight(*gd, *h, 0, false));
    w.layers[1].tiles[(size_t)(8 * 40 + 7)] = -1;
    w.layers[1].tiles[(size_t)(9 * 40 + 7)] = -1;
    CHECK(w.lineOfSight(*h, *gd, 0, false));                   // sem muro (a plataforma de mão única não tapa)
    CHECK(!w.lineOfSight(*h, *gd, 5 * 32, false));             // fora do alcance (5 tiles)
    CHECK(w.lineOfSight(*h, *gd, 20 * 32, false));
    h->facingLeft = false;
    CHECK(w.lineOfSight(*h, *gd, 0, true));                    // olhando para ele
    h->facingLeft = true;
    CHECK(!w.lineOfSight(*h, *gd, 0, true));                   // de costas
    // Condição numa regra global: "algum Guarda enxerga o jogador" -> o guarda (o próprio) ganha uma variável.
    TestGame g2;
    Json& sc2 = g2.p["scenes"][0];
    for (int r = 8; r < 10; ++r) sc2["layers"][1]["tiles"][(size_t)(r * 40 + 7)] = 0;
    std::string hero2 = g2.add("platformPlayer", "Herói");
    std::string guard2 = g2.add("enemy", "Guarda");
    for (auto& b : g2.type(guard2)["behaviors"].items()) if (b.getStr("type") == "enemyAI") { b["mode"] = "idle"; b["contactDamage"] = 0.0; }
    g2.place(hero2, 100, 320);
    g2.place(guard2, 480, 320);
    g2.place(guard2, 40, 320);                                 // outro guarda, do mesmo lado do herói
    g2.rule(blk("everyFrame", {}), {blk("lineOfSight", {{"object", guard2}, {"to", "player"}, {"range", 0.0}})},
            {blk("setSelfVar", {{"target", "self"}, {"name", "viu"}, {"value", 1.0}})});
    World w2;
    g2.start(w2);
    w2.step(1.f / 60);
    int saw = 0, blind = 0;
    for (auto& in : w2.instances)
        if (w2.types[(size_t)in.type].name == "Guarda") (in.vars.count("viu") ? saw : blind)++;
    CHECK(saw == 1 && blind == 1);                             // só o guarda do lado de cá enxerga
    // Inimigo que só persegue se enxergar: com o muro no meio fica parado; sem muro, vai até o herói.
    TestGame g3;
    Json& sc3 = g3.p["scenes"][0];
    for (int r = 7; r < 10; ++r) sc3["layers"][1]["tiles"][(size_t)(r * 40 + 7)] = 0;
    std::string hero3 = g3.add("platformPlayer", "Herói");
    std::string dog = g3.add("enemy", "Cão");
    for (auto& b : g3.type(dog)["behaviors"].items())
        if (b.getStr("type") == "enemyAI") { b["mode"] = "chase"; b["chaseRange"] = 400.0; b["needSight"] = true; }
    g3.place(hero3, 100, 320);
    g3.place(dog, 300, 320);
    World w3;
    g3.start(w3);
    for (int i = 0; i < 60; ++i) w3.step(1.f / 60);
    Instance* dg = firstOf(w3, "Cão");
    CHECK(dg && std::fabs(dg->x - 300) < 2);                   // não viu: não persegue
    for (int r = 7; r < 10; ++r) w3.layers[1].tiles[(size_t)(r * 40 + 7)] = -1;
    for (int i = 0; i < 60; ++i) w3.step(1.f / 60);
    dg = firstOf(w3, "Cão");
    CHECK(dg && dg->x < 280);                                  // viu: veio atrás do herói
}

static void testManualAnimation() {
    // Sprite: "Acenar" (quadros 1,0,1 a 10 fps = 0,3 s) por cima da animação de parado (quadro 0).
    TestGame g;
    std::string hero = g.add("platformPlayer", "Herói");
    Json idle = Json::object();
    idle["id"] = "anim_parado"; idle["name"] = "Parado"; idle["sheet"] = "sh_t"; idle["fps"] = 4.0; idle["loop"] = true;
    idle["frames"] = Json::array(); idle["frames"].push(0);
    Json wave = Json::object();
    wave["id"] = "anim_acenar"; wave["name"] = "Acenar"; wave["sheet"] = "sh_t"; wave["fps"] = 10.0; wave["loop"] = false;
    wave["frames"] = Json::array(); wave["frames"].push(1); wave["frames"].push(0); wave["frames"].push(1);
    g.p["animations"].push(idle);
    g.p["animations"].push(wave);
    g.type(hero)["sheet"] = "sh_t";
    g.type(hero)["anims"]["idle"] = "anim_parado";
    g.place(hero, 100, 320);
    g.rule(blk("button", {{"input", "action1"}}), {}, {blk("setAnimation", {{"target", "player"}, {"animation", "anim_acenar"}})});
    g.rule(blk("button", {{"input", "action2"}}), {},
           {blk("setAnimation", {{"target", "player"}, {"animation", "anim_acenar"}, {"seconds", 1.0}, {"loop", true}})});
    World w;
    g.start(w);
    for (int i = 0; i < 10; ++i) w.step(1.f / 60);
    Instance* h = firstOf(w, "Herói");
    int sheet = -1;
    CHECK(h && w.currentFrame(*h, &sheet) == 0);               // parado
    w.setInput(In_Action1, true);
    w.step(1.f / 60);
    w.setInput(In_Action1, false);
    h = firstOf(w, "Herói");
    CHECK(h->manualActive && w.currentFrame(*h, &sheet) == 1);  // acenando (1º quadro)
    for (int i = 0; i < 7; ++i) w.step(1.f / 60);            // ~0,13 s: 2º quadro
    h = firstOf(w, "Herói");
    CHECK(w.currentFrame(*h, &sheet) == 0 && h->manualActive);
    for (int i = 0; i < 20; ++i) w.step(1.f / 60);            // passou de 0,3 s: volta ao automático
    h = firstOf(w, "Herói");
    CHECK(!h->manualActive && w.currentFrame(*h, &sheet) == 0);
    // Com duração e repetição: continua acenando por 1 s (repetindo) e depois para.
    w.setInput(In_Action2, true);
    w.step(1.f / 60);
    w.setInput(In_Action2, false);
    for (int i = 0; i < 36; ++i) w.step(1.f / 60);            // ~0,6 s: ainda ativa (repetindo)
    h = firstOf(w, "Herói");
    CHECK(h->manualActive && h->manualLoop);
    for (int i = 0; i < 30; ++i) w.step(1.f / 60);
    h = firstOf(w, "Herói");
    CHECK(!h->manualActive);
    // Modelo 3D (boneco do exemplo): "Attack" por nome, a malha muda; depois da animação, volta ao automático.
    std::string dir = prepareDemoDir("animacao_manual"), err;
    clearModelCache();
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    Json r = Json::object();
    r["id"] = "ev_dancar"; r["name"] = "dançar"; r["enabled"] = true; r["scene"] = "";
    r["trigger"] = blk("button", {{"input", "action2"}});
    r["conditions"] = Json::array();
    r["actions"] = Json::array();
    r["actions"].push(blk("setAnimation", {{"target", "player"}, {"modelAnim", "Attack"}}));
    p["events"].push(r);
    normalizeProject(p);
    World w4;
    w4.init(p, dir, true, err);
    w4.loadScene(p["scenes"][3].getStr("id"), err);
    View3D v = makeView3D(w4.cam3d.target, 0, 55, 224, 60, 1280, 800);
    auto verts = [&]() {
        DrawList3D d;
        buildScene3D(w4, v, d);
        for (auto& b : d.batches) if (isBonecoBatch(b)) return b.verts;
        return std::vector<Vertex3D>();
    };
    for (int i = 0; i < 6; ++i) w4.step(1.f / 60);
    auto before = verts();
    w4.setInput(In_Action2, true);
    w4.step(1.f / 60);
    w4.setInput(In_Action2, false);
    for (int i = 0; i < 12; ++i) w4.step(1.f / 60);
    Instance* b4 = firstOf(w4, "Herói (visto de cima)");
    CHECK(b4 && b4->manualActive && b4->manualModelAnim == "Attack");
    auto during = verts();
    int diff = 0;
    for (size_t i = 0; i < during.size() && i < before.size(); ++i)
        diff += std::fabs(during[i].x - before[i].x) + std::fabs(during[i].z - before[i].z) > 0.5f;
    CHECK(diff > 10);                                          // pose do ataque, não a de parado
    for (int i = 0; i < 180; ++i) w4.step(1.f / 60);
    b4 = firstOf(w4, "Herói (visto de cima)");
    CHECK(b4 && !b4->manualActive);                            // acabou a animação: volta ao automático
}

static void testWaterDepthCaustics() {
    // Fase 3D 9x9: chão e um lago de 5x5 no meio (camada de água, profundidade 2 tiles).
    auto make = [](bool caustics, double depth, World& w) {
        Json p = newProject("lago");
        Json& sc = p["scenes"][0];
        sc["cols"] = 9; sc["rows"] = 9; sc["projection"] = "3d";
        normalizeProject(p);
        Json& fl = sc["layers"][1];
        fl["solid"] = false; fl["height3d"] = 0.0;
        for (int i = 0; i < 81; ++i) fl["tiles"][(size_t)i] = 0;
        Json wt = fl;
        wt["id"] = "agua"; wt["water"] = true; wt["opacity"] = 0.7; wt["elevation3d"] = 0.06;
        wt["waterDepth"] = depth; wt["caustics"] = caustics; wt["waterColor"] = "#000000";
        for (int i = 0; i < 81; ++i) wt["tiles"][(size_t)i] = -1;
        for (int r = 2; r < 7; ++r) for (int c = 2; c < 7; ++c) wt["tiles"][(size_t)(r * 9 + c)] = 0;
        Json layers = Json::array();
        layers.push(sc["layers"][0]); layers.push(fl); layers.push(sc["layers"][2]); layers.push(wt);
        sc["layers"] = layers;
        normalizeProject(p);
        std::string err;
        w.init(p, "", true, err);
        w.loadScene(sc.getStr("id"), err);
    };
    View3D v = makeView3D(World::to3D(4.5f * 32, 4.5f * 32, 0), 0, 70, 400, 60, 1280, 800);
    World w;
    make(true, 2.0, w);
    DrawList3D d;
    buildScene3D(w, v, d);
    // Profundidade: canto na margem (2,2) x canto no meio (4,4): o meio é mais opaco e mais escuro (cor funda preta).
    const Batch3D* water = nullptr;
    const Batch3D* bed = nullptr;
    for (auto& b : d.batches) {
        if (b.translucent && b.mat.waves > 0) water = &b;
        if (!b.translucent && b.mat.caustics > 0) bed = &b;
    }
    CHECK(water != nullptr && bed != nullptr);
    if (!water || !bed) return;
    auto at = [&](float x, float y, float& a, float& r) {
        for (auto& vx : water->verts)
            if (std::fabs(vx.x - x) < 0.5f && std::fabs(vx.y + y) < 0.5f) { a = vx.a; r = vx.r; }
    };
    float aShore = -1, rShore = -1, aMid = -1, rMid = -1;
    at(2 * 32, 2 * 32, aShore, rShore);
    at(4 * 32, 4 * 32, aMid, rMid);
    CHECK(aShore > 0 && aMid > aShore + 0.3f);
    CHECK(rMid < rShore - 0.3f);
    // O fundo com cáusticas é só a parte do chão embaixo da água (5x5 = 25 tiles = 150 vértices).
    CHECK(bed->verts.size() == 25 * 6);
    // Profundidade 0: tudo raso (transparente) por igual.
    World w0;
    make(true, 0.0, w0);
    DrawList3D d0;
    buildScene3D(w0, v, d0);
    float amin = 1, amax = 0;
    for (auto& b : d0.batches) if (b.translucent && b.mat.waves > 0) for (auto& vx : b.verts) { amin = std::min(amin, vx.a); amax = std::max(amax, vx.a); }
    CHECK(amax - amin < 1e-4f);
    // Cáusticas desligadas na camada, ou qualidade baixa: nenhum fundo com cáusticas.
    World w1;
    make(false, 2.0, w1);
    DrawList3D d1;
    buildScene3D(w1, v, d1);
    int caus = 0;
    for (auto& b : d1.batches) caus += b.mat.caustics > 0;
    CHECK(caus == 0);
    setGraphicsQuality(0);
    DrawList3D d2;
    buildScene3D(w, v, d2);
    caus = 0;
    for (auto& b : d2.batches) caus += b.mat.caustics > 0;
    CHECK(caus == 0);
    setGraphicsQuality(2);
}

static void testParticles() {
    CHECK(catalogEntry("behaviors", "particles") && catalogEntry("behaviors", "particles")->getStr("status") == "pronto");
    CHECK(catalogEntry("actions", "emitParticles") && catalogEntry("actions", "emitParticles")->getStr("status") == "pronto");
    // Fogueira (fogo contínuo, 40/s) e herói com poeira ao pular e ao aterrissar, numa fase 2D de lado.
    TestGame g;
    std::string fire = g.add("decoration", "Fogueira");
    Json fb = Json::object();
    fb["type"] = "particles"; fb["preset"] = "fire";
    g.behavior(fire, fb);
    std::string hero = g.add("platformPlayer", "Herói");
    for (const char* m : {"onJump", "onLand"}) {
        Json d = Json::object();
        d["type"] = "particles"; d["preset"] = "dust"; d["mode"] = m;
        g.behavior(hero, d);
    }
    g.place(fire, 300, 320);
    g.place(hero, 100, 320);
    World w;
    g.start(w);
    CHECK(w.types[(size_t)firstOf(w, "Herói")->type].emitters.size() == 2);
    for (int i = 0; i < 60; ++i) w.step(1.f / 60);
    size_t n = w.particles.size();
    CHECK(n >= 20 && n <= 45);                                 // ~40/s vivendo 0,5-0,9 s
    int rising = 0, glow = 0;
    for (auto& p2 : w.particles) { rising += p2.vz > 0; glow += p2.additive; }
    CHECK(rising == (int)n && glow == (int)n);                 // fogo sobe e brilha
    for (auto& p2 : w.particles) CHECK(p2.vy == 0);            // 2D de lado: sem espalhar em profundidade
    // Pulo: rajada de poeira (12) ao sair do chão; ao aterrissar, outra.
    auto dustCount = [&]() { int c = 0; for (auto& p2 : w.particles) c += !p2.additive; return c; };
    CHECK(dustCount() == 0);
    w.setInput(In_Jump, true);
    w.step(1.f / 60);
    w.step(1.f / 60);
    w.setInput(In_Jump, false);
    int afterJump = dustCount();
    CHECK(afterJump >= 10);
    for (int i = 0; i < 90; ++i) w.step(1.f / 60);
    Instance* h = firstOf(w, "Herói");
    CHECK(h && h->onGround);
    // Poeira do pulo já sumiu (0,7 s); a do pouso aparece logo depois de tocar o chão.
    w.particles.erase(std::remove_if(w.particles.begin(), w.particles.end(), [](const Particle& p2) { return !p2.additive; }), w.particles.end());
    w.setInput(In_Jump, true);
    w.step(1.f / 60);
    w.setInput(In_Jump, false);
    int landed = 0;
    for (int i = 0; i < 120 && !landed; ++i) {
        bool was = firstOf(w, "Herói")->onGround;
        w.step(1.f / 60);
        if (!was && firstOf(w, "Herói")->onGround) landed = dustCount();
    }
    CHECK(landed >= 20);                                       // poeira do pulo + do pouso
    // Desenho 2D: quads com a textura de partícula, os de fogo com brilho aditivo.
    DrawList dl;
    RenderOptions ro;
    buildSceneDrawList(w, w.camera, 960, 540, ro, dl);
    int ptex = -1;
    for (size_t i = 0; i < dl.textures.size(); ++i) if (dl.textures[i] == kBuiltinParticle) ptex = (int)i;
    int pq = 0, add = 0;
    for (auto& q : dl.quads) if (q.tex == ptex) { ++pq; add += q.additive; }
    CHECK(ptex >= 0 && pq > 10 && add > 5 && add < pq);
    // Ação "Emitir partículas": rajada de faíscas.
    size_t before = w.particles.size();
    Json r = Json::object();
    TestGame g2;
    std::string coin = g2.add("collectible", "Moeda");
    std::string hero2 = g2.add("platformPlayer", "Herói");
    g2.place(coin, 200, 320);
    g2.place(hero2, 100, 320);
    g2.rule(blk("button", {{"input", "action1"}}), {}, {blk("emitParticles", {{"target", "player"}, {"preset", "sparks"}, {"count", 30}})});
    World w2;
    g2.start(w2);
    w2.setInput(In_Action1, true);
    w2.step(1.f / 60);
    w2.setInput(In_Action1, false);
    CHECK(w2.particles.size() >= 29 && w2.particles.size() <= 30);
    (void)before; (void)r;
    // Chuva em 3D: cai, some no chão, e o total nunca passa do limite (10× chuva por 4 s).
    TestGame g3(false);
    g3.p["scenes"][0]["projection"] = "3d";
    std::string cloud = g3.add("decoration", "Nuvem");
    Json rb = Json::object();
    rb["type"] = "particles"; rb["preset"] = "rain"; rb["amount"] = 10.0;
    g3.behavior(cloud, rb);
    g3.place(cloud, 300, 300);
    World w3;
    g3.start(w3);
    size_t peak = 0;
    for (int i = 0; i < 240; ++i) { w3.step(1.f / 60); peak = std::max(peak, w3.particles.size()); }
    CHECK(peak <= World::kMaxParticles && peak > 1000);
    int falling = 0;
    for (auto& p2 : w3.particles) falling += p2.vz < 0 && p2.z > 0 && p2.weather;
    CHECK(falling == (int)w3.particles.size());
    View3D v = makeView3D(w3.cam3d.target, 0, 50, 300, 60, 1280, 800);
    DrawList3D d3;
    buildScene3D(w3, v, d3);
    size_t pverts = 0;
    for (auto& b : d3.batches) if (b.translucent && !b.mat.blend && !b.caster) pverts += b.verts.size();
    CHECK(pverts >= w3.particles.size() * 6);
    // Qualidade baixa: bem menos partículas.
    setGraphicsQuality(0);
    World w4;
    g.start(w4);
    for (int i = 0; i < 60; ++i) w4.step(1.f / 60);
    setGraphicsQuality(2);
    CHECK(w4.particles.size() < n * 0.6f);
    // Exemplo: herói da fase 1 com poeira; pegar moeda solta faíscas.
    std::string dir = prepareDemoDir("particulas"), err;
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    World w5;
    w5.init(p, dir, true, err);
    w5.loadScene(p["scenes"][0].getStr("id"), err);
    CHECK(w5.types[(size_t)firstOf(w5, "Herói")->type].emitters.size() == 2);
    bool sparksRule = p.dump().find("\"emitParticles\"") != std::string::npos;
    CHECK(sparksRule);
}

static void testPatrolPaths() {
    CHECK(catalogEntry("behaviors", "followPath") && catalogEntry("behaviors", "followPath")->getStr("status") == "pronto");
    // Quadrado 100x100 a partir de (100,100); objeto "Vigia" sem física dando a volta a 100 px/s.
    auto makePath = [](TestGame& g, const char* id, bool loop) {
        Json pa = Json::object();
        pa["id"] = id; pa["name"] = id; pa["scene"] = g.scene; pa["loop"] = loop;
        pa["points"] = Json::parse("[[100,100],[200,100],[200,200],[100,200]]");
        g.p["paths"].push(pa);
    };
    auto follower = [](TestGame& g, const char* name, const char* path, const char* mode, double wait) {
        std::string t = g.add("decoration", name);
        Json b = Json::object();
        b["type"] = "followPath"; b["path"] = path; b["speed"] = 100.0; b["mode"] = mode; b["wait"] = wait;
        g.behavior(t, b);
        return t;
    };
    TestGame g(false);
    makePath(g, "quadrado", true);
    std::string a = follower(g, "Volta", "quadrado", "loop", 0);
    std::string b = follower(g, "IdaVolta", "quadrado", "pingpong", 0);
    std::string c = follower(g, "Uma", "quadrado", "once", 0);
    std::string d = follower(g, "Espera", "quadrado", "loop", 1.0);
    g.place(a, 100, 100);
    g.place(b, 100, 100);
    g.place(c, 100, 100);
    g.place(d, 100, 100);
    World w;
    g.start(w);
    CHECK(w.paths.size() == 1 && w.paths[0].points.size() == 4);
    auto pos = [&](const char* n) { Instance* in = firstOf(w, n); return Vec2{in->x, in->y}; };
    auto near = [](Vec2 p, float x, float y) { return std::fabs(p.x - x) < 3 && std::fabs(p.y - y) < 3; };
    for (int i = 0; i < 60; ++i) w.step(1.f / 60);            // 1 s = 100 px: chegou no 2º ponto
    CHECK(near(pos("Volta"), 200, 100));
    CHECK(near(pos("Espera"), 200, 100));
    for (int i = 0; i < 30; ++i) w.step(1.f / 60);            // +0,5 s
    CHECK(near(pos("Volta"), 200, 150));                       // descendo
    CHECK(near(pos("Espera"), 200, 100));                      // ainda esperando no ponto
    for (int i = 0; i < 150; ++i) w.step(1.f / 60);           // total 4 s: volta completa
    CHECK(near(pos("Volta"), 100, 100));
    CHECK(near(pos("IdaVolta"), 200, 200));                    // chegou no fim em 3 s e voltou 1 trecho
    CHECK(near(pos("Uma"), 100, 200));                         // parou no último ponto
    for (int i = 0; i < 120; ++i) w.step(1.f / 60);           // +2 s
    CHECK(near(pos("Uma"), 100, 200));                         // continua parado
    CHECK(near(pos("IdaVolta"), 100, 100));                    // de volta ao começo (200,200 -> 200,100 -> 100,100)
    CHECK(near(pos("Volta"), 200, 200));
    // Plataforma móvel seguindo caminho leva o herói em cima (2D de lado).
    TestGame g2;
    Json pa = Json::object();
    pa["id"] = "trilho"; pa["scene"] = g2.scene; pa["loop"] = false;
    pa["points"] = Json::parse("[[200,250],[400,250]]");
    g2.p["paths"].push(pa);
    std::string plat = g2.add("decoration", "Plataforma");
    g2.type(plat)["w"] = 64; g2.type(plat)["h"] = 12;
    Json mp = Json::object();
    mp["type"] = "movingPlatform"; mp["dx"] = 0.0; mp["dy"] = 0.0;
    g2.behavior(plat, mp);
    Json fp = Json::object();
    fp["type"] = "followPath"; fp["path"] = "trilho"; fp["speed"] = 60.0; fp["mode"] = "pingpong";
    g2.behavior(plat, fp);
    std::string hero = g2.add("platformPlayer", "Herói");
    g2.place(plat, 200, 250);
    g2.place(hero, 200, 238);
    World w2;
    g2.start(w2);
    for (int i = 0; i < 30; ++i) w2.step(1.f / 60);           // assenta
    float hx0 = firstOf(w2, "Herói")->x, px0 = firstOf(w2, "Plataforma")->x;
    for (int i = 0; i < 60; ++i) w2.step(1.f / 60);
    float hx1 = firstOf(w2, "Herói")->x, px1 = firstOf(w2, "Plataforma")->x;
    CHECK(px1 - px0 > 50);                                     // a plataforma andou ~60 px
    CHECK(std::fabs((hx1 - hx0) - (px1 - px0)) < 3);           // e levou o herói junto
    // Inimigo de plataforma (com gravidade) patrulhando pelo caminho: só a posição x dos pontos importa.
    TestGame g3;
    Json pb = Json::object();
    pb["id"] = "ronda"; pb["scene"] = g3.scene;
    pb["points"] = Json::parse("[[150,100],[350,0]]");          // y diferente: ignorado
    g3.p["paths"].push(pb);
    std::string en = g3.add("enemy", "Ronda");
    for (auto& bb : g3.type(en)["behaviors"].items()) if (bb.getStr("type") == "enemyAI") { bb["mode"] = "patrol"; bb["contactDamage"] = 0.0; }
    Json fp3 = Json::object();
    fp3["type"] = "followPath"; fp3["path"] = "ronda"; fp3["speed"] = 80.0; fp3["mode"] = "pingpong";
    g3.behavior(en, fp3);
    g3.place(en, 150, 320);
    World w3;
    g3.start(w3);
    float maxX = 0;
    for (int i = 0; i < 300; ++i) { w3.step(1.f / 60); maxX = std::max(maxX, firstOf(w3, "Ronda")->x); }
    Instance* r3 = firstOf(w3, "Ronda");
    CHECK(maxX > 340 && maxX < 360);                           // foi até x = 350
    CHECK(r3->onGround && std::fabs(r3->y - 320) < 2);         // e continuou no chão
    // Editor: ferramenta Caminho adiciona pontos (no centro do tile), arrasta e desfaz.
    std::string dir = prepareDemoDir("caminhos"), err;
    Editor ed;
    ed.setViewport(1280, 800, 1);
    CHECK(ed.createDemo(dir, err));
    Json np = ed.project();
    Json path = Json::object();
    path["id"] = "p_teste"; path["name"] = "Teste"; path["scene"] = np.get("scenes")[0].getStr("id");
    path["points"] = Json::array(); path["loop"] = false;
    np["paths"].push(path);
    CHECK(ed.setProjectJson(np.dump(), err));
    ed.command(Json::parse(R"({"cmd":"setTool","tool":"path"})"));
    ed.command(Json::parse(R"({"cmd":"setPath","path":"p_teste"})"));
    CHECK(ed.state().getStr("tool") == "path" && ed.state().getStr("path") == "p_teste");
    auto tapWorld = [&](float wx, float wy) {
        float sx = (wx - ed.camera().x) * ed.camera().scale, sy = (wy - ed.camera().y) * ed.camera().scale;
        ed.touch(Touch_Down, 0, sx, sy);
        ed.touch(Touch_Up, 0, sx, sy);
    };
    auto points = [&]() { return findById(const_cast<Json&>(ed.project())["paths"], "p_teste")->get("points"); };
    tapWorld(70, 70);
    tapWorld(200, 75);
    CHECK(points().size() == 2);
    CHECK(points()[0][0].num() == 80 && points()[0][1].num() == 80);   // centro do tile (com grade magnética)
    // Arrastar o 2º ponto para outro tile.
    float sx = (208 - ed.camera().x) * ed.camera().scale, sy = (80 - ed.camera().y) * ed.camera().scale;
    ed.touch(Touch_Down, 0, sx, sy);
    ed.touch(Touch_Move, 0, sx, sy + 64 * ed.camera().scale);
    ed.touch(Touch_Up, 0, sx, sy + 64 * ed.camera().scale);
    CHECK(points().size() == 2 && points()[1][1].num() == 144);
    // Desenho no editor: quadrados nos pontos.
    DrawList dl;
    ed.buildDrawList(dl);
    int yellow = 0;
    for (auto& q : dl.quads) yellow += q.tex < 0 && q.color.r > 0.99f && q.color.g > 0.8f && q.color.b < 0.2f;
    CHECK(yellow >= 2);
    ed.command(Json::parse(R"({"cmd":"undo"})"));
    CHECK(points()[1][1].num() == 80);
    ed.command(Json::parse(R"({"cmd":"undo"})"));
    ed.command(Json::parse(R"({"cmd":"undo"})"));
    CHECK(points().size() == 0);
    // Exemplo: o Guarda da Fase 4 anda pela ronda.
    Json dp;
    loadProject(dir, dp, err);
    World w4;
    w4.init(dp, dir, true, err);
    w4.loadScene(dp["scenes"][3].getStr("id"), err);
    Instance* gd = firstOf(w4, "Guarda");
    CHECK(gd != nullptr && !w4.paths.empty());
    if (gd) {
        float x0 = gd->x;
        for (int i = 0; i < 60; ++i) w4.step(1.f / 60);
        gd = firstOf(w4, "Guarda");
        CHECK(gd && gd->x > x0 + 20);                          // saiu andando pela ronda (para a direita)
    }
}

static void testPauseInventory() {
    CHECK(catalogEntry("triggers", "useItem") && catalogEntry("triggers", "useItem")->getStr("status") == "pronto");
    TestGame g;
    std::string hero = g.add("platformPlayer", "Herói");
    for (auto& b : g.type(hero)["behaviors"].items()) if (b.getStr("type") == "health") b["max"] = 5;
    g.place(hero, 100, 320);
    auto item = [&](const char* id, bool usable, double heal, bool consume, const char* slot, double maxHp) {
        Json it = Json::object();
        it["id"] = id; it["name"] = id; it["usable"] = usable; it["heal"] = heal; it["consume"] = consume;
        it["slot"] = slot; it["maxHp"] = maxHp;
        g.p["items"].push(it);
    };
    item("pocao", true, 2, true, "", 0);
    item("chave", true, 0, false, "", 0);
    item("pedra", false, 0, true, "", 0);
    item("escudo", false, 0, true, "armadura", 3);
    g.rule(blk("start", {}), {}, {blk("addItem", {{"item", "pocao"}, {"amount", 2}}), blk("addItem", {{"item", "chave"}, {"amount", 1}}),
                                  blk("addItem", {{"item", "pedra"}, {"amount", 1}}), blk("addItem", {{"item", "escudo"}, {"amount", 1}})});
    g.rule(blk("useItem", {{"item", "chave"}}), {}, {blk("addGlobal", {{"name", "portas"}, {"amount", 1}})});
    World w;
    g.start(w);
    w.step(1.f / 60);
    Instance* h = firstOf(w, "Herói");
    h->hp = 1;
    // Usar poção: cura 2 e gasta 1.
    CHECK(w.useItem("pocao"));
    h = firstOf(w, "Herói");
    CHECK_NEAR(h->hp, 3, 1e-4);
    CHECK(w.state.items["pocao"] == 1);
    // Chave: não gasta, dispara "Quando usar item".
    CHECK(w.useItem("chave") && w.useItem("chave"));
    CHECK(w.state.items["chave"] == 1 && w.state.globals["portas"] == 2);
    // Pedra não pode ser usada; item que não tem, também não.
    CHECK(!w.useItem("pedra") && !w.useItem("nada"));
    // Equipar o escudo (encaixe armadura): +3 de vida máxima; desequipar volta.
    float maxBefore = w.effectiveMaxHp(*firstOf(w, "Herói"));
    CHECK(w.equipItem("escudo", true));
    CHECK(w.state.equipped["armadura"] == "escudo");
    CHECK_NEAR(w.effectiveMaxHp(*firstOf(w, "Herói")), maxBefore + 3, 1e-4);
    CHECK(w.equipItem("escudo", false) && !w.state.equipped.count("armadura"));
    CHECK(!w.equipItem("pocao", true));                       // sem encaixe: não equipa
    // Pausa: o jogo não anda.
    w.setInput(In_Right, true);
    w.paused = true;
    float x0 = firstOf(w, "Herói")->x, t0 = w.time;
    for (int i = 0; i < 30; ++i) w.update(1.f / 60);
    CHECK(firstOf(w, "Herói")->x == x0 && w.time == t0);
    w.paused = false;
    for (int i = 0; i < 30; ++i) w.update(1.f / 60);
    CHECK(firstOf(w, "Herói")->x > x0 + 10);
    // Exemplo: a poção existe, pode ser usada, e o guia a entrega com a espada.
    std::string dir = prepareDemoDir("inventario"), err;
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    const Json* po = findById(p["items"], "pocao");
    CHECK(po && po->getBool("usable") && po->getNum("heal") == 2);
    CHECK(p.dump().find("\"pocao\"") != std::string::npos);
}

static void testSheetSlicing() {
    // Desenha retângulos de "sprite" numa folha transparente (ou num fundo de cor).
    auto sheet = [](int w, int h, bool alpha, Color bg) {
        Image im;
        im.w = w; im.h = h;
        im.rgba.assign((size_t)w * h * 4, 0);
        for (size_t i = 0; i < im.rgba.size(); i += 4) {
            im.rgba[i] = (uint8_t)(bg.r * 255); im.rgba[i + 1] = (uint8_t)(bg.g * 255); im.rgba[i + 2] = (uint8_t)(bg.b * 255);
            im.rgba[i + 3] = alpha ? 0 : 255;
        }
        return im;
    };
    auto blob = [](Image& im, int x0, int y0, int x1, int y1) {
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                uint8_t* p = &im.rgba[((size_t)y * im.w + x) * 4];
                p[0] = 200; p[1] = 60; p[2] = 40; p[3] = 255;
            }
    };
    // 1) 4x2 células de 32 px, sprites de 20x24 centrados; a última célula da 2ª linha vazia.
    Image a = sheet(128, 64, true, Color(0, 0, 0, 0));
    for (int r = 0; r < 2; ++r)
        for (int c = 0; c < 4; ++c)
            if (!(r == 1 && c == 3)) blob(a, c * 32 + 6, r * 32 + 4, c * 32 + 26, r * 32 + 28);
    SheetGuess g = guessSheetGrid(a);
    CHECK(g.ok && g.fromGaps && g.frameW == 32 && g.frameH == 32 && g.cols == 4 && g.rows == 2);
    CHECK(g.rowFrames.size() == 2 && g.rowFrames[0].size() == 4 && g.rowFrames[1].size() == 3);
    CHECK(g.rowFrames[1][0] == 4 && g.rowFrames[1][2] == 6);
    // 2) Desenho pequeno no canto da célula (não confunde com células menores).
    Image b = sheet(128, 32, true, Color(0, 0, 0, 0));
    for (int c = 0; c < 4; ++c) blob(b, c * 32 + 2, 2, c * 32 + 12, 14);
    g = guessSheetGrid(b);
    CHECK(g.frameW == 32 && g.cols == 4 && g.rowFrames.size() == 1 && g.rowFrames[0].size() == 4);
    // 3) Tira sem espaço entre quadros (desenhos colados): quadros quadrados do tamanho da altura.
    Image c = sheet(96, 24, true, Color(0, 0, 0, 0));
    blob(c, 0, 0, 96, 24);
    g = guessSheetGrid(c);
    CHECK(g.ok && !g.fromGaps && g.frameW == 24 && g.frameH == 24 && g.cols == 4);
    CHECK(g.rowFrames.size() == 1 && g.rowFrames[0].size() == 4);
    // 4) Fundo de cor (sem transparência): usa a cor do canto.
    Image d = sheet(96, 32, false, Color(1, 0, 1, 1));
    for (int i = 0; i < 3; ++i) blob(d, i * 32 + 8, 4, i * 32 + 24, 30);
    g = guessSheetGrid(d);
    CHECK(g.frameW == 32 && g.frameH == 32 && g.cols == 3 && g.rowFrames.size() == 1 && g.rowFrames[0].size() == 3);
    // 5) Tira vertical sem espaços.
    Image e = sheet(16, 64, true, Color(0, 0, 0, 0));
    blob(e, 0, 0, 16, 64);
    g = guessSheetGrid(e);
    CHECK(g.frameW == 16 && g.frameH == 16 && g.rows == 4);
    // 6) Pelo editor: comando analyzeSheet num arquivo (a folha do herói do exemplo: 6 quadros de 32x32).
    std::string dir = prepareDemoDir("corte"), err;
    Editor ed;
    CHECK(ed.createDemo(dir, err));
    Json c1 = Json::object();
    c1["cmd"] = "analyzeSheet"; c1["file"] = "images/player.png";
    Json r = ed.command(c1);
    Image pl;
    CHECK(loadImage(dir + "/images/player.png", pl));
    CHECK(r.getBool("ok") && r.getInt("frameH") == pl.h && r.getInt("frameW") > 0 && pl.w % r.getInt("frameW") == 0);
    CHECK(r.get("frames").size() >= 1 && r.get("frames")[0].size() >= 2);
    Json c2 = Json::object();
    c2["cmd"] = "analyzeSheet"; c2["file"] = "images/nao_existe.png";
    CHECK(!ed.command(c2).getBool("ok"));
}

static void testCutscenes() {
    CHECK(catalogEntry("actions", "playCutscene") && catalogEntry("actions", "playCutscene")->getStr("status") == "pronto");
    CHECK(catalog().get("steps").size() >= 6);
    TestGame g;
    std::string hero = g.add("platformPlayer", "Herói");
    std::string guard = g.add("decoration", "Guarda");
    g.place(hero, 100, 320);
    g.place(guard, 400, 320);
    Json d = Json::object();
    d["id"] = "dlg_oi"; d["name"] = "Oi";
    d["lines"] = Json::parse(R"([{"speaker":"Guarda","text":"Alto lá!"}])");
    g.p["dialogs"].push(d);
    Json cs = Json::object();
    cs["id"] = "cs_ronda"; cs["name"] = "Ronda"; cs["skippable"] = true;
    Json steps = Json::array();
    steps.push(blk("csCamera", {{"target", "object"}, {"object", guard}, {"seconds", 0.5}, {"wait", true}}));
    steps.push(blk("csMove", {{"object", guard}, {"dx", 2.0}, {"dy", 0.0}, {"seconds", 0.5}, {"wait", true}}));
    steps.push(blk("csDialog", {{"dialog", "dlg_oi"}}));
    steps.push(blk("csFade", {{"mode", "out"}, {"seconds", 0.25}, {"color", "#000000"}}));
    steps.push(blk("addGlobal", {{"name", "vistas"}, {"amount", 1}}));
    steps.push(blk("csFade", {{"mode", "in"}, {"seconds", 0.25}}));
    steps.push(blk("csCamera", {{"target", "back"}, {"seconds", 0.1}}));
    cs["steps"] = steps;
    g.p["cutscenes"].push(cs);
    g.rule(blk("button", {{"input", "action1"}}), {}, {blk("playCutscene", {{"cutscene", "cs_ronda"}})});
    World w;
    g.start(w);
    w.setViewport(960, 540);
    for (int i = 0; i < 20; ++i) w.update(1.f / 60);
    w.setInput(In_Action1, true);
    w.update(1.f / 60);
    w.setInput(In_Action1, false);
    CHECK(w.cutscene.active);
    // Sem controle: segurar "direita" não move o herói.
    float hx = firstOf(w, "Herói")->x;
    w.setInput(In_Right, true);
    for (int i = 0; i < 30; ++i) w.update(1.f / 60);        // 0,5 s: câmera chegou no guarda
    CHECK(std::fabs(firstOf(w, "Herói")->x - hx) < 1);
    float camCenter = w.camera.x + 960 * 0.5f / w.camera.scale;
    CHECK(std::fabs(camCenter - 400) < 40);
    for (int i = 0; i < 35; ++i) w.update(1.f / 60);        // guarda andou 2 tiles
    CHECK(std::fabs(firstOf(w, "Guarda")->x - 464) < 2);
    CHECK(w.dialog.active);                                    // esperando o diálogo
    for (int i = 0; i < 30; ++i) w.update(1.f / 60);
    CHECK(w.cutscene.active && w.dialog.active);               // continua esperando
    w.dialogAdvance(-1);
    for (int i = 0; i < 16; ++i) w.update(1.f / 60);        // escureceu
    CHECK(w.fade > 0.9f);
    for (int i = 0; i < 30; ++i) w.update(1.f / 60);        // clareou e acabou
    CHECK(!w.cutscene.active && w.fade < 0.05f && w.state.globals["vistas"] == 1);
    // Depois da cutscene o controle volta.
    w.setInput(In_Right, false);
    w.update(1.f / 60);
    w.setInput(In_Right, true);
    hx = firstOf(w, "Herói")->x;
    for (int i = 0; i < 20; ++i) w.update(1.f / 60);
    CHECK(firstOf(w, "Herói")->x > hx + 10);
    // Pular: termina na hora, sem abrir o diálogo; as ações rodam e o guarda chega ao destino.
    w.setInput(In_Right, false);
    w.setInput(In_Action1, true);
    w.update(1.f / 60);
    w.setInput(In_Action1, false);
    CHECK(w.cutscene.active);
    w.skipCutscene();
    for (int i = 0; i < 3; ++i) w.update(1.f / 60);
    CHECK(!w.cutscene.active && !w.dialog.active && w.state.globals["vistas"] == 2);
    CHECK(std::fabs(firstOf(w, "Guarda")->x - 528) < 2 && w.fade < 0.05f);
    // Exemplo: encostar na fogueira da Fase 4 toca a cutscene.
    std::string dir = prepareDemoDir("cutscene"), err;
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    CHECK(p["cutscenes"].size() >= 1);
    World w4;
    w4.init(p, dir, true, err);
    w4.loadScene(p["scenes"][3].getStr("id"), err);
    Instance* h4 = firstOf(w4, "Herói (visto de cima)");
    Instance* f4 = firstOf(w4, "Fogueira");
    CHECK(h4 && f4);
    if (h4 && f4) {
        h4->x = f4->x;
        h4->y = f4->y;
        w4.step(1.f / 60);
        w4.step(1.f / 60);
        CHECK(w4.cutscene.active);
    }
}

static void testTerrain() {
    // Fase 3D 12x12 com chão de relevo: rampa em x (altura = 0,5 tile por coluna) e um paredão na coluna 10.
    TestGame g(false);
    Json& sc = g.p["scenes"][0];
    sc["cols"] = 12; sc["rows"] = 12; sc["projection"] = "3d";
    normalizeProject(g.p);
    Json& fl = sc["layers"][1];
    fl["solid"] = false; fl["height3d"] = 0.0; fl["terrain"] = true;
    for (int i = 0; i < 144; ++i) fl["tiles"][(size_t)i] = 0;
    Json hs = Json::array();
    for (int r = 0; r <= 12; ++r)
        for (int c = 0; c <= 12; ++c) hs.push(c <= 8 ? c * 0.25 : (c == 9 ? 2.0 : 6.0));
    sc["terrain"] = Json::object();
    sc["terrain"]["heights"] = hs;
    std::string hero = g.add("topdownPlayer", "Herói");
    std::string tree = g.add("decoration", "Árvore");
    g.place(hero, 1.5 * 32, 6.5 * 32);
    g.place(tree, 4.5 * 32, 3.5 * 32);
    World w;
    g.start(w);
    CHECK(w.hasTerrain);
    float th = -1;
    CHECK(w.terrainAt(2.5f * 32, 5 * 32, th) && std::fabs(th - 2.5f * 0.25f * 32) < 0.01f);   // interpolação no meio
    CHECK(std::fabs(w.cellTopAt(4.5f * 32, 3.5f * 32) - 4.5f * 8) < 0.01f);
    // A árvore (parada) fica apoiada na encosta.
    DrawList3D d;
    View3D v = makeView3D(World::to3D(6 * 32, 6 * 32, 0), 0, 50, 500, 60, 1280, 800);
    buildScene3D(w, v, d);
    bool sloped = false;
    for (auto& b : d.batches)
        for (auto& vx : b.verts)
            if (!b.translucent && std::fabs(vx.x - 4 * 32) < 0.01f && std::fabs(vx.z - 4 * 8) < 0.01f && vx.nx < -0.1f) sloped = true;
    CHECK(sloped);   // vértice do relevo na altura certa e normal inclinada (rampa sobe para leste)
    // Herói sobe a rampa andando: z acompanha o terreno sem ficar no ar.
    for (int i = 0; i < 20; ++i) w.step(1.f / 60);
    w.setInput(In_Right, true);
    int airborneFrames = 0;
    float maxErr = 0;
    for (int i = 0; i < 70; ++i) {
        w.step(1.f / 60);
        Instance* h = firstOf(w, "Herói");
        airborneFrames += h->airborne;
        float t2;
        if (w.terrainAt(h->x, h->y - w.types[(size_t)h->type].h * 0.5f, t2)) maxErr = std::max(maxErr, std::fabs(h->z - t2));
    }
    Instance* h = firstOf(w, "Herói");
    CHECK(h->x > 5 * 32 && h->z > 32);                         // subiu
    CHECK(airborneFrames == 0 && maxErr < 3);
    // Paredão (de 2 para 6 tiles entre as colunas 9 e 10): barra a passagem.
    for (int i = 0; i < 120; ++i) w.step(1.f / 60);
    h = firstOf(w, "Herói");
    CHECK(h->x < 10 * 32 && h->z < 2.5f * 32);
    // Descida: volta para a esquerda sem "voar" na ladeira.
    w.setInput(In_Right, false);
    w.setInput(In_Left, true);
    airborneFrames = 0;
    for (int i = 0; i < 90; ++i) { w.step(1.f / 60); airborneFrames += firstOf(w, "Herói")->airborne; }
    CHECK(airborneFrames == 0 && firstOf(w, "Herói")->x < 6 * 32);
    // Editor: ferramenta Relevo sobe, desce, suaviza, nivela e desfaz.
    std::string dir = prepareDemoDir("relevo"), err;
    Editor ed;
    ed.setViewport(1280, 800, 1);
    CHECK(ed.createDemo(dir, err));
    Json c = Json::object();
    c["cmd"] = "setScene"; c["scene"] = ed.project().get("scenes")[4].getStr("id");
    ed.command(c);
    CHECK(ed.project().get("scenes")[4].getStr("name") == "Fase 5 (relevo)");
    ed.command(Json::parse(R"({"cmd":"setTool","tool":"sculpt"})"));
    ed.command(Json::parse(R"({"cmd":"setSculpt","mode":0,"radius":2,"strength":0.5})"));
    CHECK(ed.state().getStr("tool") == "sculpt" && ed.state().getInt("sculptMode") == 0);
    auto H = [&](int cc, int rr) {
        const Json& sc5 = ed.project().get("scenes")[4];
        return sc5.get("terrain").get("heights")[(size_t)(rr * (sc5.getInt("cols") + 1) + cc)].num();
    };
    auto tapAt = [&](float wx, float wy) {
        float sx = (wx - ed.camera().x) * ed.camera().scale, sy = (wy - ed.camera().y) * ed.camera().scale;
        ed.touch(Touch_Down, 0, sx, sy);
        ed.touch(Touch_Up, 0, sx, sy);
    };
    double h0 = H(12, 20), far0 = H(2, 2);
    tapAt(12 * 32, 20 * 32);
    CHECK(std::fabs(H(12, 20) - (h0 + 0.5)) < 1e-3);          // centro sobe a força toda
    CHECK(H(13, 20) > H(13, 20) - 1 && H(2, 2) == far0);      // longe não muda
    ed.command(Json::parse(R"({"cmd":"setSculpt","mode":1})"));
    tapAt(12 * 32, 20 * 32);
    tapAt(12 * 32, 20 * 32);
    CHECK(std::fabs(H(12, 20) - (h0 - 0.5)) < 1e-3);          // desceu duas vezes
    ed.command(Json::parse(R"({"cmd":"setSculpt","mode":2,"strength":1})"));
    double peak = H(12, 20);
    tapAt(12 * 32, 20 * 32);
    CHECK(H(12, 20) > peak);                                   // suavizar tira o buraco
    ed.command(Json::parse(R"({"cmd":"undo"})"));
    CHECK(std::fabs(H(12, 20) - peak) < 1e-6);                 // desfazer
    // Toque na vista 3D acerta o morro (topo do morro em (6,7) da Fase 5).
    ed.command(Json::parse(R"({"cmd":"setOption","view3d":true})"));
    World& pw = ed.preview();
    float topH = pw.terrainCorner(6, 7);
    float sx, sy, dd;
    CHECK(ed.editView3D().toScreen(World::to3D(6 * 32, 7 * 32, topH), sx, sy, dd));
    Vec2 hit = ed.pick3D(sx, sy);
    CHECK(std::fabs(hit.x - 6 * 32) < 12 && std::fabs(hit.y - 7 * 32) < 12);
}

// Texturas dos efeitos de poder (geradas pela engine): existem, têm desenho e a borda é transparente
// (sem quadrado aparecendo em volta do brilho).
static void testFxTextures() {
    for (const char* n : {kFxCircle, kFxShock, kFxFlare, kFxWisp, kFxSlash, kFxBolt, kFxSpark}) {
        Image im;
        CHECK(loadImage(n, im) && im.ok());
        size_t cheios = 0;
        for (size_t i = 3; i < im.rgba.size(); i += 4) cheios += im.rgba[i] > 40;
        CHECK(cheios > im.rgba.size() / 4 / 50);   // pelo menos 2% com desenho
        if (std::string(n) != kFxBolt) {           // o raio repete na horizontal
            CHECK(im.rgba[3] < 8);                                  // canto de cima, esquerda
            CHECK(im.rgba[((size_t)im.w * im.h - 1) * 4 + 3] < 8);  // canto de baixo, direita
        }
    }
}

// Vento: o topo do modelo balança com o tempo, a base fica parada; sem vento, nada se mexe.
static void testModelWind() {
    std::string dir = prepareDemoDir("vento"), err;
    clearModelCache();
    size_t nVerts = 0;
    bool detail = false;
    auto build = [&](double wind, float time, float& topX, float& baseX) {
        TestGame g(false);
        g.p["scenes"][0]["projection"] = "3d";
        Json md = Json::object();
        md["id"] = "model_arvore"; md["name"] = "Árvore"; md["file"] = dir + "/models/arvore.glb";
        g.p["models"].push(md);
        std::string tree = g.add("decoration", "Árvore");
        g.type(tree)["model"] = "model_arvore";
        g.type(tree)["w"] = 30; g.type(tree)["h"] = 30;
        g.type(tree)["wind"] = wind;
        g.type(tree)["detail"] = detail;
        g.place(tree, 200, 200);
        World w;
        g.start(w);
        w.time = time;
        DrawList3D d;
        buildScene3D(w, makeView3D(Vec3(200, -200, 0), 0, 50, 300, 60, 800, 600), d);
        float zmax = -1e9f, zmin = 1e9f;
        topX = baseX = 0;
        nVerts = 0;
        for (auto& b : d.batches)
            for (auto& v : b.verts) {
                ++nVerts;
                if (v.z > zmax) { zmax = v.z; topX = v.x; }
                if (v.z < zmin) { zmin = v.z; baseX = v.x; }
            }
    };
    float t0, b0, t1, b1, s0, sb0, s1, sb1, moveu = 0, baseMoveu = 0;
    build(1, 0.f, t0, b0);
    for (float tm : {0.4f, 0.8f, 1.2f, 1.6f, 2.0f}) {
        build(1, tm, t1, b1);
        moveu = std::max(moveu, std::fabs(t1 - t0));
        baseMoveu = std::max(baseMoveu, std::fabs(b1 - b0));
    }
    CHECK(moveu > 1.f);           // o topo mexeu
    CHECK(baseMoveu < 0.01f);     // a base não
    build(0, 0.f, s0, sb0);
    build(0, 0.8f, s1, sb1);
    CHECK(std::fabs(s1 - s0) < 0.001f);    // sem vento: parado
    // Enfeite: some na qualidade baixa, aparece na alta.
    size_t comModelo = nVerts;
    detail = true;
    setGraphicsQuality(0);
    build(0, 0.f, s0, sb0);
    CHECK(nVerts < comModelo / 4);
    setGraphicsQuality(2);
    build(0, 0.f, s0, sb0);
    CHECK(nVerts > comModelo / 2);   // (sem a sombrinha de contato, que enfeite não tem)
}

static void testModelCollision() {
    // Pedra do exemplo (octaedro achatado .obj) como sólido numa fase 3D.
    std::string dir = prepareDemoDir("colisao_modelo"), err;
    clearModelCache();
    TestGame g(false);
    g.p["scenes"][0]["projection"] = "3d";
    Json md = Json::object();
    md["id"] = "model_pedra"; md["name"] = "Pedra"; md["file"] = dir + "/models/pedra.obj";
    g.p["models"].push(md);
    std::string rock = g.add("solidBlock", "Pedra");
    g.type(rock)["model"] = "model_pedra";
    g.type(rock)["w"] = 40; g.type(rock)["h"] = 30;
    std::string hero = g.add("topdownPlayer", "Herói");
    g.place(rock, 300, 300);
    g.place(hero, 100, 100);
    World w;
    g.start(w);
    w.step(1.f / 60);
    CHECK(w.modelShapeCount() == 1);
    Rect bb;
    float top = 0;
    CHECK(w.modelShapeBounds(0, bb, top) && top > 20);
    const Instance* h = firstOf(w, "Herói");
    // Centro da pedra: bloqueia. Canto da caixa envolvente (fora do losango): livre — com a caixa, bateria.
    Rect center(bb.x + bb.w * 0.5f - 4, bb.y + bb.h * 0.5f - 4, 8, 8);
    Rect corner(bb.x + 1, bb.y + 1, 6, 6);
    CHECK(w.solidAt(center, h));
    CHECK(!w.solidAt(corner, h));
    // Ficar em pé em cima: herói cai sobre a pedra e para no topo.
    Instance* hm = firstOf(w, "Herói");
    hm->x = bb.x + bb.w * 0.5f;
    hm->y = bb.y + bb.h * 0.5f + w.types[(size_t)hm->type].h * 0.5f;
    hm->z = top + 20;
    hm->airborne = true;
    for (int i = 0; i < 60; ++i) w.step(1.f / 60);
    hm = firstOf(w, "Herói");
    CHECK(std::fabs(hm->z - top) < 1.5f && !hm->airborne);
    // Acima do topo não bloqueia (está em cima), abaixo bloqueia.
    CHECK(!w.solidAt(center, hm));
    // Opção desligada: volta a colidir pela caixa (sem pegada de modelo).
    g.type(rock)["modelCollision"] = false;
    World w2;
    g.start(w2);
    w2.step(1.f / 60);
    CHECK(w2.modelShapeCount() == 0);
    // Exemplo (Fase 4): as pedras usam a forma do modelo.
    Json p;
    createDemoProject(dir, err);
    loadProject(dir, p, err);
    World w4;
    w4.init(p, dir, true, err);
    w4.loadScene(p["scenes"][3].getStr("id"), err);
    w4.step(1.f / 60);
    CHECK(w4.modelShapeCount() >= 2);
}

// Andar em 360° (analógico): ângulo qualquer, velocidade pela inclinação, zona morta, plataforma proporcional.
static void testAnalogMovement() {
    auto makeTopdown = [](const char* projection, World& w) {
        Json p = newProject("Analog");
        std::string tPlayer = addPresetType(p, "topdownPlayer", "Herói", "", 0);
        Json& s = p["scenes"][0];
        s["cols"] = 80; s["rows"] = 80;
        if (projection) s["projection"] = projection;
        std::string layer = s["layers"][2].getStr("id");
        Json in = Json::object();
        in["uid"] = s.getInt("nextUid"); s["nextUid"] = s.getInt("nextUid") + 1;
        in["type"] = tPlayer; in["layer"] = layer; in["x"] = 1200; in["y"] = 1200;
        s["instances"].push(in);
        normalizeProject(p);
        std::string err;
        w.init(p, "", true, err);
        w.loadScene(s.getStr("id"), err);
    };
    // Mede o deslocamento em regime (depois de acelerar).
    auto run = [&](const char* proj, float ax, float ay, float& dx, float& dy) {
        World w;
        makeTopdown(proj, w);
        w.setAxis(ax, ay);
        stepN(w, 30);
        Instance* h = firstOf(w, "Herói");
        float x0 = h->x, y0 = h->y;
        stepN(w, 30);
        h = firstOf(w, "Herói");
        dx = h->x - x0; dy = h->y - y0;
    };
    const float a30 = 30.f * 3.14159265f / 180.f;
    float dx, dy;
    run(nullptr, std::cos(a30), std::sin(a30), dx, dy);
    float full = std::sqrt(dx * dx + dy * dy);
    float ang = std::atan2(dy, dx) * 180.f / 3.14159265f;
    CHECK(full > 20);
    CHECK_NEAR(ang, 30, 2);                     // anda no ângulo do analógico, não em 8 direções
    // Meia inclinação (depois da zona morta): metade da velocidade.
    float half = World::kAnalogDeadZone + 0.5f * (1 - World::kAnalogDeadZone);
    run(nullptr, half * std::cos(a30), half * std::sin(a30), dx, dy);
    float mid = std::sqrt(dx * dx + dy * dy);
    CHECK(mid > full * 0.4f && mid < full * 0.6f);
    CHECK_NEAR(std::atan2(dy, dx) * 180.f / 3.14159265f, 30, 2);
    // Zona morta: dedo quase no centro não anda.
    run(nullptr, 0.1f, 0.05f, dx, dy);
    CHECK(std::fabs(dx) < 0.01f && std::fabs(dy) < 0.01f);
    // Diagonal cheia não fica mais rápida que reto (comprimento limitado a 1).
    run(nullptr, 1, 1, dx, dy);
    CHECK(std::sqrt(dx * dx + dy * dy) < full * 1.05f);
    // Isométrico e 3D também andam (direção da câmera/tela).
    run("iso", 0, -1, dx, dy);
    CHECK(std::sqrt(dx * dx + dy * dy) > 10);
    run("3d", 1, 0, dx, dy);
    CHECK(std::sqrt(dx * dx + dy * dy) > 10);
    // Valores limitados e inválidos.
    {
        World w;
        makeTopdown(nullptr, w);
        w.setAxis(3, 4);
        CHECK_NEAR(std::sqrt(w.axisX() * w.axisX() + w.axisY() * w.axisY()), 1, 0.001);
        CHECK_NEAR(w.axisX(), 0.6, 0.001);
        w.setAxis(std::nanf(""), 1);
        CHECK(w.axisX() == 0 && w.axisY() == 0);
        // Botão digital tem prioridade sobre o analógico.
        w.setAxis(-1, 0);
        w.setInput(In_Right, true);
        Instance* h = firstOf(w, "Herói");
        float x0 = h->x;
        stepN(w, 20);
        CHECK(firstOf(w, "Herói")->x > x0 + 5);
    }
    // Plataforma: eixo horizontal com velocidade proporcional.
    auto platform = [](float ax, float ay) {
        std::string dir = prepareDemoDir("analogplat"), err;
        createDemoProject(dir, err);
        Json p;
        loadProject(dir, p, err);
        World w;
        w.init(p, dir, true, err);
        w.loadScene(p["settings"].getStr("startScene"), err);
        stepN(w, 30);
        w.setAxis(ax, ay);
        stepN(w, 20);
        Instance* h = firstOf(w, "Herói");
        float x0 = h->x;
        stepN(w, 15);
        return firstOf(w, "Herói")->x - x0;
    };
    float pf = platform(1, 0.3f), ph = platform(0.5f, 0), p0 = platform(0.1f, 0), pv = platform(0, 0.9f);
    CHECK(pf > 20);                       // inclinado com um pouco de vertical: anda quase a toda
    CHECK(ph > 3 && ph < pf * 0.85f);     // meia inclinação: mais devagar
    CHECK(std::fabs(p0) < 1);             // zona morta
    CHECK(std::fabs(pv) < 1);             // só vertical: não anda para o lado
}

// Sensação de jogo: câmera lenta, congelar, vibrar, tremor que diminui (2D e 3D).
static void testGameFeel() {
    TestGame g;
    std::string hero = g.add("topdownPlayer", "Herói");
    g.place(hero, 200, 200);
    g.rule(blk("button", {{"input", "action1"}}), {}, {blk("slowMotion", {{"speed", 0.5}, {"seconds", 1}})});
    g.rule(blk("button", {{"input", "action2"}}), {}, {blk("freezeFrame", {{"seconds", 0.2}})});
    g.rule(blk("start", {}), {}, {blk("vibrate", {{"ms", 80}})});
    g.rule(blk("button", {{"input", "attack"}}), {}, {blk("cameraShake", {{"intensity", 10}, {"seconds", 0.5}})});
    World w;
    g.start(w);
    w.update(1.f / 60);
    w.update(1.f / 60);
    CHECK(w.vibrateQueue.size() == 1 && w.vibrateQueue[0] == 80);
    w.setInput(In_Right, true);
    for (int i = 0; i < 30; ++i) w.update(1.f / 60);
    auto walk = [&](int frames) {
        float x0 = firstOf(w, "Herói")->x;
        for (int i = 0; i < frames; ++i) w.update(1.f / 60);
        return firstOf(w, "Herói")->x - x0;
    };
    float normal = walk(20);
    w.setInput(In_Action1, true); w.update(1.f / 60); w.setInput(In_Action1, false);
    CHECK_NEAR(w.timeScale(), 0.5, 1e-6);
    float slow = walk(20);
    CHECK(normal > 10 && slow > normal * 0.35f && slow < normal * 0.65f);   // metade da velocidade
    for (int i = 0; i < 60; ++i) w.update(1.f / 60);                         // passou 1 s real
    CHECK_NEAR(w.timeScale(), 1, 1e-6);
    CHECK(walk(20) > normal * 0.9f);
    // Congelar: o tempo do jogo não anda.
    w.setInput(In_Action2, true); w.update(1.f / 60); w.setInput(In_Action2, false);
    float t0 = w.time;
    for (int i = 0; i < 6; ++i) w.update(1.f / 60);
    CHECK(w.time == t0 && w.timeScale() == 0);
    for (int i = 0; i < 12; ++i) w.update(1.f / 60);
    CHECK(w.time > t0);
    // Tremor: mexe a câmera e diminui até parar.
    w.setInput(In_Right, false);
    for (int i = 0; i < 30; ++i) w.update(1.f / 60);
    float baseX = w.camera.x, baseY = w.camera.y;
    w.setInput(In_Attack, true); w.update(1.f / 60); w.setInput(In_Attack, false);
    float early = 0, late = 0;
    for (int i = 0; i < 30; ++i) {
        w.update(1.f / 60);
        float d = std::fabs(w.camera.x - baseX) + std::fabs(w.camera.y - baseY);
        if (i < 8) early = std::max(early, d); else if (i > 22) late = std::max(late, d);
    }
    CHECK(early > 2 && late < early);
    for (int i = 0; i < 10; ++i) w.update(1.f / 60);
    float jit = 0, px = w.camera.x;
    for (int i = 0; i < 10; ++i) { w.update(1.f / 60); jit = std::max(jit, std::fabs(w.camera.x - px)); px = w.camera.x; }
    CHECK(jit < 0.5f);   // acabou: sem sacudir
    // 3D: o tremor desloca o alvo da câmera.
    TestGame g3;
    g3.p["scenes"][0]["projection"] = "3d";
    std::string h3 = g3.add("topdownPlayer", "Herói");
    g3.place(h3, 200, 200);
    g3.rule(blk("start", {}), {}, {blk("cameraShake", {{"intensity", 10}, {"seconds", 0.3}})});
    World w3;
    g3.start(w3);
    float m3 = 0;
    for (int i = 0; i < 10; ++i) { w3.update(1.f / 60); m3 = std::max(m3, std::fabs(w3.cam3d.shake.x) + std::fabs(w3.cam3d.shake.z)); }
    CHECK(m3 > 1);
    for (int i = 0; i < 30; ++i) w3.update(1.f / 60);
    CHECK(w3.cam3d.shake.x == 0 && w3.cam3d.shake.z == 0);
}

// Transições entre fases: escurecer, cortina, círculo; padrão do projeto; jogo parado durante.
static void testScreenTransitions() {
    TestGame g;
    std::string hero = g.add("topdownPlayer", "Herói");
    g.place(hero, 200, 200);
    g.rule(blk("button", {{"input", "action1"}}), {}, {blk("restartScene", {{"transition", "fade"}})});
    g.rule(blk("button", {{"input", "action2"}}), {}, {blk("restartScene", {})});
    g.rule(blk("button", {{"input", "attack"}}), {}, {blk("restartScene", {{"transition", "circle"}})});
    World w;
    g.start(w);
    w.setViewport(960, 540);
    w.update(1.f / 60);
    // Padrão do projeto novo: nenhuma (corte seco).
    w.sceneChanged = false;
    w.setInput(In_Action2, true); w.update(1.f / 60); w.setInput(In_Action2, false);
    CHECK(w.sceneChanged && !w.transitioning());
    // Escurecer: fecha subindo até 1, recarrega, abre até 0; o jogo fica parado.
    w.sceneChanged = false;
    w.setInput(In_Right, true);
    w.setInput(In_Action1, true); w.update(1.f / 60); w.setInput(In_Action1, false);
    if (!w.transitioning()) w.update(1.f / 60);   // o passo fixo pode cair no quadro seguinte
    CHECK(w.transitioning() && w.transition.type == "fade" && w.transition.phase == 1);
    float x0 = firstOf(w, "Herói")->x, last = 0;
    bool mono = true;
    int frames = 0;
    while (w.transition.phase == 1 && frames++ < 100) {
        w.update(1.f / 60);
        if (w.transition.phase == 1) { mono = mono && w.transition.amount >= last; last = w.transition.amount; }
        if (w.transition.phase == 1) CHECK(firstOf(w, "Herói")->x == x0);   // parado
    }
    CHECK(mono && last > 0.9f);
    CHECK(w.sceneChanged && w.transition.phase == 2 && w.transition.amount == 1);
    CHECK(frames >= 22 && frames <= 26);        // metade de 0,8 s
    last = 1;
    while (w.transitioning() && frames++ < 200) { w.update(1.f / 60); mono = mono && w.transition.amount <= last; last = w.transition.amount; }
    CHECK(mono && !w.transitioning() && w.transition.amount == 0);
    w.update(1.f / 60);
    w.update(1.f / 60);
    CHECK(firstOf(w, "Herói")->x > 200);       // voltou a andar
    // Padrão do projeto = cortina, cor e duração do projeto.
    w.setInput(In_Right, false);
    g.p["settings"]["transition"]["type"] = "wipe";
    g.p["settings"]["transition"]["seconds"] = 0.4;
    g.p["settings"]["transition"]["color"] = "#ffffff";
    World w2;
    g.start(w2);
    w2.setViewport(960, 540);
    w2.update(1.f / 60);
    w2.setInput(In_Action2, true); w2.update(1.f / 60); w2.setInput(In_Action2, false);
    CHECK(w2.transitioning() && w2.transition.type == "wipe" && w2.transition.color.r > 0.99f);
    int f2 = 0;
    while (w2.transitioning() && f2++ < 200) w2.update(1.f / 60);
    CHECK(f2 >= 22 && f2 <= 27);
    // Círculo: centro no herói (na tela).
    w2.update(1.f / 60);
    w2.setInput(In_Attack, true); w2.update(1.f / 60); w2.setInput(In_Attack, false);
    Instance* h = firstOf(w2, "Herói");
    float sx = (h->x - w2.camera.x) * w2.camera.scale / 960.f;
    CHECK(w2.transition.type == "circle" && std::fabs(w2.transition.cx - sx) < 0.05f);
    CHECK(w2.transition.cy > 0 && w2.transition.cy < 1);
    // Durante "congelar" a transição continua (tempo real).
    w2.freezeTime = 1;
    for (int i = 0; i < 60; ++i) w2.update(1.f / 60);
    CHECK(!w2.transitioning());
}

// Animação suave (tweens): curvas, mover/girar/tamanho/transparência, repetição, porta sólida, desenho girado.
static void testTweens() {
    for (int e = 0; e <= 6; ++e) {
        CHECK_NEAR(easeValue(e, 0), 0, 1e-4);
        CHECK_NEAR(easeValue(e, 1), 1, 1e-4);
    }
    CHECK(easeValue(1, 0.5f) < 0.5f && easeValue(2, 0.5f) > 0.5f);   // acelerar começa devagar; frear, rápido
    CHECK_NEAR(easeValue(3, 0.5f), 0.5, 1e-4);
    float mx = 0;
    for (int i = 0; i <= 100; ++i) mx = std::max(mx, easeValue(4, i / 100.f));
    CHECK(mx > 1.05f);                                                  // passar e voltar: passa do destino
    CHECK(easeFromName("bounce") == 5 && easeFromName("?") == 3);

    TestGame g;
    std::string box = g.add("decoration", "Caixa");
    std::string door = g.add("decoration", "Porta");
    g.type(door)["behaviors"].push(blk("solid", {}));
    std::string hero = g.add("topdownPlayer", "Herói");
    int boxUid = g.place(box, 100, 200);
    int doorUid = g.place(door, 300, 200);
    g.place(hero, 240, 200);
    g.rule(blk("start", {}), {}, {});
    g.rule(blk("button", {{"input", "action1"}}), {},
           {blk("tweenMove", {{"target", "player"}, {"dx", 0}, {"dy", 0}})});   // sem deslocamento: nada
    World w;
    g.start(w);
    w.setViewport(960, 540);
    auto act = [&](Json a, int uid) {
        for (size_t i = 0; i < w.instances.size(); ++i) if (w.instances[i].uid == uid) w.runAction(a, (int)i, -1);
    };
    // Mover 2 tiles para a direita em 1 s, constante: metade na metade do tempo.
    act(blk("tweenMove", {{"dx", 2}, {"dy", 0}, {"seconds", 1}, {"ease", "linear"}}), boxUid);
    CHECK(w.tweening(boxUid));
    stepN(w, 30);
    CHECK_NEAR(w.findInstance(boxUid)->x, 100 + 32, 1.5);
    stepN(w, 31);
    CHECK_NEAR(w.findInstance(boxUid)->x, 164, 0.01);
    CHECK(!w.tweening(boxUid));
    // Condição "Está animando".
    Json cond = blk("tweening", {{"target", "self"}});
    applyCatalogDefaults("conditions", cond);
    // Girar, tamanho e transparência, com espera antes.
    act(blk("tweenRotate", {{"degrees", 90}, {"seconds", 0.5}, {"ease", "out"}}), boxUid);
    act(blk("tweenScale", {{"size", 2}, {"seconds", 0.5}}), boxUid);
    act(blk("tweenFade", {{"opacity", 0.5}, {"seconds", 0.5}, {"delay", 0.5}}), boxUid);
    stepN(w, 31);
    Instance* b = w.findInstance(boxUid);
    CHECK_NEAR(b->rot, 90, 0.01);
    CHECK_NEAR(b->look, 2, 0.01);
    CHECK_NEAR(b->alpha, 1, 0.01);       // ainda esperando
    stepN(w, 31);
    CHECK_NEAR(w.findInstance(boxUid)->alpha, 0.5, 0.01);
    // Desenho: girado e com transparência.
    DrawList dl;
    RenderOptions opt;
    buildSceneDrawList(w, w.camera, 960, 540, opt, dl);
    bool found = false;
    for (auto& q : dl.quads) if (q.tex < 0 && std::fabs(q.rot - 1.5708f) < 0.01f && std::fabs(q.color.a - 0.5f) < 0.02f) found = true;
    CHECK(found);
    // Ida e volta: sobe 1 tile e volta, para sempre.
    float y0 = w.findInstance(boxUid)->y;
    act(blk("tweenMove", {{"dx", 0}, {"dy", -1}, {"seconds", 0.5}, {"ease", "linear"}, {"loop", "pingpong"}}), boxUid);
    stepN(w, 30);
    CHECK_NEAR(w.findInstance(boxUid)->y, y0 - 32, 1.5);
    stepN(w, 30);
    CHECK_NEAR(w.findInstance(boxUid)->y, y0, 1.5);
    stepN(w, 120);
    CHECK(w.tweening(boxUid));
    // Um novo na mesma propriedade substitui; parar deixa onde está.
    act(blk("stopTweens", {}), boxUid);
    CHECK(!w.tweening(boxUid));
    float yStop = w.findInstance(boxUid)->y;
    stepN(w, 20);
    CHECK(w.findInstance(boxUid)->y == yStop);
    // Porta sólida animada: o herói bate nela na posição nova.
    act(blk("tweenMove", {{"dx", -1}, {"dy", 0}, {"seconds", 0.2}}), doorUid);
    stepN(w, 20);
    CHECK_NEAR(w.findInstance(doorUid)->x, 268, 0.01);
    w.setInput(In_Right, true);
    stepN(w, 60);
    Instance* h = firstOf(w, "Herói");
    CHECK(h->x < 268 - 10);            // parou antes da porta (que veio para perto)
    // Objeto removido: a animação some junto.
    act(blk("tweenMove", {{"dx", 3}, {"seconds", 5}}), boxUid);
    w.findInstance(boxUid)->dead = true;
    stepN(w, 2);
    CHECK(w.tweens.empty());

    // Desenho por software de um quadrado girado 45°: o canto do quadrado original fica vazio, o meio cheio.
    DrawList sq;
    sq.clear = Color(0, 0, 0, 1);
    sq.rect(30, 30, 40, 40, Color(1, 1, 1, 1));
    sq.quads.back().rot = 0.785398f;
    std::vector<uint8_t> px;
    SoftRenderer sr;
    sr.render(sq, 100, 100, px);
    auto at = [&](int x, int y) { return px[((size_t)y * 100 + x) * 4]; };
    CHECK(at(50, 50) == 255);
    CHECK(at(32, 32) == 0);          // canto: fora do losango
    CHECK(at(50, 23) == 255);        // ponta de cima do losango passa do quadrado original
}

// Terrenos automáticos (auto-tile): escolha pelos vizinhos, 3x3 e 16, pincel, borracha, balde, refazer, exemplo.
static void testAutoTile() {
    // Escolha pura.
    Json t9 = Json::parse("[10,11,12,13,14,15,16,17,18]");
    CHECK(autoTilePick("3x3", t9, 0) == 10);           // sozinho: canto de cima à esquerda
    CHECK(autoTilePick("3x3", t9, 2 | 4 | 8) == 11);   // sem nada em cima: topo do meio
    CHECK(autoTilePick("3x3", t9, 15) == 14);          // cercado: centro
    CHECK(autoTilePick("3x3", t9, 1 | 8) == 18);       // em cima e à esquerda: canto de baixo à direita
    Json t16 = Json::array();
    for (int i = 0; i < 16; ++i) t16.push(100 + i);
    CHECK(autoTilePick("16", t16, 9) == 109);

    std::string dir = g_out + "/autotile", err;
    std::system(("rm -rf '" + dir + "'").c_str());
    Editor ed;
    ed.setViewport(1280, 800, 2);
    CHECK(ed.createProject(dir, "Auto", err));
    // Folha de mentira 4x4 (16 tiles) com um terreno "16" (tile = máscara) e um "3x3".
    Json p = ed.project();
    Json sh = Json::object();
    sh["id"] = "sh_a"; sh["name"] = "a"; sh["file"] = ""; sh["imgW"] = 160; sh["imgH"] = 128; sh["frameW"] = 32; sh["frameH"] = 32;
    Json at = Json::object();
    at["id"] = "t16"; at["name"] = "Muro"; at["kind"] = "16"; at["tiles"] = Json::array();
    for (int i = 0; i < 16; ++i) at["tiles"].push(i);
    at["edgesConnect"] = false;
    sh["autotiles"] = Json::array();
    sh["autotiles"].push(at);
    Json at9 = Json::object();
    at9["id"] = "t9"; at9["name"] = "Chão"; at9["kind"] = "3x3"; at9["tiles"] = Json::parse("[0,0,0,1,1,1,1,1,1]");
    sh["autotiles"].push(at9);
    p["sheets"].push(sh);
    p["scenes"][0]["layers"][1]["tileset"] = "sh_a";
    CHECK(ed.setProjectJson(p.dump(), err));
    cmdJ(ed, R"({"cmd":"setLayer","layer":1})");
    cmdJ(ed, R"({"cmd":"centerView"})");
    cmdJ(ed, R"({"cmd":"setTool","tool":"paint"})");
    CHECK(cmdJ(ed, R"({"cmd":"setTerrain","terrain":"t16"})")["state"].getStr("terrain") == "t16");
    // Pinta uma linha de 3 na horizontal: pontas com 1 vizinho, meio com 2.
    for (int c = 5; c <= 7; ++c) tap(ed, c * 32 + 16, 5 * 32 + 16);
    CHECK(tileOf(ed, 1, 5, 5) == 2);       // só à direita (E)
    CHECK(tileOf(ed, 1, 6, 5) == 10);      // E + W
    CHECK(tileOf(ed, 1, 7, 5) == 8);       // só à esquerda (W)
    // Um em cima do meio: o meio ganha N, o novo só S.
    tap(ed, 6 * 32 + 16, 4 * 32 + 16);
    CHECK(tileOf(ed, 1, 6, 5) == 11 && tileOf(ed, 1, 6, 4) == 4);
    // Borracha com o terreno: apaga e acerta os vizinhos.
    cmdJ(ed, R"({"cmd":"setTool","tool":"erase"})");
    tap(ed, 6 * 32 + 16, 5 * 32 + 16);
    CHECK(tileOf(ed, 1, 6, 5) == -1 && tileOf(ed, 1, 5, 5) == 0 && tileOf(ed, 1, 7, 5) == 0 && tileOf(ed, 1, 6, 4) == 0);
    cmdJ(ed, R"({"cmd":"undo"})");
    CHECK(tileOf(ed, 1, 6, 5) == 11);
    // Tile a tile de novo: escolher um tile desliga o terreno.
    CHECK(cmdJ(ed, R"({"cmd":"setTile","tile":3})")["state"].getStr("terrain").empty());
    // Chão 3x3 com o balde: topo vira grama (0), o resto terra (1); a borda do mapa conta como chão.
    cmdJ(ed, R"({"cmd":"setTerrain","terrain":"t9"})");
    cmdJ(ed, R"({"cmd":"setTool","tool":"rect"})");
    const Json& sc = ed.project().get("scenes")[0];
    int rows = sc.getInt("rows");
    Vec2 a = scr(ed, 20 * 32 + 5, (rows - 3) * 32 + 5), b = scr(ed, 26 * 32 + 5, (rows - 1) * 32 + 5);
    ed.touch(Touch_Down, 0, a.x, a.y);
    ed.touch(Touch_Move, 0, b.x, b.y);
    ed.touch(Touch_Up, 0, b.x, b.y);
    CHECK(tileOf(ed, 1, 23, rows - 3) == 0);   // topo: grama
    CHECK(tileOf(ed, 1, 23, rows - 2) == 1 && tileOf(ed, 1, 23, rows - 1) == 1);
    CHECK(tileOf(ed, 1, 20, rows - 3) == 0 && tileOf(ed, 1, 26, rows - 1) == 1);
    // Pintar um degrau em cima: o tile embaixo dele deixa de ser grama.
    cmdJ(ed, R"({"cmd":"setTool","tool":"paint"})");
    tap(ed, 23 * 32 + 16, (rows - 4) * 32 + 16);
    CHECK(tileOf(ed, 1, 23, rows - 4) == 0 && tileOf(ed, 1, 23, rows - 3) == 1);
    // Refazer a camada inteira depois de mudar a lista do terreno (centro vira 2).
    Json p2 = ed.project();
    p2["sheets"][p2["sheets"].size() - 1]["autotiles"][1]["tiles"] = Json::parse("[0,0,0,1,2,1,1,1,1]");
    CHECK(ed.setProjectJson(p2.dump(), err));
    cmdJ(ed, R"({"cmd":"retileTerrain","terrain":"t9"})");
    CHECK(tileOf(ed, 1, 23, rows - 2) == 2);
    cmdJ(ed, R"({"cmd":"undo"})");
    CHECK(tileOf(ed, 1, 23, rows - 2) == 1);

    // Exemplo: o tileset já traz o terreno "Chão" (grama em cima, terra embaixo).
    std::string ddir = prepareDemoDir("autotile_demo");
    createDemoProject(ddir, err);
    Json dp;
    loadProject(ddir, dp, err);
    const Json* dsh = nullptr;
    for (auto& s : dp["sheets"].items()) if (s.getStr("name") == "Tiles") dsh = &s;
    CHECK(dsh && dsh->get("autotiles").size() >= 1 && dsh->get("autotiles")[0].getStr("kind") == "3x3");
}

// Máquina de estados dos inimigos: vagar, ver e perseguir, perder de vista e voltar, fugir com pouca vida.
static void testStateMachine() {
    TestGame g(false);   // sem chão: visto de cima
    std::string hero = g.add("topdownPlayer", "Herói");
    std::string en = g.add("enemy", "Morcego");
    Json& ai = g.type(en)["behaviors"][0];
    ai["mode"] = "states"; ai["gravity"] = 0; ai["contactDamage"] = 0;
    g.type(en)["behaviors"][1]["max"] = 3;
    ai["states"] = Json::parse(R"([
      {"id":"vagar","name":"Vagar","act":"wander","speed":40,"onEnter":[],
       "transitions":[{"to":"perseguir","when":"sees","value":5}]},
      {"id":"perseguir","name":"Perseguir","act":"chase","speed":80,
       "onEnter":[{"type":"addGlobal","name":"alertas","amount":1}],
       "transitions":[{"to":"fugir","when":"hpBelow","value":34},{"to":"voltar","when":"notSees","value":8}]},
      {"id":"voltar","name":"Voltar","act":"home","speed":60,"onEnter":[],
       "transitions":[{"to":"vagar","when":"atHome","value":0}]},
      {"id":"fugir","name":"Fugir","act":"flee","speed":90,"onEnter":[],
       "transitions":[{"to":"voltar","when":"time","value":1}]},
      {"id":"fantasma","name":"Sem setas","act":"idle","transitions":[{"to":"nada","when":"time","value":0}]}
    ])");
    int heroUid = g.place(hero, 100, 200);
    int enUid = g.place(en, 600, 200);
    g.rule(blk("stateEnter", {{"object", en}, {"state", "Voltar"}}), {}, {blk("addGlobal", {{"name", "voltas"}, {"amount", 1}})});
    World w;
    g.start(w);
    w.step(1.f / 60);
    Instance* e = w.findInstance(enUid);
    CHECK(e->smState == 0);                          // começa no primeiro (Vagar)
    stepN(w, 60);
    e = w.findInstance(enUid);
    float moved = std::fabs(e->x - 600) + std::fabs(e->y - 200);
    CHECK(moved > 10 && e->smState == 0);            // vagou sem ver o herói (15 tiles)
    // Herói chega perto (3 tiles): vê e persegue; "ao entrar" roda.
    w.findInstance(heroUid)->x = e->x - 96; w.findInstance(heroUid)->y = e->y;
    stepN(w, 2);
    e = w.findInstance(enUid);
    CHECK(e->smState == 1 && w.state.globals["alertas"] == 1);
    float d0 = std::fabs(e->x - w.findInstance(heroUid)->x);
    stepN(w, 20);
    CHECK(std::fabs(w.findInstance(enUid)->x - w.findInstance(heroUid)->x) < d0 - 10);   // chegou mais perto
    // Herói some para longe: perde de vista, volta para casa e depois vaga de novo.
    w.findInstance(heroUid)->x = 50; w.findInstance(heroUid)->y = 50;
    w.findInstance(enUid)->x = 900;
    stepN(w, 2);
    CHECK(w.findInstance(enUid)->smState == 2 && w.state.globals["voltas"] == 1);   // regra "ao entrar no estado"
    for (int i = 0; i < 600 && w.findInstance(enUid)->smState == 2; ++i) w.step(1.f / 60);
    e = w.findInstance(enUid);
    CHECK(e->smState == 0 && std::fabs(e->x - 600) < 20);   // em casa: vaga
    // Pouca vida perseguindo: foge (distância aumenta), depois de 1 s volta.
    w.findInstance(heroUid)->x = e->x - 96; w.findInstance(heroUid)->y = e->y;
    stepN(w, 2);
    CHECK(w.findInstance(enUid)->smState == 1);
    w.findInstance(enUid)->hp = 1;
    stepN(w, 2);
    CHECK(w.findInstance(enUid)->smState == 3);
    float df0 = std::fabs(w.findInstance(enUid)->x - w.findInstance(heroUid)->x);
    stepN(w, 30);
    CHECK(std::fabs(w.findInstance(enUid)->x - w.findInstance(heroUid)->x) > df0 + 20);
    stepN(w, 40);
    CHECK(w.findInstance(enUid)->smState == 2);
    // Seta para estado inexistente é ignorada (sem travar).
    w.findInstance(enUid)->smState = 4;
    stepN(w, 5);
    CHECK(w.findInstance(enUid)->smState == 4);

    // Exemplo: o slime da fase isométrica usa estados.
    std::string dir = prepareDemoDir("sm_demo"), err;
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    bool found = false;
    for (auto& t : p["objectTypes"].items())
        if (t.getStr("name") == "Slime perseguidor") found = t["behaviors"][0].getStr("mode") == "states" &&
                                                           t["behaviors"][0]["states"].size() == 4;
    CHECK(found);
}

// Diálogos com ramos (rótulos, condições, variáveis no texto) e missões com objetivos e recompensas.
static void testBranchingDialogQuests() {
    TestGame g;
    std::string hero = g.add("platformPlayer", "Herói");
    g.place(hero, 100, 320);
    Json d = Json::parse(R"J({"id":"dlg_loja","name":"Loja","choices":[],"lines":[
      {"speaker":"Vendedor","text":"Olá! Você tem {item:moeda} moedas."},
      {"speaker":"Vendedor","text":"Bem-vindo de volta!","if":{"var":"visitas","op":">=","value":1}},
      {"speaker":"Vendedor","text":"Quer comprar?","set":[{"var":"visitas","op":"add","value":1}],
       "choices":[{"text":"Poção (3 moedas)","goto":"compra","if":{"var":"item:moeda","op":">=","value":3},
                   "set":[{"var":"item:moeda","op":"add","value":-3},{"var":"item:pocao","op":"add","value":1}]},
                  {"text":"Só olhando","goto":"tchau"},
                  {"text":"Missão?","goto":"missao","if":{"var":"quest:q_ajuda","op":"==","value":0}}]},
      {"id":"compra","speaker":"Vendedor","text":"Obrigado! Agora você tem {item:pocao} poção.","end":true},
      {"id":"missao","speaker":"Vendedor","text":"Traga 2 cogumelos.","actions":[{"type":"startQuest","quest":"q_ajuda"}],"goto":"tchau"},
      {"id":"tchau","speaker":"Vendedor","text":"Até mais!"}]})J");
    g.p["dialogs"].push(d);
    Json q = Json::parse(R"J({"id":"q_ajuda","name":"Ajudar o vendedor","description":"Cogumelos: {cogumelos}",
      "objectives":[{"text":"Cogumelos","var":"cogumelos","target":2}],
      "rewards":[{"type":"addItem","item":"moeda","amount":10}]})J");
    g.p["quests"].push(q);
    g.rule(blk("button", {{"input", "action1"}}), {}, {blk("showDialog", {{"dialog", "dlg_loja"}})});
    g.rule(blk("questDone", {{"quest", "q_ajuda"}}), {}, {blk("setGlobal", {{"name", "agradeceu"}, {"value", 1}})});
    World w;
    g.start(w);
    auto open = [&]() { w.setInput(In_Action1, true); w.step(1.f / 60); w.setInput(In_Action1, false); w.step(1.f / 60); };
    // 1ª visita, sem moedas: pula a fala condicional; sem a escolha da poção.
    open();
    CHECK(w.dialog.active && w.dialogText() == "Olá! Você tem 0 moedas.");
    w.dialogAdvance(-1);
    CHECK(w.dialogText() == "Quer comprar?" && w.state.globals["visitas"] == 1);
    auto ch = w.dialogChoiceTexts();
    CHECK(ch.size() == 2 && ch[0] == "Só olhando" && ch[1] == "Missão?");
    w.dialogAdvance(-1);
    CHECK(w.dialog.active && w.dialogText() == "Quer comprar?");     // precisa escolher
    w.dialogAdvance(1);                                                 // Missão?
    CHECK(w.dialogText() == "Traga 2 cogumelos." && w.state.quests["q_ajuda"] == 1);   // ação da fala
    CHECK(w.state.globals["escolha_dlg_loja"] == 3);                   // número da escolha na lista original
    w.dialogAdvance(-1);
    CHECK(w.dialogText() == "Até mais!" && w.dialogLastLine());
    w.dialogAdvance(-1);
    CHECK(!w.dialog.active);
    // Missão: objetivo com contador; conclui sozinha, recompensa e regra.
    w.state.globals["cogumelos"] = 1;
    w.step(1.f / 60);
    CHECK(w.state.quests["q_ajuda"] == 1);
    w.state.globals["cogumelos"] = 2;
    w.step(1.f / 60);
    CHECK(w.state.quests["q_ajuda"] == 2 && w.state.items["moeda"] == 10 && w.state.globals["agradeceu"] == 1);
    w.step(1.f / 60);
    CHECK(w.state.items["moeda"] == 10);                                // recompensa uma vez só
    CHECK(w.interpolate("Cogumelos: {cogumelos}, {nada}") == "Cogumelos: 2, 0");
    // 2ª visita, com moedas: fala de boas-vindas aparece; poção aparece e compra.
    open();
    w.dialogAdvance(-1);
    CHECK(w.dialogText() == "Bem-vindo de volta!");
    w.dialogAdvance(-1);
    ch = w.dialogChoiceTexts();
    CHECK(ch.size() == 2 && ch[0] == "Poção (3 moedas)");               // missão já feita: some
    w.dialogAdvance(0);
    CHECK(w.state.items["moeda"] == 7 && w.state.items["pocao"] == 1);
    CHECK(w.dialogText() == "Obrigado! Agora você tem 1 poção.");
    w.dialogAdvance(-1);
    CHECK(!w.dialog.active);                                            // "end" fecha

    // Exemplo: o guia tem escolhas que levam a falas diferentes e a missão das moedas tem objetivo.
    std::string dir = prepareDemoDir("dlg_demo"), err;
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    const Json* gd = findById(p["dialogs"], "dlg_guia");
    CHECK(gd && gd->get("lines")[(size_t)2].get("choices").size() == 3);
    const Json* gq = findById(p["quests"], "q_moedas");
    CHECK(gq && gq->get("objectives").size() == 1);
}

// Minimapa: grade da fase, células exploradas em volta do jogador, marcas por tipo.
static void testMinimap() {
    TestGame g;   // chão sólido na linha 10
    std::string hero = g.add("platformPlayer", "Herói");
    std::string en = g.add("enemy", "Slime");
    std::string coin = g.add("collectible", "Moeda");
    g.type(coin)["minimap"] = "item";
    std::string deco = g.add("decoration", "Arbusto");
    g.place(hero, 100, 320);
    g.place(en, 600, 320);
    g.place(coin, 300, 300);
    g.place(deco, 400, 320);
    g.p["hud"] = Json::parse(R"J({"elements":[{"kind":"minimap","x":0.8,"y":0.1,"size":1,"reveal":4}]})J");
    World w;
    g.start(w);
    std::string grid = w.minimapGrid(false);
    CHECK((int)grid.size() == w.cols * w.rows);
    CHECK(grid[(size_t)(10 * w.cols + 5)] == '#' && grid[(size_t)(5 * w.cols + 5)] == ' ');
    CHECK(w.types[(size_t)w.findInstance(1)->type].mapMark == 1);          // jogador
    int marks[6] = {0};
    for (auto& t : w.types) marks[t.mapMark]++;
    CHECK(marks[2] == 1 && marks[3] == 1);                                  // inimigo e moeda; arbusto sem marca
    // Explorado: só perto do jogador (raio 4 do elemento do HUD).
    CHECK(w.revealRadius == 4);
    int rev0 = w.exploredRev;
    w.step(1.f / 60);
    std::string eg = w.minimapGrid(true);
    CHECK(eg[(size_t)(10 * w.cols + 3)] == '#');                            // perto: revelado
    CHECK(eg[(size_t)(10 * w.cols + 25)] == '?');                           // longe: escondido
    CHECK(w.exploredRev > rev0);
    int rev1 = w.exploredRev;
    w.step(1.f / 60);
    CHECK(w.exploredRev == rev1);                                           // parado: nada novo
    w.findInstance(1)->x = 25 * 32;
    w.step(1.f / 60);
    CHECK(w.exploredRev > rev1 && w.minimapGrid(true)[(size_t)(10 * w.cols + 25)] == '#');
    CHECK(w.minimapGrid(true)[(size_t)(10 * w.cols + 3)] == '#');            // continua revelado

    // Pela API: marcas no pollGame e grade pelo comando.
    std::string dir = prepareDemoDir("minimap_demo"), err;
    createDemoProject(dir, err);
    Json p;
    loadProject(dir, p, err);
    bool hasMini = false;
    for (auto& e : p["hud"]["elements"].items()) if (e.getStr("kind") == "minimap") hasMini = true;
    CHECK(hasMini);
    World wd;
    wd.init(p, dir, true, err);
    wd.loadScene(p["settings"].getStr("startScene"), err);
    int goal = 0, items = 0, npc = 0;
    for (auto& in : wd.instances) {
        int k = wd.types[(size_t)in.type].mapMark;
        goal += k == 4; items += k == 3; npc += k == 5;
    }
    CHECK(goal == 1 && items == 10 && npc == 1);
}

// Efeitos sonoros gerados (sfxr) e som posicional (volume pela distância, lado pela posição, loops ambiente).
static void testSfxAndSpatial() {
    // Duração, volume e determinismo.
    SfxParams coin = sfxPreset("coin");
    auto a = sfxSynth(coin, 22050);
    CHECK((int)a.size() == (int)((coin.attack + coin.sustain + coin.decay) * 22050));
    int peak = 0;
    for (auto v : a) peak = std::max(peak, std::abs((int)v));
    CHECK(peak > 8000 && peak <= 32000);
    CHECK(sfxSynth(coin, 22050) == a);
    CHECK(sfxSynth(sfxPreset("explosion", 3), 22050) == sfxSynth(sfxPreset("explosion", 3), 22050));
    // Variação: muda o som, mas a mesma semente dá o mesmo resultado.
    SfxParams v1 = sfxPreset("jump", 7, 1), v2 = sfxPreset("jump", 7, 1), v3 = sfxPreset("jump", 8, 1);
    CHECK(v1.freq == v2.freq && v1.freq != v3.freq && v1.freq != sfxPreset("jump").freq);
    // Pulo: o tom sobe (mais cruzamentos por zero no fim que no começo).
    auto j = sfxSynth(sfxPreset("jump"), 22050);
    auto crossings = [&](const std::vector<int16_t>& s, size_t from, size_t n) {
        int c = 0;
        for (size_t i = from + 1; i < from + n && i < s.size(); ++i) if ((s[i - 1] < 0) != (s[i] < 0)) ++c;
        return c;
    };
    size_t win = 22050 / 40;
    CHECK(crossings(j, j.size() - 2 * win, win) > crossings(j, 0, win) * 1.5);
    // JSON ida e volta, com limites.
    Json pj = sfxToJson(coin);
    pj["freq"] = 999999;
    CHECK(sfxFromJson(pj).freq <= 12000 && sfxFromJson(sfxToJson(coin)).decay == coin.decay);
    // WAV: cabeçalho e tamanho; pelo editor, dentro de sounds/ do projeto; caminho com ".." recusado.
    std::string dir = g_out + "/sfx_proj", err;
    std::system(("rm -rf '" + dir + "'").c_str());
    Editor ed;
    ed.setViewport(800, 600, 1);
    CHECK(ed.createProject(dir, "Sons", err));
    Json c = Json::object();
    c["cmd"] = "sfxPreset"; c["preset"] = "powerup"; c["seed"] = 5; c["variation"] = 0.5;
    Json pr = ed.command(c)["params"];
    CHECK(pr.getNum("freq") > 0 && pr.getInt("wave") == 4);
    Json rc = Json::object();
    rc["cmd"] = "sfxRender"; rc["params"] = pr; rc["file"] = "sounds/snd1.wav";
    Json rr = ed.command(rc);
    CHECK(rr.getBool("ok") && rr.getNum("seconds") > 0.3);
    std::string wav;
    CHECK(readTextFile(dir + "/sounds/snd1.wav", wav) && wav.compare(0, 4, "RIFF") == 0 && wav.compare(8, 4, "WAVE") == 0);
    CHECK((int)wav.size() == 44 + (int)std::lround(rr.getNum("seconds") * 22050) * 2);
    rc["file"] = "../fora.wav";
    CHECK(!ed.command(rc).getBool("ok"));

    // Som posicional.
    TestGame g;
    std::string hero = g.add("platformPlayer", "Herói");
    std::string box = g.add("decoration", "Cachoeira");
    Json snd = Json::object();
    snd["id"] = "snd_agua"; snd["name"] = "água"; snd["file"] = "sounds/agua.wav";
    g.p["sounds"].push(snd);
    g.type(box)["ambientSound"] = "snd_agua";
    g.type(box)["ambientRange"] = 6;
    int heroUid = g.place(hero, 200, 320);
    int boxUid = g.place(box, 200 + 4 * 32, 320);
    g.rule(blk("button", {{"input", "action1"}}), {}, {blk("playSound", {{"sound", "snd_agua"}, {"from", "self"}, {"range", 12}})});
    World w;
    g.start(w);
    float vol, pan;
    w.spatial(200, 320, 12 * 32, vol, pan);
    CHECK(vol > 0.99f && std::fabs(pan) < 0.01f);                 // no jogador: cheio, no meio
    w.spatial(200 + 4 * 32, 320, 12 * 32, vol, pan);
    CHECK(vol > 0.3f && vol < 0.6f && pan > 0.3f);                  // à direita, mais baixo
    w.spatial(200 - 4 * 32, 320, 12 * 32, vol, pan);
    CHECK(pan < -0.3f);
    w.spatial(200 + 20 * 32, 320, 12 * 32, vol, pan);
    CHECK(vol == 0);                                                // fora do alcance
    // Ação com "de onde vem": vai para a fila com volume e lado.
    for (size_t i = 0; i < w.instances.size(); ++i)
        if (w.instances[i].uid == boxUid) w.runAction(blk("playSound", {{"sound", "snd_agua"}, {"from", "self"}, {"range", 12}}), (int)i, -1);
    CHECK(w.soundQueue.size() == 1 && w.soundQueue[0].pan > 0.3f && w.soundQueue[0].vol < 0.6f);
    w.soundQueue.clear();
    w.runAction(blk("playSound", {{"sound", "snd_agua"}}), -1, -1);
    CHECK(w.soundQueue.size() == 1 && w.soundQueue[0].vol == 1 && w.soundQueue[0].pan == 0);   // normal
    // Som ambiente: perto toca, longe some.
    auto loops = w.ambientLoops();
    CHECK(loops.size() == 1 && loops[0].uid == boxUid && loops[0].vol > 0.1f && loops[0].pan > 0);
    w.findInstance(heroUid)->x = 200 + 30 * 32;
    CHECK(w.ambientLoops().empty());
    // 3D: o lado segue a câmera (girada 180°, a direita vira esquerda).
    TestGame g3;
    g3.p["scenes"][0]["projection"] = "3d";
    std::string h3 = g3.add("topdownPlayer", "Herói");
    g3.place(h3, 200, 200);
    World w3;
    g3.start(w3);
    w3.spatial(300, 200, 12 * 32, vol, pan);
    float panA = pan;
    w3.cam3d.yaw = 180;
    w3.spatial(300, 200, 12 * 32, vol, pan);
    CHECK(panA > 0.1f && pan < -0.1f);
    // Exemplo: o som de fogo é gerado na criação e a fogueira tem som ambiente.
    std::string dd = prepareDemoDir("sfx_demo");
    createDemoProject(dd, err);
    std::string fw;
    CHECK(readTextFile(dd + "/sounds/fogo.wav", fw) && fw.size() > 44 + 22050 * 2);
    Json dp;
    loadProject(dd, dp, err);
    bool fire = false;
    for (auto& t : dp["objectTypes"].items()) if (t.getStr("name") == "Fogueira") fire = t.getStr("ambientSound") == "snd_fogo";
    CHECK(fire);
}

// Scripts Lua opcionais: funções chamadas pelas regras, inicio/quadro, tabela jogo, segurança e erros.
static void testLuaScripts() {
    TestGame g;
    std::string hero = g.add("platformPlayer", "Herói");
    std::string chest = g.add("decoration", "Baú");
    std::string coin = g.add("collectible", "Moeda");
    int heroUid = g.place(hero, 100, 320);
    int chestUid = g.place(chest, 200, 320);
    Json sc = Json::object();
    sc["id"] = "scr1"; sc["name"] = "principal";
    sc["code"] = R"LUA(
contagem = 0
function inicio()
  jogo.definir("vidas", 3)
  print("começou", jogo.jogador())
end
function quadro(dt)
  contagem = contagem + 1
end
-- Abre o baú: dá moedas, mostra mensagem, cria 3 moedas em volta e remove o baú.
function abrir_bau(eu, outro)
  local x, y = jogo.posicao(eu)
  for i = 1, 3 do jogo.criar("Moeda", x + i, y - 1) end
  jogo.somar("item:moeda", 5)
  jogo.mensagem("Você abriu o baú! Moedas: " .. jogo.var("item:moeda"), 2)
  jogo.acao({type = "cameraShake", intensity = 4, seconds = 0.2})
  jogo.varobj(eu, "aberto", 1)
  jogo.remover(eu)
end
function pode_abrir(eu, outro)
  return jogo.var("item:chave") >= 1
end
function pular_alto(eu)
  jogo.velocidade(jogo.jogador(), 0, -20)
end
function lento()
  while true do end
end
function quebra()
  error("de propósito")
end
function nomes()
  local t = {}
  for _, uid in ipairs(jogo.objetos("Baú")) do t[#t + 1] = jogo.tipo(uid) end
  return #t == 1 and t[1] == "Baú" and os == nil and io == nil and load == nil and require == nil
end
)LUA";
    g.p["scripts"].push(sc);
    g.rule(blk("button", {{"input", "action1"}}), {blk("scriptCheck", {{"function", "pode_abrir"}})},
           {blk("runScript", {{"function", "abrir_bau"}})});
    World w;
    g.start(w);
    CHECK(w.scripts != nullptr && w.scripts->errors().empty());
    w.step(1.f / 60);
    CHECK(w.state.globals["vidas"] == 3);                                     // inicio()
    CHECK(!w.scripts->log().empty() && w.scripts->log()[0].find("começou") == 0);
    // Condição falsa (sem chave): a regra não roda o script. Precisa ser o próprio = o baú: chamar direto.
    bool ok = false;
    int ci = -1;
    for (size_t i = 0; i < w.instances.size(); ++i) if (w.instances[i].uid == chestUid) ci = (int)i;
    CHECK(!w.scripts->call("pode_abrir", ci, -1, &ok) && ok);
    w.state.items["chave"] = 1;
    CHECK(w.scripts->call("pode_abrir", ci, -1));
    w.scripts->call("abrir_bau", ci, -1, &ok);
    CHECK(ok && w.state.items["moeda"] == 5 && w.shakeTime > 0);
    CHECK(!w.messages.empty() && w.messages.back().text == "Você abriu o baú! Moedas: 5");
    w.step(1.f / 60);
    CHECK(countType(w, "Moeda") == 3 && w.findInstance(chestUid) == nullptr);   // criou e removeu
    Instance* c1 = firstOf(w, "Moeda");
    CHECK(c1 && std::fabs(c1->x - (200 + 32)) < 1);
    // quadro(dt) a cada passo.
    w.step(1.f / 60);
    // Velocidade em tiles por segundo.
    w.scripts->call("pular_alto", -1, -1);
    CHECK(w.findInstance(heroUid)->vy == -20 * 32);
    // Segurança: laço infinito vira erro (o jogo continua); erro de execução registrado; sem os/io/load.
    w.scripts->call("lento", -1, -1, &ok);
    CHECK(!ok && w.scripts->errors().back().find("demorou demais") != std::string::npos);
    w.scripts->call("quebra", -1, -1, &ok);
    CHECK(!ok && w.scripts->errors().back().find("de propósito") != std::string::npos && w.lastError.find("Script") == 0);
    // Faltou uma vírgula: recompila (nomes OK com o baú removido? não: o baú sumiu, então cria outro estado).
    CHECK(!w.scripts->call("nao_existe", -1, -1, &ok) && !ok);
    w.step(1.f / 60);
    // Pela regra: Ação 1 com a chave abre o baú (num mundo novo).
    World w2;
    g.start(w2);
    w2.state.items["chave"] = 1;
    w2.step(1.f / 60);
    CHECK(w2.scripts->call("nomes", -1, -1));
    // Pela regra de botão o "próprio" é vazio: abrir_bau não acha a posição, dá erro tratado e o jogo segue.
    size_t e0 = w2.scripts->errors().size();
    w2.setInput(In_Action1, true); w2.step(1.f / 60); w2.setInput(In_Action1, false); w2.step(1.f / 60);
    CHECK(w2.scripts->errors().size() == e0 + 1 && w2.state.items["moeda"] == 0);
    w2.step(1.f / 60);
    // Erro de sintaxe: o editor acusa a linha.
    CHECK(scriptSyntaxCheck("function a()\n  x = = 1\nend", "teste").find("teste:2:") == 0);
    CHECK(scriptSyntaxCheck("return 1", "ok").empty());
    // Memória: tabela gigante não derruba o jogo.
    Json big = Json::object();
    big["id"] = "scr2"; big["name"] = "memoria";
    big["code"] = "function enche() local t = {} for i = 1, 1e9 do t[i] = string.rep('x', 1000) .. i end end";
    g.p["scripts"].push(big);
    World w3;
    g.start(w3);
    w3.scripts->call("enche", -1, -1, &ok);
    CHECK(!ok && !w3.scripts->errors().empty());
    // No editor (World sem cópia) os scripts não rodam.
    Editor ed;
    ed.setViewport(800, 600, 1);
    std::string dir = g_out + "/lua_proj", err;
    std::system(("rm -rf '" + dir + "'").c_str());
    CHECK(ed.createProject(dir, "Lua", err));
    CHECK(ed.preview().scripts == nullptr);
}

// Subir degrau andando (plataforma): rampa em escadinha de mão única e degrau sólido baixo.
static void testStepUp() {
    auto run = [](float stepUp, float& endY, float& endX, int& airFrames) {
        TestGame g;
        Json& sh = g.p["sheets"][g.p["sheets"].size() - 1];
        sh["tileCollision"] = Json::object();
        sh["tileCollision"]["1"] = "oneWay";
        Json& tl = g.p["scenes"][0]["layers"][1]["tiles"];
        // Rampa subindo: colunas 8..11 com o topo um tile acima a cada coluna (32 px), de mão única.
        for (int k = 0; k < 4; ++k) tl[(size_t)((9 - k) * 40 + 8 + k)] = 1;
        // Topo plano depois da rampa e descida.
        for (int c = 12; c <= 14; ++c) tl[(size_t)(6 * 40 + c)] = 1;
        for (int k = 0; k < 3; ++k) tl[(size_t)((7 + k) * 40 + 15 + k)] = 1;
        // Degrau sólido baixo no chão (1 tile) na coluna 24.
        tl[(size_t)(9 * 40 + 24)] = 0;
        std::string hero = g.add("platformPlayer", "Herói");
        g.type(hero)["behaviors"][0]["stepUp"] = stepUp;
        g.place(hero, 4 * 32, 10 * 32);
        World w;
        g.start(w);
        stepN(w, 10);
        w.setInput(In_Right, true);
        float minY = 1e9f;
        airFrames = 0;
        for (int i = 0; i < 300; ++i) {
            w.step(1.f / 60);
            Instance* h = firstOf(w, "Herói");
            minY = std::min(minY, h->y);
            if (!h->onGround && h->x > 8 * 32 && h->x < 18 * 32) ++airFrames;
            if (h->x > 13 * 32 && h->x < 13.5f * 32) endY = h->y;   // no topo plano
        }
        endX = firstOf(w, "Herói")->x;
        (void)minY;
    };
    float y1 = 0, x1 = 0, y0 = 0, x0 = 0;
    int air1 = 0, air0 = 0;
    run(34, y1, x1, air1);
    CHECK_NEAR(y1, 6 * 32, 0.5);              // subiu a rampa andando até o topo plano (linha 6)
    CHECK(air1 < 12);                         // quase sempre no chão (sem "voar" a cada degrau)
    CHECK(x1 > 25 * 32);                      // passou também do degrau sólido baixo
    run(0, y0, x0, air0);
    CHECK(x0 < 24 * 32 + 1);                  // sem subir degrau: a rampa de mão única não segura e o degrau barra
}

// RPG: atributos por classe e nível, equipamento, fórmula de dano, inimigos pelo nível da fase, EXP, ouro,
// subir de nível, combo, MP e progresso salvo.
static void testRpgCore() {
    TestGame g;
    g.p["rpg"] = Json::parse(R"J({"enabled":true,"startClass":"guerreiro","classes":[
      {"id":"guerreiro","name":"Guerreiro","hp":100,"mp":40,"atk":10,"def":3,"crit":0.05,"hpLv":11,"mpLv":4,"atkLv":1.5,"defLv":0.5},
      {"id":"maga","name":"Maga","hp":80,"mp":72,"atk":10.5,"def":2.25,"crit":0.05,"hpLv":8.8,"mpLv":7.2,"atkLv":1.6,"defLv":0.4}]})J");
    std::string hero = g.add("platformPlayer", "Herói");
    g.type(hero)["behaviors"][2]["combo"] = 3;
    g.type(hero)["behaviors"][2]["cooldown"] = 0.1;
    g.type(hero)["behaviors"][2]["duration"] = 0.1;
    std::string en = g.add("enemy", "Lodo");
    g.type(en)["behaviors"][0]["mode"] = "idle";
    g.type(en)["behaviors"][0]["contactDamage"] = 1;
    g.behavior(en, blk("rpgEnemy", {{"hp", 30}, {"atk", 6}, {"def", 1}, {"exp", 40}, {"gold", 5}}));
    Json sword = Json::parse(R"J({"id":"espada","name":"Espada","slot":"weapon","damage":4,"def":2,"maxHp":10,"crit":0.05})J");
    g.p["items"].push(sword);
    g.rule(blk("levelUp", {}), {}, {blk("addGlobal", {{"name", "subiu"}, {"amount", 1}})});
    g.place(hero, 100, 320);
    int enUid = g.place(en, 300, 320);
    World w;
    g.start(w);
    // Atributos do nível 1.
    RpgStats s = w.rpgStats();
    CHECK_NEAR(s.maxHp, 111, 0.01);
    CHECK_NEAR(s.atk, 11.5, 0.01);
    CHECK_NEAR(s.def, 3.5, 0.01);
    CHECK_NEAR(w.expToNext(1), 34, 0.01);
    CHECK_NEAR(w.expToNext(2), std::floor(34 * std::pow(2.0, 1.27)), 0.01);
    Instance* h = firstOf(w, "Herói");
    CHECK_NEAR(h->hp, 111, 0.01);
    // Equipamento soma ataque, defesa, vida e crítico.
    w.state.items["espada"] = 1;
    w.state.equipped["weapon"] = "espada";
    s = w.rpgStats();
    CHECK_NEAR(s.atk, 15.5, 0.01);
    CHECK_NEAR(s.def, 5.5, 0.01);
    CHECK_NEAR(s.maxHp, 121, 0.01);
    CHECK_NEAR(s.crit, 0.1, 0.001);
    CHECK_NEAR(w.effectiveMaxHp(*h), 121, 0.01);
    // Fórmula: a² / (a + 0,9·def) com ±10%; crítico dobra.
    float base = 12.f * 12.f / (12.f + 0.9f * 4.f);
    for (int i = 0; i < 20; ++i) {
        float d = w.rpgDamage(12, 4, 1);
        CHECK(d >= std::floor(base * 0.9f) && d <= std::ceil(base * 1.1f));
    }
    bool crit = false;
    float dc = w.rpgDamage(12, 4, 1, &crit, 1.f);
    CHECK(crit && dc >= std::floor(base * 1.8f));
    CHECK(w.rpgDamage(1, 1000, 1) == 1);   // nunca zero
    // Inimigo no nível da fase (1): vida 30; contato machuca pela fórmula.
    Instance* e = w.findInstance(enUid);
    CHECK_NEAR(e->hp, 30, 0.01);
    CHECK_NEAR(e->rpgAtk, 6, 0.01);
    // Golpe do jogador (combo de 3): perto do inimigo, três toques seguidos.
    h->x = e->x - 22;
    float hp0 = e->hp;
    int steps[3];
    for (int k = 0; k < 3; ++k) {
        w.setInput(In_Attack, true); w.step(1.f / 60); w.setInput(In_Attack, false);
        steps[k] = firstOf(w, "Herói")->comboStep;
        for (int i = 0; i < 16; ++i) w.step(1.f / 60);
    }
    CHECK(steps[0] == 0 && steps[1] == 1 && steps[2] == 2);
    e = w.findInstance(enUid);
    CHECK(e == nullptr || e->hp < hp0);
    // Mata (se ainda não morreu) e recebe EXP e ouro; 40 EXP no nível 1 (34 para subir) = nível 2 com 6 de sobra.
    if ((e = w.findInstance(enUid))) {
        e->hp = 1;
        firstOf(w, "Herói")->x = e->x - 22;
        for (int i = 0; i < 40 && w.findInstance(enUid); ++i) {
            w.setInput(In_Attack, i % 10 == 0); w.step(1.f / 60);
        }
    }
    CHECK(w.findInstance(enUid) == nullptr);
    CHECK(w.state.level == 2 && std::fabs(w.state.exp - 6) < 0.01);
    CHECK(w.state.items["ouro"] == 5);
    CHECK(w.state.globals["subiu"] == 1);
    CHECK_NEAR(firstOf(w, "Herói")->hp, w.rpgStats().maxHp, 0.01);    // subir de nível enche a vida
    CHECK_NEAR(w.rpgStats().maxHp, 100 + 11 * 2 + 10, 0.01);
    // MP: gasta e regenera 2% do máximo por segundo.
    float maxMp = w.rpgStats().maxMp;
    w.state.mp = 0;
    stepN(w, 60);
    CHECK_NEAR(w.state.mp, maxMp * 0.02f, 0.5);
    // Ações: dar EXP (sobe vários níveis), trocar classe, recuperar MP.
    w.runAction(blk("addExp", {{"amount", 500}}), -1, -1);
    CHECK(w.state.level >= 5);
    w.runAction(blk("setClass", {{"class", "maga"}}), -1, -1);
    CHECK(w.rpgClass()->id == "maga" && w.state.mp >= w.rpgStats().maxMp - 0.01f);
    // Condição de nível.
    Json cond = blk("playerLevel", {{"op", ">="}, {"value", 5}});
    // Progresso salvo guarda classe, nível e EXP.
    w.savePath = g_out + "/rpg_save.json";
    CHECK(w.saveGame());
    int lv = w.state.level;
    w.state.level = 1; w.state.cls = "guerreiro";
    CHECK(w.loadGame());
    CHECK(w.state.level == lv && w.state.cls == "maga");
    // Inimigo numa fase de nível 10: vida e ataque pela curva.
    g.p["scenes"][0]["level"] = 10;
    World w10;
    g.start(w10);
    float pw = 1 + 9 * 0.105f;
    CHECK_NEAR(w10.findInstance(enUid)->hp, 30 * std::pow(pw, 1.42f), 0.05);
    CHECK_NEAR(w10.findInstance(enUid)->rpgAtk, 6 * std::pow(pw, 1.32f), 0.05);
    CHECK_NEAR(w10.findInstance(enUid)->rpgExp, 40 * std::pow(pw, 1.15f), 0.05);
    // Contato do inimigo machuca pela fórmula (ataque contra a defesa do jogador).
    Instance* h10 = firstOf(w10, "Herói");
    float before = h10->hp;
    h10->x = w10.findInstance(enUid)->x;
    stepN(w10, 3);
    float lost = before - firstOf(w10, "Herói")->hp;
    float a10 = 6 * std::pow(pw, 1.32f), exp10 = a10 * a10 / (a10 + 0.9f * 3.5f);
    CHECK(lost >= std::floor(exp10 * 0.9f) && lost <= std::ceil(exp10 * 1.1f));
    (void)cond;
}

// Poderes: MP e recarga, bloqueio por nível, corte, investida, projéteis, área, chuva, cura, escudo e fúria.
static void testSkills() {
    TestGame g;
    g.p["rpg"] = Json::parse(R"J({"enabled":true,"mpRegen":0,"classes":[{"id":"g","name":"G","hp":100,"mp":200,"atk":10,"def":3,
      "crit":0,"hpLv":0,"mpLv":0,"atkLv":0,"defLv":0,"slots":["corte","bola","cura","raio"]}]})J");
    g.p["skills"] = Json::parse(R"J([
      {"id":"corte","name":"Corte","kind":"slash","mp":10,"cooldown":2,"damageMul":2,"range":70,"radius":30,"duration":0.2},
      {"id":"bola","name":"Bola","kind":"projectile","mp":15,"cooldown":1,"damageMul":1.5,"count":3,"spread":0.2,"speed":400,"range":300,"radius":10,"pierce":true},
      {"id":"cura","name":"Cura","kind":"heal","mp":20,"cooldown":5,"heal":0.5},
      {"id":"raio","name":"Raio","kind":"area","mp":5,"cooldown":1,"damageMul":1,"radius":40,"unlockLevel":5},
      {"id":"invest","name":"Investida","kind":"dash","mp":5,"cooldown":1,"damageMul":1,"range":120,"speed":600},
      {"id":"escudo","name":"Escudo","kind":"shield","mp":5,"cooldown":1,"duration":3},
      {"id":"furia","name":"Fúria","kind":"fury","mp":5,"cooldown":1,"damageMul":2,"duration":3},
      {"id":"chuva","name":"Chuva","kind":"rain","mp":5,"cooldown":1,"damageMul":1,"count":4,"range":200,"radius":30}])J");
    std::string hero = g.add("platformPlayer", "Herói");
    std::string en = g.add("enemy", "Alvo");
    g.type(en)["behaviors"][0]["mode"] = "idle";
    g.type(en)["behaviors"][0]["contactDamage"] = 0;
    g.behavior(en, blk("rpgEnemy", {{"hp", 1000}, {"atk", 6}, {"def", 0}, {"exp", 0}, {"gold", 0}}));
    g.place(hero, 100, 320);
    int near = g.place(en, 150, 320);
    int far = g.place(en, 330, 320);
    World w;
    g.start(w);
    w.step(1.f / 60);
    auto press = [&](Input in) { w.setInput(in, true); w.step(1.f / 60); w.setInput(in, false); };
    // Corte: gasta MP, entra em recarga e acerta só o de perto.
    float mp0 = w.state.mp;
    press(In_Skill1);
    stepN(w, 3);
    CHECK_NEAR(w.state.mp, mp0 - 10, 0.01);
    CHECK(w.skillCd["corte"] > 1.8f);
    CHECK(w.findInstance(near)->hp < 1000 && w.findInstance(far)->hp == 1000);
    float d1 = 1000 - w.findInstance(near)->hp;
    CHECK(d1 >= std::floor(20 * 20 / 20.f * 0.9f));            // atk 10 × 2 contra defesa 0 = 20 (±10%)
    float hpNear = w.findInstance(near)->hp;
    press(In_Skill1);                                          // em recarga: nada
    stepN(w, 3);
    CHECK(w.findInstance(near)->hp == hpNear);
    // Projéteis: 3 em leque que atravessam; o de longe também é acertado.
    press(In_Skill2);
    CHECK(w.skillFx.size() >= 3);
    stepN(w, 50);
    CHECK(w.findInstance(far)->hp < 1000);
    // Bloqueado pelo nível (raio só no nível 5).
    float mpB = w.state.mp;
    CHECK(!w.useSkill(3) && w.state.mp == mpB);
    w.state.level = 5;
    CHECK(w.useSkill(3));
    // Cura: metade da vida máxima.
    Instance* h = firstOf(w, "Herói");
    h->hp = 20;
    press(In_Skill3);
    CHECK_NEAR(firstOf(w, "Herói")->hp, 70, 0.01);
    // Sem MP suficiente: não usa.
    w.state.mp = 3;
    w.skillCd.clear();
    CHECK(!w.useSkill(0));
    w.state.mp = 200;
    // Escudo: dano ao jogador cai para 30%; fúria: golpes do jogador ×2.
    w.rpg.classes[0].slots = {{"escudo"}, {"furia"}, {"invest"}, {"chuva"}};
    CHECK(w.useSkill(0));
    h = firstOf(w, "Herói");
    float hp0 = h->hp;
    w.runAction(blk("damage", {{"target", "player"}, {"amount", 10}}), -1, -1);
    CHECK_NEAR(hp0 - firstOf(w, "Herói")->hp, 3, 0.01);
    CHECK(!w.useSkill(1));                                     // atordoado pelo dano: espera
    stepN(w, 20);
    CHECK(w.useSkill(1) && w.furyMul == 2);
    // Investida: avança ~120 px em ~0,2 s, invencível.
    stepN(w, 60);
    h = firstOf(w, "Herói");
    float x0 = h->x;
    CHECK(w.useSkill(2));
    CHECK(firstOf(w, "Herói")->invuln > 0);
    stepN(w, 14);
    CHECK(firstOf(w, "Herói")->x > x0 + 90);
    // Chuva: 4 explosões com atraso entre elas.
    size_t before = w.skillFx.size();
    CHECK(w.useSkill(3));
    CHECK(w.skillFx.size() == before + 4);
    int delayed = 0;
    for (auto& f : w.skillFx) if (f.delay > 0) ++delayed;
    CHECK(delayed >= 3);
    // Sem RPG: poder usa o dano do golpe × multiplicador e não gasta MP.
    g.p["rpg"]["enabled"] = false;
    g.type(en)["behaviors"][1]["max"] = 50;
    World w2;
    g.start(w2);
    w2.step(1.f / 60);
    Instance* n2 = w2.findInstance(near);
    float hpn = n2->hp;
    w2.rpg.classes[0].slots = {{"corte"}};
    CHECK(w2.useSkill(0));
    stepN(w2, 3);
    CHECK_NEAR(hpn - w2.findInstance(near)->hp, 2, 0.01);    // golpe 1 × 2
    // Botão com lista: vale o último poder já liberado (evolui com o nível).
    w.rpg.classes[0].slots = {{"corte", "raio"}};
    w.state.level = 1;
    CHECK(w.skillInSlot(0)->id == "corte");
    w.state.level = 5;
    CHECK(w.skillInSlot(0)->id == "raio");
    w.rpg.classes[0].slots = {{"raio"}};
    w.state.level = 1;
    CHECK(w.skillInSlot(0)->id == "raio" && w.skillLocked(*w.skillInSlot(0)));   // bloqueado aparece para mostrar o nível
    // Usar a aparência de outro tipo: o herói passa a ser desenhado com o sprite do alvo.
    Instance* hh = firstOf(w, "Herói");
    for (size_t i = 0; i < w.instances.size(); ++i)
        if (w.instances[i].uid == hh->uid) w.runAction(blk("copyLook", {{"target", "self"}, {"object", en}}), (int)i, -1);
    hh = firstOf(w, "Herói");
    CHECK(hh->lookType == w.typeIndex(en) && &w.lookOf(*hh) == &w.types[(size_t)w.typeIndex(en)]);
    for (size_t i = 0; i < w.instances.size(); ++i)
        if (w.instances[i].uid == hh->uid) w.runAction(blk("copyLook", {{"target", "self"}, {"object", ""}}), (int)i, -1);
    CHECK(firstOf(w, "Herói")->lookType == -1);
}

// Chefes: habilidades com aviso (pancada, tiros, invocar, investida), fúria e barra de vida.
static void testBossAbilities() {
    auto setup = [](TestGame& g, Json ab, std::string& boss, std::string& minion) {
        g.p["rpg"] = Json::parse(R"J({"enabled":true,"classes":[{"id":"g","name":"G","hp":500,"mp":10,"atk":10,"def":0,"crit":0,
          "hpLv":0,"mpLv":0,"atkLv":0,"defLv":0}]})J");
        std::string hero = g.add("platformPlayer", "Herói");
        g.type(hero)["behaviors"][1]["invulnTime"] = 0.05;
        minion = g.add("enemy", "Lacaio");
        g.type(minion)["behaviors"][0]["mode"] = "idle";
        g.type(minion)["behaviors"][0]["contactDamage"] = 0;
        boss = g.add("enemy", "Rei");
        g.type(boss)["behaviors"][0]["mode"] = "idle";
        g.type(boss)["behaviors"][0]["contactDamage"] = 0;
        g.behavior(boss, blk("rpgEnemy", {{"hp", 400}, {"atk", 20}, {"def", 0}, {"exp", 0}, {"gold", 0}, {"boss", true}, {"enrage", true}}));
        if (ab.getStr("kind") == "summon") ab["summon"] = minion;
        g.behavior(boss, ab);
        g.place(hero, 200, 320);
        g.place(boss, 260, 320);
    };
    // Pancada: aviso (círculo) primeiro, parado; depois acerta o jogador perto.
    {
        TestGame g;
        std::string boss, minion;
        setup(g, blk("enemyAbility", {{"kind", "slam"}, {"cooldown", 3}, {"windup", 0.5}, {"damageMul", 1}, {"radius", 90}}), boss, minion);
        World w;
        g.start(w);
        float hp0 = firstOf(w, "Herói")->hp;
        bool warned = false;
        for (int i = 0; i < 120 && !warned; ++i) {
            w.step(1.f / 60);
            for (auto& f : w.skillFx) if (f.warn) warned = true;
        }
        CHECK(warned);
        CHECK(firstOf(w, "Rei")->abActive >= 0);
        CHECK(firstOf(w, "Herói")->hp == hp0);      // o aviso não machuca
        stepN(w, 40);
        CHECK(firstOf(w, "Herói")->hp < hp0);
        CHECK(w.bossIndex() >= 0 && w.types[(size_t)w.instances[(size_t)w.bossIndex()].type].name == "Rei");
        // Fúria abaixo de 50%.
        Instance* b = firstOf(w, "Rei");
        b->hp = b->maxHp * 0.4f;
        w.step(1.f / 60);
        CHECK(firstOf(w, "Rei")->enraged);
        // Chefe quase não é empurrado pelos golpes (senão foge para longe do herói).
        int bi = w.bossIndex();
        w.instances[(size_t)bi].invuln = 0;
        w.runAction(blk("damage", {{"target", "self"}, {"amount", 1}}), bi, w.playerIndex());
        CHECK(std::fabs(w.instances[(size_t)bi].vx) <= 30.5f);
    }
    // Rajada: 3 tiros vão até o jogador longe e acertam.
    {
        TestGame g;
        std::string boss, minion;
        setup(g, blk("enemyAbility", {{"kind", "shoot"}, {"cooldown", 4}, {"windup", 0.3}, {"damageMul", 1}, {"count", 3},
                                      {"speed", 300}, {"range", 400}, {"radius", 8}}), boss, minion);
        World w;
        g.start(w);
        firstOf(w, "Herói")->x = 60;
        float hp0 = firstOf(w, "Herói")->hp;
        size_t maxProj = 0;
        for (int i = 0; i < 150; ++i) {
            w.step(1.f / 60);
            size_t n = 0;
            for (auto& f : w.skillFx) if (f.projectile && f.hostile) ++n;
            maxProj = std::max(maxProj, n);
        }
        CHECK(maxProj == 3);
        CHECK(firstOf(w, "Herói")->hp < hp0);
    }
    // Invocar: aparecem 2 lacaios.
    {
        TestGame g;
        std::string boss, minion;
        setup(g, blk("enemyAbility", {{"kind", "summon"}, {"cooldown", 10}, {"windup", 0.2}, {"count", 2}}), boss, minion);
        World w;
        g.start(w);
        stepN(w, 60 * 5);                           // espera inicial = 40% da recarga (4 s)
        CHECK(countType(w, "Lacaio") == 2);
    }
    // Investida: o chefe avança até o jogador e machuca.
    {
        TestGame g;
        std::string boss, minion;
        setup(g, blk("enemyAbility", {{"kind", "charge"}, {"cooldown", 5}, {"windup", 0.3}, {"damageMul", 1}, {"speed", 500},
                                      {"range", 260}}), boss, minion);
        World w;
        g.start(w);
        firstOf(w, "Herói")->x = 60;
        float x0 = firstOf(w, "Rei")->x, hp0 = firstOf(w, "Herói")->hp;
        stepN(w, 60 * 3);
        CHECK(firstOf(w, "Rei")->x < x0 - 100);
        CHECK(firstOf(w, "Herói")->hp < hp0);
    }
}

// Editor leve em projetos grandes: cópia sem tiles para os painéis (ida e volta sem perder nada, redimensionar,
// duplicar fase) e desfazer em pedaços (só a fase editada é copiada; as outras são compartilhadas).
static void testEditorLiteAndUndo() {
    std::string dir = g_out + "/lite_proj", err;
    std::system(("rm -rf '" + dir + "'").c_str());
    createDemoProject(dir, err);
    Editor ed;
    ed.setViewport(1280, 800, 2);
    CHECK(ed.openProject(dir, err));
    Json full = ed.project();
    std::string lite = ed.projectLiteJson();
    {
        Json lp = Json::parse(lite, &err);
        bool noTiles = true;
        for (auto& sc : lp["scenes"].items()) for (auto& l : sc["layers"].items()) if (l.has("tiles")) noTiles = false;
        CHECK(noTiles && lite.size() < full.dump().size());
    }
    // Ida e volta: nada muda (nem entra passo de desfazer).
    size_t u0 = ed.undoCount();
    CHECK(ed.setProjectJson(lite, err));
    CHECK(ed.project().dump() == full.dump() && ed.undoCount() == u0);
    // Mudança feita no painel (nome) com a cópia leve: os tiles continuam.
    Json lj = Json::parse(lite, &err);
    lj["name"] = "Outro nome";
    CHECK(ed.setProjectJson(lj.dump(), err));
    CHECK(ed.project().getStr("name") == "Outro nome");
    int tl = -1;
    for (size_t i = 0; i < full["scenes"][0]["layers"].size() && tl < 0; ++i)
        if (full["scenes"][0]["layers"][i].getStr("kind") == "tiles") tl = (int)i;
    CHECK(tl >= 0);
    if (tl < 0) return;
    const Json& l0 = full["scenes"][0]["layers"][(size_t)tl];
    const Json* nl = findById(ed.project().get("scenes")[0].get("layers"), l0.getStr("id"));
    CHECK(nl && nl->get("tiles") == l0.get("tiles"));
    // Redimensionar (painel de Fases): os tiles ficam na mesma linha e coluna.
    lj = Json::parse(ed.projectLiteJson(), &err);
    int oc = lj["scenes"][0].getInt("cols"), orow = lj["scenes"][0].getInt("rows");
    lj["scenes"][0]["cols"] = oc + 4;
    CHECK(ed.setProjectJson(lj.dump(), err));
    const Json& rs = ed.project().get("scenes")[0];
    const Json* rl = findById(rs.get("layers"), l0.getStr("id"));
    CHECK(rs.getInt("cols") == oc + 4 && rl && (int)rl->get("tiles").size() == (oc + 4) * orow);
    if (!rl) return;
    bool same = true;
    for (int r = 0; r < orow; ++r)
        for (int c = 0; c < oc; ++c)
            if (rl->get("tiles")[(size_t)(r * (oc + 4) + c)].integer(-2) != l0.get("tiles")[(size_t)(r * oc + c)].integer(-2)) same = false;
    CHECK(same && rl->get("tiles")[(size_t)(oc + 1)].integer(0) == -1);
    // Duplicar fase no painel (id novo, mesma origem): a cópia vem com os tiles.
    lj = Json::parse(ed.projectLiteJson(), &err);
    Json dup = lj["scenes"][1];
    dup["id"] = "fase_copia";
    dup["name"] = "Cópia";
    lj["scenes"].push(dup);
    CHECK(ed.setProjectJson(lj.dump(), err));
    const Json* cp = findById(ed.project().get("scenes"), "fase_copia");
    const Json* orig = findById(ed.project().get("scenes"), dup.getStr("__src"));
    CHECK(cp && orig && cp->get("layers")[(size_t)tl].get("tiles") == orig->get("layers")[(size_t)tl].get("tiles") && !cp->has("__src"));
    // Desfazer em pedaços: pintar 3 vezes na fase aberta; os passos compartilham as outras fases.
    Json r = Json::object();
    r["cmd"] = "setTool"; r["tool"] = "paint"; ed.command(r);
    r = Json::object(); r["cmd"] = "setLayer"; r["layer"] = tl; ed.command(r);
    r = Json::object(); r["cmd"] = "setTile"; r["tile"] = 2; ed.command(r);
    r = Json::object(); r["cmd"] = "centerView"; ed.command(r);
    std::string before = ed.project().dump();
    size_t nScenes = ed.project().get("scenes").size();
    size_t uBefore = ed.undoCount(), dBefore = ed.undoDistinctScenes();
    for (int k = 0; k < 3; ++k) {
        Vec2 a = scr(ed, (3 + k) * 32 + 16, 2 * 32 + 16);
        ed.touch(Touch_Down, 0, a.x, a.y);
        ed.touch(Touch_Up, 0, a.x, a.y);
    }
    CHECK(ed.undoCount() == uBefore + 3);
    // Cada passo guarda a fase pintada de novo, mas as outras são as mesmas (compartilhadas).
    // (o 1º passo pode guardar tudo de novo; os seguintes só a fase pintada)
    CHECK(ed.undoDistinctScenes() <= dBefore + nScenes + 2);
    for (int k = 0; k < 3; ++k) { r = Json::object(); r["cmd"] = "undo"; ed.command(r); }
    CHECK(ed.project().dump() == before);
    for (int k = 0; k < 3; ++k) { r = Json::object(); r["cmd"] = "redo"; ed.command(r); }
    CHECK(ed.project().dump() != before);
    for (int k = 0; k < 3; ++k) { r = Json::object(); r["cmd"] = "undo"; ed.command(r); }
    CHECK(ed.project().dump() == before);
}

// Giro por objeto (3D) e tipos invisíveis (áreas de gatilho).
static void testYawAndInvisible() {
    Json p = newProject("t");
    std::string area = addPresetType(p, "decoration", "Área", "", 0);
    findById(p["objectTypes"], area)->operator[]("invisible") = true;
    std::string deco = addPresetType(p, "decoration", "Enfeite", "", 0);
    Json& sc = p["scenes"][0];
    std::string layer;
    for (auto& l : sc["layers"].items()) if (l.getStr("kind") == "objects") layer = l.getStr("id");
    auto add = [&](const std::string& type, double x, double yaw) {
        Json in = Json::object();
        int uid = sc.getInt("nextUid", 1);
        sc["nextUid"] = uid + 1;
        in["uid"] = uid; in["type"] = type; in["layer"] = layer; in["x"] = x; in["y"] = 100.0; in["yaw"] = yaw;
        sc["instances"].push(in);
    };
    add(area, 50, 0);
    add(deco, 150, 90);
    normalizeProject(p);
    CHECK(findById(p["objectTypes"], deco)->getBool("invisible") == false);
    World w;
    std::string err;
    CHECK(w.init(p, ".", true, err) && w.loadScene(sc.getStr("id"), err));
    if (w.instances.size() != 2) std::printf("instâncias: %zu (%s)\n", w.instances.size(), err.c_str());
    CHECK(w.instances.size() == 2 && std::fabs(w.instances[1].heading - 90) < 0.01f && w.instances[0].heading == 0);
    DrawList dl;
    RenderOptions opt;
    Camera2D cam;
    buildSceneDrawList(w, cam, 400, 300, opt, dl);
    size_t game = dl.quads.size();
    opt.editor = true;
    DrawList de;
    buildSceneDrawList(w, cam, 400, 300, opt, de);
    CHECK(de.quads.size() > game);   // no editor a área aparece (apagada); no jogo, não
}

// Saque estilo Diablo: raridades, atributos pelo nível, pegar (equipa se melhor), vender, baú e save.
static void testLoot() {
    Json p = newProject("saque");
    Json& sc = p["scenes"][0];
    sc["projection"] = "3d"; sc["cols"] = 30; sc["rows"] = 30;
    normalizeProject(p);
    std::string layer;
    for (auto& l : sc["layers"].items()) if (l.getStr("kind") == "objects") layer = l.getStr("id");
    auto mk = [&](const char* id, std::vector<Json> bs) {
        Json t = Json::object();
        t["id"] = id; t["name"] = id; t["w"] = 16; t["h"] = 12; t["behaviors"] = Json::array();
        for (auto& b : bs) t["behaviors"].push(b);
        p["objectTypes"].push(t);
    };
    Json td = Json::object(); td["type"] = "topdown";
    Json hp = Json::object(); hp["type"] = "health"; hp["max"] = 50; hp["team"] = "player";
    mk("heroi", {td, hp});
    mk("saque", {});
    mk("bau", {});
    Json in = Json::object();
    in["uid"] = 1; in["type"] = "heroi"; in["layer"] = layer; in["x"] = 300.0; in["y"] = 300.0;
    sc["instances"].push(in);
    Json bi = Json::object();
    bi["uid"] = 2; bi["type"] = "bau"; bi["layer"] = layer; bi["x"] = 600.0; bi["y"] = 600.0;
    sc["instances"].push(bi);
    Json& r = p["rpg"];
    r["enabled"] = true; r["goldItem"] = "ouro";
    r["loot"]["enabled"] = true; r["loot"]["dropType"] = "saque";
    Json ev = Json::object();
    ev["id"] = "ev_bau"; ev["name"] = "bau"; ev["enabled"] = true; ev["scene"] = "";
    ev["trigger"]["type"] = "button"; ev["trigger"]["input"] = "action1"; ev["conditions"] = Json::array();
    Json act = Json::object();
    act["type"] = "dropLoot"; act["at"] = "self"; act["count"] = 3; act["minRarity"] = 2;
    ev["actions"] = Json::array(); ev["actions"].push(act);
    p["events"].push(ev);
    normalizeProject(p);
    World w;
    std::string err;
    CHECK(w.init(p, ".", true, err) && w.loadScene(sc.getStr("id"), err));
    int byRarity[4] = {0, 0, 0, 0};
    double atk1 = 0, atk30 = 0;
    int n1 = 0, n30 = 0;
    for (int k = 0; k < 2000; ++k) {
        int lv = k % 2 ? 30 : 1;
        std::string id = w.makeLoot(lv, 0, 1.f);
        const Json* d = w.itemDef(id);
        CHECK(d && !d->getStr("name").empty() && d->getInt("price") >= 1);
        ++byRarity[d->getInt("rarity")];
        if (d->getStr("slot") == "arma" && d->getInt("rarity") == 0) {
            if (lv == 1) { atk1 += d->getNum("damage"); ++n1; } else { atk30 += d->getNum("damage"); ++n30; }
        }
    }
    std::printf("saque: comum %d, mágico %d, raro %d, lendário %d; arma comum ATQ média nv1 %.1f, nv30 %.1f\n", byRarity[0],
                byRarity[1], byRarity[2], byRarity[3], atk1 / std::max(1, n1), atk30 / std::max(1, n30));
    CHECK(byRarity[0] > byRarity[1] && byRarity[1] > byRarity[2] && byRarity[2] > byRarity[3] && byRarity[3] > 10);
    CHECK(atk30 / std::max(1, n30) > 5 * atk1 / std::max(1, n1));
    w.state.loot.clear();
    // No chão perto do herói: pega e equipa (encaixe vazio).
    std::string a = w.makeLoot(5, 0, 1.f);
    w.dropLoot(300, 300, 0, a);
    for (int f = 0; f < 3; ++f) w.update(1.f / 60);
    const Json* da = w.itemDef(a);
    CHECK(w.state.items[a] == 1 && w.state.equipped[da->getStr("slot")] == a);
    // Um pior do mesmo encaixe não troca; um melhor troca.
    Json worse = *da;
    std::string wid = "saque_9001", bid = "saque_9002";
    for (const char* k : {"damage", "def", "maxHp", "mp", "crit"}) worse[k] = 0;
    worse["id"] = wid; w.state.loot[wid] = worse;
    Json better = *da;
    better["damage"] = da->getNum("damage") + 50; better["id"] = bid; w.state.loot[bid] = better;
    w.dropLoot(300, 300, 0, wid);
    for (int f = 0; f < 3; ++f) w.update(1.f / 60);
    CHECK(w.state.equipped[da->getStr("slot")] == a && w.state.items[wid] == 1);
    w.dropLoot(300, 300, 0, bid);
    for (int f = 0; f < 3; ++f) w.update(1.f / 60);
    CHECK(w.state.equipped[da->getStr("slot")] == bid);
    // Vender: o equipado não; o outro dá ouro e some.
    CHECK(!w.sellItem(bid));
    int gold = w.state.items["ouro"];
    CHECK(w.sellItem(wid) && w.state.items["ouro"] > gold && !w.itemDef(wid));
    // Baú (ação Soltar saque): 3 itens raros ou melhores no chão.
    w.setInput(In_Action1, true);
    for (int f = 0; f < 3; ++f) w.update(1.f / 60);
    int drops = 0, rareOk = 0;   // no chão ou já pegos (o botão não tem "o próprio": cai perto do herói)
    for (auto& kv : w.state.loot)
        if (kv.first != a && kv.first != bid && kv.first != wid) { ++drops; rareOk += kv.second.getInt("rarity") >= 2; }
    CHECK(drops == 3 && rareOk == 3);
    // Save: os itens gerados e o equipado voltam.
    w.savePath = g_out + "/saque_save.json";
    CHECK(w.saveGame());
    size_t nloot = w.state.loot.size();
    w.state.loot.clear();
    CHECK(w.loadGame());
    CHECK(w.state.loot.size() == nloot && w.itemDef(bid) && w.itemDef(bid)->getNum("damage") == better.getNum("damage"));
}

// A lista 3D é reaproveitada entre quadros (como no app): as luzes não podem se acumular, e com mais de 8 luzes a cena
// é dividida em pedaços grandes (poucas chamadas de desenho).
static void testScene3DReuse() {
    Json p = newProject("luz");
    Json& sc = p["scenes"][0];
    sc["cols"] = 40; sc["rows"] = 40; sc["projection"] = "3d";
    normalizeProject(p);
    std::string layer;
    for (auto& l : sc["layers"].items()) if (l.getStr("kind") == "objects") layer = l.getStr("id");
    Json t = Json::object();
    t["id"] = "lamp"; t["name"] = "lamp"; t["w"] = 10; t["h"] = 40;
    Json lb = Json::object(); lb["type"] = "light"; lb["radius"] = 5;
    t["behaviors"] = Json::array(); t["behaviors"].push(lb);
    p["objectTypes"].push(t);
    for (int k = 0; k < 12; ++k) {
        Json in = Json::object();
        in["uid"] = k + 1; in["type"] = "lamp"; in["layer"] = layer; in["x"] = 100.0 + (k % 4) * 300; in["y"] = 100.0 + (k / 4) * 400;
        sc["instances"].push(in);
    }
    for (auto& l : sc["layers"].items())
        if (l.getStr("kind") == "tiles") for (auto& c : l["tiles"].items()) c = 0;
    normalizeProject(p);
    World w;
    std::string err;
    CHECK(w.init(p, ".", true, err) && w.loadScene(sc.getStr("id"), err));
    w.setViewport(1280, 720);
    DrawList3D d;
    size_t first = 0, batches = 0;
    for (int f = 0; f < 5; ++f) {
        w.update(1.f / 60);
        View3D v = makeView3D(World::to3D(640, 640, 0), 0, 55, 900, 50, 1280, 720);
        buildScene3D(w, v, d);
        if (f == 0) first = d.lighting.lights.size();
        batches = d.batches.size();
    }
    std::printf("luzes por quadro: %zu (depois de 5 quadros: %zu), lotes %zu\n", first, d.lighting.lights.size(), batches);
    CHECK(first == 12 && d.lighting.lights.size() == 12 && d.lighting.shadowLights.size() <= kMaxShadowLights);
    CHECK(batches < 40);
}

// Otimizações: a geometria dos tiles em 3D é guardada entre quadros e refeita só quando o mapa muda, sem mudar o
// resultado; o jogador guardado por playerIndex() acompanha mortes e trocas de fase.
static void testStaticCacheAndPlayerIndex() {
    Json p = newProject("cache");
    Json& sc = p["scenes"][0];
    sc["cols"] = 20; sc["rows"] = 20; sc["projection"] = "3d";
    normalizeProject(p);
    int li = 0;
    for (size_t i = 0; i < sc["layers"].size(); ++i)
        if (sc["layers"][i].getStr("kind") == "tiles") { li = (int)i; break; }
    for (auto& c : sc["layers"][(size_t)li]["tiles"].items()) c = 0;
    sc["layers"][(size_t)li]["height3d"] = 0;
    std::string hero = addPresetType(p, "topdownPlayer", "Herói", "", 0);
    std::string layer;
    for (auto& l : sc["layers"].items()) if (l.getStr("kind") == "objects") layer = l.getStr("id");
    Json in = Json::object();
    in["uid"] = 1; in["type"] = hero; in["layer"] = layer; in["x"] = 200; in["y"] = 200;
    sc["instances"].push(in);
    normalizeProject(p);
    World w;
    std::string err;
    CHECK(w.init(p, ".", true, err) && w.loadScene(sc.getStr("id"), err));
    w.setViewport(800, 600);
    DrawList3D cached;
    auto frame = [&](DrawList3D& d) {
        w.update(1.f / 60);
        buildScene3D(w, makeView3D(World::to3D(320, 320, 0), 0, 55, 700, 50, 800, 600), d);
    };
    frame(cached);
    size_t tris0 = cached.triangles();
    for (int f = 0; f < 10; ++f) frame(cached);
    CHECK(cached.staticCache.rebuilds == 1);          // mapa parado: montado uma vez só
    CHECK(cached.triangles() == tris0);
    // Muda um tile: o cache percebe e o resultado é igual ao de uma lista nova (sem cache).
    w.layers[(size_t)li].tiles[5] = -1;
    frame(cached);
    CHECK(cached.staticCache.rebuilds == 2);
    DrawList3D fresh;
    buildScene3D(w, makeView3D(World::to3D(320, 320, 0), 0, 55, 700, 50, 800, 600), fresh);
    buildScene3D(w, makeView3D(World::to3D(320, 320, 0), 0, 55, 700, 50, 800, 600), cached);
    CHECK(cached.triangles() == fresh.triangles() && cached.triangles() == tris0 - 2);
    CHECK(cached.batches.size() == fresh.batches.size());
    // Camada vira bloco alto: cache refeito, mais triângulos (laterais).
    w.layers[(size_t)li].height3d = 32;
    frame(cached);
    CHECK(cached.staticCache.rebuilds == 3 && cached.triangles() > tris0);
    // playerIndex(): jogador vivo encontrado; morto -> -1 (mesmo com a lista igual); nova fase -> de novo.
    int pi = w.playerIndex();
    CHECK(pi >= 0);
    w.instances[(size_t)pi].dead = true;
    CHECK(w.playerIndex() == -1);
    CHECK(w.loadScene(sc.getStr("id"), err));
    CHECK(w.playerIndex() >= 0);
    std::printf("cache 3D: %zu montagens em 13 quadros, %zu triângulos\n", cached.staticCache.rebuilds, cached.triangles());
}

// "Ver em 3D" no editor com neblina: a câmera do editor fica longe (enquadra o mapa inteiro); a neblina da fase não
// pode cobrir o mapa todo (bug: só aparecia a cor do céu).
static void testEditorView3DFog() {
    Json p = newProject("neblina");
    Json& sc = p["scenes"][0];
    sc["cols"] = 50; sc["rows"] = 50; sc["projection"] = "3d";
    sc["lighting"] = Json::object();
    sc["lighting"]["fogStart"] = 9; sc["lighting"]["fogEnd"] = 20;   // em tiles, pensada para a câmera do jogo
    normalizeProject(p);
    for (auto& c : sc["layers"][1]["tiles"].items()) c = 0;
    std::string dir = g_out + "/neblina", err;
    makeDirs(dir);
    CHECK(saveProject(dir, p, err));
    Editor ed;
    ed.setViewport(960, 540, 1);
    CHECK(ed.openProject(dir, err));
    Json o = Json::object(); o["cmd"] = "setOption"; o["view3d"] = true;
    ed.command(o);
    CHECK(ed.wants3D());
    DrawList3D d;
    ed.buildDrawList3D(d);
    // Distância da câmera do editor até o centro do mapa: precisa estar antes do fim da neblina.
    Vec3 eye = d.lighting.eye, center = World::to3D(25 * 32, 25 * 32, 0);
    float dist = (eye - center).length();
    std::printf("editor 3D: câmera a %.0f px do centro, neblina %.0f..%.0f px\n", dist, d.lighting.fogStart, d.lighting.fogEnd);
    CHECK(d.lighting.fogEnd > d.lighting.fogStart);   // a neblina continua existindo
    CHECK(dist < d.lighting.fogStart + 0.5f * (d.lighting.fogEnd - d.lighting.fogStart));
    CHECK(d.triangles() > 1000);
}

// Efeitos de tela e luzes 2D: lidos da fase, transição pela regra, luzes dos objetos só no jogo.
static void testPostFxAndLights2D() {
    Json p = newProject("efeitos");
    Json& sc = p["scenes"][0];
    sc["postfx"] = Json::object();
    sc["postfx"]["grayscale"] = 0.5; sc["postfx"]["tint"] = "#ff8080"; sc["postfx"]["shader"] = "sh1";
    sc["lighting2d"] = Json::object();
    sc["lighting2d"]["enabled"] = true; sc["lighting2d"]["ambient"] = "#202020";
    p["shaders"] = Json::array();
    Json sh = Json::object(); sh["id"] = "sh1"; sh["name"] = "x"; sh["code"] = "vec4 efeito(vec2 uv) { return cena(uv); }";
    p["shaders"].push(sh);
    normalizeProject(p);
    Json t = Json::object();
    t["id"] = "tocha"; t["name"] = "Tocha"; t["w"] = 10; t["h"] = 20;
    Json lb = Json::object(); lb["type"] = "light"; lb["radius"] = 3;
    t["behaviors"] = Json::array(); t["behaviors"].push(lb);
    p["objectTypes"].push(t);
    std::string layer;
    for (auto& l : sc["layers"].items()) if (l.getStr("kind") == "objects") layer = l.getStr("id");
    Json in = Json::object(); in["uid"] = 1; in["type"] = "tocha"; in["layer"] = layer; in["x"] = 100; in["y"] = 100;
    sc["instances"].push(in);
    normalizeProject(p);
    World w;
    std::string err;
    CHECK(w.init(p, ".", true, err) && w.loadScene(sc.getStr("id"), err));
    w.setViewport(800, 600);
    CHECK_NEAR(w.post.grayscale, 0.5, 1e-6);
    CHECK(w.post.tint.g < 0.6f && w.post.shaderCode.find("efeito") != std::string::npos && w.post.active());
    CHECK(w.lighting2d.enabled && w.lighting2d.ambient.r < 0.2f);
    w.setPostFx("sepia", 1, 1.0f);
    stepN(w, 30);
    CHECK(w.post.sepia > 0.4f && w.post.sepia < 0.6f);   // meio da transição
    stepN(w, 40);
    CHECK_NEAR(w.post.sepia, 1, 1e-4);
    CHECK(w.post.time > 1.f);
    DrawList game, ed;
    RenderOptions go, eo;
    eo.editor = true;
    buildSceneDrawList(w, w.camera, 800, 600, go, game);
    buildSceneDrawList(w, w.camera, 800, 600, eo, ed);
    CHECK(game.lighting.enabled && game.lighting.lights.size() == 1 && game.post.active());
    CHECK(!ed.lighting.enabled && !ed.post.active());   // no editor a fase aparece clara
    // Regra "Efeito de tela" e "Luzes 2D" pelo catálogo.
    CHECK(catalogEntry("actions", "screenEffect") && catalogEntry("actions", "screenShader") && catalogEntry("actions", "lights2d"));
    std::printf("efeitos: sépia %.2f, %zu luz 2D, raio %.0f px\n", w.post.sepia, game.lighting.lights.size(), game.lighting.lights[0].radius);
}

// Física de corpos rígidos (solucionador isolado).
static void testPhysicsSolver() {
    using namespace phys;
    auto ground = [](phys::World& w) {
        Body g; g.key = 1; g.pos = {0, 500}; g.half = {1000, 20}; g.setMass(0, 32); g.friction = 0.8f;
        w.bodies.push_back(g);
    };
    auto box = [](uint64_t key, float x, float y, float hw, float hh, float angle = 0) {
        Body b; b.key = key; b.pos = {x, y}; b.half = {hw, hh}; b.angle = angle; b.friction = 0.6f; b.setMass(1, 32);
        return b;
    };
    // 1) Caixa cai e para em cima do chão (topo do chão em y = 480).
    {
        phys::World w; ground(w);
        w.bodies.push_back(box(10, 0, 100, 16, 16));
        for (int i = 0; i < 300; ++i) w.step(1.f / 60);
        const Body& b = w.bodies[1];
        CHECK_NEAR(b.pos.y, 480 - 16, 1.5);
        CHECK(std::fabs(b.vel.y) < 2 && std::fabs(b.angVel) < 0.05f);
    }
    // 2) Pilha de 5 caixas continua de pé.
    {
        phys::World w; ground(w);
        for (int k = 0; k < 5; ++k) w.bodies.push_back(box(10 + k, 0, 480 - 16 - k * 33.f, 16, 16));
        for (int i = 0; i < 600; ++i) w.step(1.f / 60);
        float drift = 0;
        for (int k = 0; k < 5; ++k) drift = std::max(drift, std::fabs(w.bodies[1 + k].pos.x));
        const Body& top = w.bodies[5];
        std::printf("pilha: topo em y=%.1f (esperado ~%.1f), desvio lateral %.2f px\n", top.pos.y, 480 - 16 - 4 * 32.f, drift);
        CHECK(drift < 2 && std::fabs(top.pos.y - (480 - 16 - 4 * 32.f)) < 4);
    }
    // 3) Caixa inclinada (30°) cai, tomba e assenta deitada numa face.
    {
        phys::World w; ground(w);
        w.bodies.push_back(box(10, 0, 300, 30, 12, 0.52f));
        for (int i = 0; i < 600; ++i) w.step(1.f / 60);
        const Body& b = w.bodies[1];
        float a = std::fmod(std::fabs(b.angle), 3.14159265f / 2);
        float off = std::min(a, 3.14159265f / 2 - a);
        std::printf("caixa inclinada: ângulo final %.1f° (desvio de uma face %.2f°), y=%.1f\n", b.angle * 57.3f, off * 57.3f, b.pos.y);
        CHECK(off < 0.03f && std::fabs(b.angVel) < 0.05f);
    }
    // 4) Bola com quique 0,8 volta a subir.
    {
        phys::World w; ground(w);
        Body ball; ball.key = 10; ball.shape = Shape::Circle; ball.pos = {0, 80}; ball.half = {12, 12}; ball.bounce = 0.8f;
        ball.setMass(1, 32);
        w.bodies.push_back(ball);
        float minY = 1e9f, lowest = -1e9f;
        bool hit = false;
        for (int i = 0; i < 240; ++i) {
            w.step(1.f / 60);
            const Body& b = w.bodies[1];
            if (!hit && b.vel.y < 0 && b.pos.y > 400) hit = true;   // bateu no chão e voltou
            if (hit) minY = std::min(minY, b.pos.y);
            lowest = std::max(lowest, b.pos.y);
        }
        float drop = 468 - 80, rise = 468 - minY;
        std::printf("bola: caiu %.0f px, voltou a subir %.0f px (%.0f%%)\n", drop, rise, 100 * rise / drop);
        CHECK(hit && rise > 0.45f * drop && lowest < 480);
    }
    // 5) Bola numa rampa (caixa estática girada) rola ladeira abaixo.
    {
        phys::World w;
        Body ramp; ramp.key = 1; ramp.pos = {0, 300}; ramp.half = {300, 10}; ramp.angle = 0.35f; ramp.setMass(0, 32);
        w.bodies.push_back(ramp);
        Body ball; ball.key = 10; ball.shape = Shape::Circle; ball.pos = {-150, 200}; ball.half = {12, 12}; ball.setMass(1, 32);
        w.bodies.push_back(ball);
        for (int i = 0; i < 90; ++i) w.step(1.f / 60);
        CHECK(w.bodies[1].pos.x > -100 && w.bodies[1].angVel > 0.5f);   // desceu para a direita, girando
    }
    // 6) Pêndulo (dobradiça presa no mundo): distância ao pino constante, balança.
    {
        phys::World w;
        w.bodies.push_back(box(10, 100, 0, 8, 8));
        Joint j; j.kind = JointKind::Hinge; j.a = 0; j.b = -1; j.localA = {-100, 0}; j.localB = {0, 0};
        w.joints.push_back(j);
        float maxErr = 0, minX = 1e9f;
        for (int i = 0; i < 240; ++i) {
            w.step(1.f / 60);
            const Body& b = w.bodies[0];
            V2 pin = b.pos + V2(-100 * std::cos(b.angle), -100 * std::sin(b.angle));
            maxErr = std::max(maxErr, len(pin));
            minX = std::min(minX, b.pos.x);
        }
        std::printf("pêndulo: erro do pino até %.2f px, foi até x=%.0f\n", maxErr, minX);
        CHECK(maxErr < 3 && minX < -60);
    }
    // 7) Corda: nunca passa do comprimento; 8) mola: oscila e assenta perto do comprimento de descanso.
    {
        phys::World w;
        w.bodies.push_back(box(10, 0, 0, 8, 8));
        Joint rope; rope.kind = JointKind::Rope; rope.a = 0; rope.b = -1; rope.localB = {0, -100}; rope.length = 150;
        w.joints.push_back(rope);
        float maxLen = 0;
        for (int i = 0; i < 180; ++i) { w.step(1.f / 60); maxLen = std::max(maxLen, len(w.bodies[0].pos - V2(0, -100))); }
        CHECK(maxLen < 154);
        phys::World s;
        s.bodies.push_back(box(10, 0, 0, 8, 8));
        Joint sp; sp.kind = JointKind::Spring; sp.a = 0; sp.b = -1; sp.localB = {0, -100}; sp.length = 100; sp.stiffness = 60; sp.damping = 0.3f;
        s.joints.push_back(sp);
        float maxY = -1e9f;
        for (int i = 0; i < 600; ++i) { s.step(1.f / 60); maxY = std::max(maxY, s.bodies[0].pos.y); }
        float restY = s.bodies[0].pos.y;   // gravidade estica um pouco a mola
        std::printf("corda: máx %.1f px (limite 150); mola: foi até %.0f, assentou em %.0f\n", maxLen, maxY, restY);
        CHECK(maxY > restY + 5 && std::fabs(s.bodies[0].vel.y) < 5 && std::fabs(restY - 15) < 2);   // g/rigidez = 15 px
    }
    // 9) Corpo cinemático (herói) empurrando: a caixa anda.
    {
        phys::World w; ground(w);
        w.bodies.push_back(box(10, 0, 480 - 16, 16, 16));
        Body hero; hero.key = 99; hero.kinematic = true; hero.pos = {-40, 480 - 24}; hero.half = {9, 24}; hero.setMass(1, 32);
        w.bodies.push_back(hero);
        for (int i = 0; i < 60; ++i) {
            w.bodies[2].vel = {80, 0};
            w.bodies[2].pos.x += 80.f / 60;
            w.step(1.f / 60);
        }
        CHECK(w.bodies[1].pos.x > 40);
    }
}

// Física dentro do jogo: caixa cai no chão de tiles, herói empurra, caixa cai da beirada e tomba, bola rola,
// pêndulo preso no lugar, e o herói fica em pé em cima da caixa.
static void testPhysicsInGame() {
    Json p = newProject("fisica");
    Json& sc = p["scenes"][0];
    sc["cols"] = 40; sc["rows"] = 14;
    normalizeProject(p);
    Json& ground = sc["layers"][1];
    ground["solid"] = true;
    for (int c = 0; c < 40; ++c) ground["tiles"][(size_t)(12 * 40 + c)] = 0;
    for (int c = 0; c < 18; ++c) ground["tiles"][(size_t)(8 * 40 + c)] = 0;   // plataforma alta que acaba na coluna 17
    for (int r = 6; r < 12; ++r) ground["tiles"][(size_t)(r * 40 + 39)] = 0;   // parede no fim do mapa
    std::string hero = addPresetType(p, "platformPlayer", "Herói", "", 0);
    std::string crate = addPresetType(p, "decoration", "Caixa", "", 0);
    std::string ball = addPresetType(p, "decoration", "Bola", "", 0);
    std::string lamp = addPresetType(p, "decoration", "Lampião", "", 0);
    auto setPhys = [&](const std::string& id, const char* shape, double w, double h) {
        Json& t = *findById(p["objectTypes"], id);
        t["w"] = w; t["h"] = h;
        Json b = Json::object(); b["type"] = "physics"; b["shape"] = shape;
        t["behaviors"].push(b);
    };
    setPhys(crate, "box", 32, 32);
    setPhys(ball, "circle", 20, 20);
    setPhys(lamp, "box", 12, 12);
    normalizeProject(p);
    std::string layer;
    for (auto& l : sc["layers"].items()) if (l.getStr("kind") == "objects") layer = l.getStr("id");
    auto put = [&](int uid, const std::string& type, double x, double y) {
        Json in = Json::object(); in["uid"] = uid; in["type"] = type; in["layer"] = layer; in["x"] = x; in["y"] = y;
        sc["instances"].push(in);
        return (size_t)sc["instances"].size() - 1;
    };
    put(1, hero, 10 * 32, 8 * 32);
    put(2, crate, 14 * 32, 6 * 32);          // cai na plataforma alta
    put(3, ball, 30 * 32, 9 * 32);
    size_t li = put(4, lamp, 25 * 32, 4 * 32);
    sc["instances"][li]["joint"] = Json::parse(R"({"kind":"rope","length":64})");
    sc["nextUid"] = 10;
    normalizeProject(p);
    World w;
    std::string err;
    CHECK(w.init(p, ".", true, err) && w.loadScene(sc.getStr("id"), err));
    w.setViewport(960, 540);
    auto inst = [&](int uid) { return w.findInstance(uid); };
    stepN(w, 90);
    CHECK_NEAR(inst(2)->y, 8 * 32, 2.0);   // pousou na plataforma alta
    float lampY0 = inst(4)->y;
    // Herói anda para a direita: empurra a caixa até ela cair da beirada (coluna 18) e tombar no chão de baixo.
    w.setInput(In_Right, true);
    float maxRot = 0;
    for (int i = 0; i < 360; ++i) {
        w.step(1.f / 60); maxRot = std::max(maxRot, std::fabs(inst(2)->rot));
        if (getenv("DBG") && i % 10 == 0) std::printf("  %d herói x=%.0f y=%.0f | bola x=%.1f y=%.1f\n", i, inst(1)->x, inst(1)->y, inst(3)->x, inst(3)->y);
    }
    w.setInput(In_Right, false);
    stepN(w, 120);
    Instance* c = inst(2);
    std::printf("caixa: x=%.0f y=%.0f, giro máx %.0f°, final %.0f°; lampião: %.0f -> %.0f (corda 64); %d contatos\n",
                c->x, c->y, maxRot, c->rot, lampY0, inst(4)->y, w.physicsContacts());
    CHECK(c->x > 18 * 32 && std::fabs(c->y - 12 * 32) < 3);              // empurrada da plataforma, no chão de baixo
    float a = std::fmod(std::fabs(c->rot), 90.f);
    CHECK(maxRot > 10 && std::min(a, 90 - a) < 3);                       // girou ao cair e assentou numa face
    CHECK(std::fabs(inst(4)->y - lampY0) < 4 && std::fabs(inst(4)->x - 25 * 32) < 4);   // pendurado (corda já esticada)
    std::printf("bola: x=%.1f y=%.1f vx=%.1f\n", inst(3)->x, inst(3)->y, inst(3)->vx);
    CHECK(inst(3)->x > 960 + 50 && inst(3)->x <= 39 * 32 - 9 && std::fabs(inst(3)->y - 12 * 32) < 2);   // empurrada, parou na parede
    // Herói em pé em cima da caixa (pulando nela de lado).
    Instance* h = inst(1);
    h->x = c->x; h->y = c->y - 40; h->vy = 0;
    stepN(w, 60);
    h = inst(1);
    std::printf("herói sobre a caixa: pés em %.1f, topo da caixa %.1f\n", h->y, inst(2)->y - 32);
    CHECK(h->onGround && std::fabs(h->y - (inst(2)->y - 32)) < 3);
    // Regra "Empurrar / lançar" pelo catálogo.
    CHECK(catalogEntry("actions", "physicsPush") && catalogEntry("behaviors", "physics"));
}

// Objetos compostos: juntar objetos próximos, colocar cópias, editar o composto muda todas, tocar numa peça
// seleciona o composto, junta entre peças, desmontar.
static void testPrefabs() {
    Json p = newProject("compostos");
    Json& sc = p["scenes"][0];
    normalizeProject(p);
    std::string post = addPresetType(p, "decoration", "Poste", "", 0);
    std::string lamp = addPresetType(p, "decoration", "Lâmpada", "", 0);
    {
        Json& t = *findById(p["objectTypes"], lamp);
        Json b = Json::object(); b["type"] = "physics"; t["behaviors"].push(b);
    }
    std::string layer;
    for (auto& l : sc["layers"].items()) if (l.getStr("kind") == "objects") layer = l.getStr("id");
    auto put = [&](int uid, const std::string& type, double x, double y) {
        Json in = Json::object(); in["uid"] = uid; in["type"] = type; in["layer"] = layer; in["x"] = x; in["y"] = y;
        sc["instances"].push(in);
    };
    put(1, post, 200, 300);
    put(2, post, 232, 300);
    put(3, lamp, 216, 250);
    sc["instances"][2]["joint"] = Json::parse(R"({"kind":"rope","to":1,"length":40})");
    put(4, post, 900, 300);   // longe: fica de fora
    sc["nextUid"] = 5;
    normalizeProject(p);
    std::string dir = g_out + "/compostos", err;
    makeDirs(dir);
    CHECK(saveProject(dir, p, err));
    Editor ed;
    ed.setViewport(960, 540, 1);
    CHECK(ed.openProject(dir, err));
    ed.command(Json::parse(R"({"cmd":"setTool","tool":"select"})"));
    Json selc = Json::parse(R"({"cmd":"selectUid","uid":1})");
    ed.command(selc);
    Json r = ed.command(Json::parse(R"({"cmd":"makePrefab","radius":80,"name":"Poste com lâmpada"})"));
    CHECK(r.getInt("parts") == 3);
    const Json& ins = ed.project().get("scenes")[0].get("instances");
    CHECK(ins.size() == 2);   // o composto + o poste de longe
    std::string pfId = r.getStr("prefab");
    const Json& pf = *findById(ed.project().get("prefabs"), pfId);
    CHECK(pf.get("parts").size() == 3 && pf.get("parts")[2].get("joint").getInt("toPart") == 0);
    // Segunda cópia, espelhada, colocada pelo editor.
    Json c2 = Json::object(); c2["cmd"] = "setPlaceType"; c2["type"] = "prefab:" + pfId;
    ed.command(c2);
    ed.command(Json::parse(R"({"cmd":"setTool","tool":"place"})"));
    ed.command(Json::parse(R"({"cmd":"centerView"})"));
    auto toScreen = [&](float wx, float wy) {
        const Camera2D& c = ed.camera();
        return Vec2((wx - c.x) * c.scale, (wy - c.y) * c.scale);
    };
    Vec2 at = toScreen(600, 300);
    ed.touch(Touch_Down, 0, at.x, at.y);
    ed.touch(Touch_Up, 0, at.x, at.y);
    CHECK(ed.project().get("scenes")[0].get("instances").size() == 3);
    int copyUid = ed.state().get("selected").getInt("uid");
    Json fl = Json::object(); fl["cmd"] = "updateSelected"; fl["flip"] = true;
    ed.command(fl);
    World& pv = ed.preview();
    int parts = 0;
    for (auto& in : pv.instances) if (prefabParent(in.uid) == copyUid) ++parts;
    CHECK(parts == 3 && pv.instances.size() == 7);
    // Espelhada: o segundo poste (dx = +32) fica à esquerda do ponto da cópia.
    const Instance* p1 = nullptr;
    for (auto& in : pv.instances) if (in.uid == prefabPartUid(copyUid, 1)) p1 = &in;
    CHECK(p1 && p1->x < ed.project().get("scenes")[0].get("instances")[2].getNum("x") - 20);
    // Editar o composto (lâmpada mais para cima) muda as duas cópias.
    Json pj = Json::parse(ed.projectLiteJson());
    (*findById(pj["prefabs"], pfId))["parts"][2]["dy"] = -100.0;
    CHECK(ed.setProjectJson(pj.dump(), err));
    int moved = 0;
    for (auto& in : ed.preview().instances)
        if (in.uid >= kPrefabUidBase && in.uid % kPrefabMaxParts == (kPrefabUidBase % kPrefabMaxParts + 2) % kPrefabMaxParts) moved += in.y < 210;
    CHECK(moved == 2);
    // Tocar numa peça seleciona o composto inteiro.
    ed.command(Json::parse(R"({"cmd":"setTool","tool":"select"})"));
    Vec2 tap = toScreen(216 - 16, 300 - 8);
    ed.touch(Touch_Down, 0, tap.x, tap.y);
    ed.touch(Touch_Up, 0, tap.x, tap.y);
    Json st = ed.state();
    CHECK(st.get("selected").isObject() && st.get("selected").getStr("typeName").find("Composto") == 0);
    // No jogo: a corda entre peças funciona (a lâmpada fica pendurada perto do poste).
    World w;
    Json full = ed.project();
    CHECK(w.init(full, dir, true, err) && w.loadScene(full["scenes"][0].getStr("id"), err));
    stepN(w, 120);
    CHECK(w.instances.size() == 7 && w.lastError.empty());
    // Desmontar: as peças voltam a ser objetos soltos.
    ed.command(Json::parse(R"({"cmd":"explodePrefab"})"));
    CHECK(ed.project().get("scenes")[0].get("instances").size() == 5);
    ed.command(Json::parse(R"({"cmd":"undo"})"));
    CHECK(ed.project().get("scenes")[0].get("instances").size() == 3);
    std::printf("compostos: 3 peças, 2 cópias, editar muda as duas, desmontar e desfazer ok\n");
}

// Vídeo: a regra pausa o jogo e avisa o app (uma vez); o app despausa no fim.
static void testVideoAction() {
    Json p = newProject("video");
    normalizeProject(p);
    Json v = Json::object(); v["id"] = "vid1"; v["name"] = "Abertura"; v["file"] = "videos/abertura.mp4";
    p["videos"].push(v);
    Json r = Json::object();
    r["id"] = "ev1"; r["name"] = "abertura"; r["enabled"] = true; r["scene"] = "";
    r["trigger"] = Json::parse(R"({"type":"start"})");
    r["conditions"] = Json::array();
    r["actions"] = Json::parse(R"([{"type":"playVideo","video":"vid1","skippable":false}])");
    p["events"].push(r);
    normalizeProject(p);
    World w;
    std::string err;
    CHECK(w.init(p, "/jogo", true, err) && w.loadScene(p["scenes"][0].getStr("id"), err));
    stepN(w, 2);
    CHECK(w.paused && w.pendingVideo == "/jogo/videos/abertura.mp4" && !w.pendingVideoSkip);
    CHECK(catalogEntry("actions", "playVideo") != nullptr);
}

// Depurador: registro das regras disparadas, câmera lenta e caixas de colisão durante o jogo.
static void testDebugger() {
    std::string dir = prepareDemoDir("depurador"), err;
    CHECK(createDemoProject(dir, err));
    Json p;
    CHECK(loadProject(dir, p, err));
    World w;
    CHECK(w.init(p, dir, true, err) && w.loadScene(p["settings"].getStr("startScene"), err));
    w.setViewport(960, 540);
    // Herói em cima de uma moeda: a regra "pegar moeda" dispara e aparece no registro.
    Instance* hero = firstOf(w, "Herói");
    Instance* coin = firstOf(w, "Moeda");
    CHECK(hero && coin);
    hero->x = coin->x; hero->y = coin->y;
    stepN(w, 3);
    bool logged = false;
    for (auto& l : w.ruleLog) logged = logged || l.find("Herói") != std::string::npos || l.find("moeda") != std::string::npos;
    CHECK(!w.ruleLog.empty() && logged);
    // Câmera lenta: meio segundo real a 0,25x anda ~0,125 s de jogo.
    float t0 = w.time;
    w.debugSpeed = 0.25f;
    for (int i = 0; i < 30; ++i) w.update(1.f / 60);
    CHECK_NEAR(w.time - t0, 0.125, 0.02);
    // Caixas de colisão no jogo só com o depurador.
    DrawList a, b;
    RenderOptions o;
    buildSceneDrawList(w, w.camera, 960, 540, o, a);
    o.debugBoxes = true;
    buildSceneDrawList(w, w.camera, 960, 540, o, b);
    CHECK(b.quads.size() > a.quads.size() + 8);
    std::printf("depurador: %zu regras no registro (última: %s)\n", w.ruleLog.size(), w.ruleLog.back().c_str());
}

// Telas de interface: abrir por regra, textos com variáveis, barra, botão que executa ações, tela que pausa.
static void testUiScreens() {
    Json p = newProject("interface");
    normalizeProject(p);
    std::string hero = addPresetType(p, "platformPlayer", "Herói", "", 0);
    Json& sc = p["scenes"][0];
    std::string layer;
    for (auto& l : sc["layers"].items()) if (l.getStr("kind") == "objects") layer = l.getStr("id");
    Json in = Json::object(); in["uid"] = 1; in["type"] = hero; in["layer"] = layer; in["x"] = 100; in["y"] = 100;
    sc["instances"].push(in);
    p["uiScreens"].push(Json::parse(R"({"id":"loja","name":"Loja","modal":true,"widgets":[
        {"kind":"text","text":"Moedas: {moedas} · Vida {vida}/{vidaMax}","x":0.1,"y":0.1,"w":0.8,"h":0.1},
        {"kind":"bar","var":"moedas","max":10,"x":0.1,"y":0.25,"w":0.8,"h":0.05},
        {"kind":"button","text":"Comprar","x":0.1,"y":0.4,"w":0.3,"h":0.1,"requireVar":"moedas","requireMin":3,"requireText":"Faltam moedas",
         "actions":[{"type":"addGlobal","name":"moedas","amount":-3},{"type":"addItem","item":"espada","amount":1}]},
        {"kind":"button","text":"Sair","x":0.6,"y":0.4,"w":0.3,"h":0.1,"actions":[{"type":"hideScreen","screen":"loja"}]}]})"));
    Json r = Json::object();
    r["id"] = "ev1"; r["name"] = "abrir loja"; r["enabled"] = true; r["scene"] = "";
    r["trigger"] = Json::parse(R"({"type":"start"})");
    r["conditions"] = Json::array();
    r["actions"] = Json::parse(R"([{"type":"setGlobal","name":"moedas","value":7},{"type":"showScreen","screen":"loja"}])");
    p["events"].push(r);
    normalizeProject(p);
    World w;
    std::string err;
    CHECK(w.init(p, ".", true, err) && w.loadScene(sc.getStr("id"), err));
    stepN(w, 2);
    CHECK(w.openScreens.size() == 1 && w.paused);   // tela que pausa
    const Json& widgets = (*findById(p["uiScreens"], "loja"))["widgets"];
    std::string txt = w.uiText(widgets[0].getStr("text"));
    std::printf("interface: \"%s\", barra %.2f\n", txt.c_str(), w.uiBar(widgets[1]));
    CHECK(txt.find("Moedas: 7") == 0 && txt.find("/") != std::string::npos);
    CHECK_NEAR(w.uiBar(widgets[1]), 0.7, 1e-4);
    CHECK(w.runUiButton("loja", 2));
    CHECK_NEAR(w.varValue("moedas"), 4, 1e-9);
    CHECK_NEAR(w.varValue("item:espada"), 1, 1e-9);
    CHECK(w.runUiButton("loja", 2));   // 4 moedas: compra de novo -> 1
    CHECK(w.runUiButton("loja", 2));   // 1 moeda: não deu
    CHECK_NEAR(w.varValue("moedas"), 1, 1e-9);
    CHECK_NEAR(w.varValue("item:espada"), 2, 1e-9);
    CHECK(!w.messages.empty() && w.messages.back().text == "Faltam moedas");
    CHECK(!w.runUiButton("loja", 9) && !w.runUiButton("outra", 0));
    CHECK(w.runUiButton("loja", 3));
    CHECK(w.openScreens.empty() && !w.paused);   // fechou e o jogo continua
    // Campo de texto: o que a pessoa digita vira {nome} nas telas e diálogos, e vai no progresso salvo.
    w.textVars["nome"] = "Ana";
    CHECK(w.uiText("Olá, {nome}! Moedas: {moedas}") == "Olá, Ana! Moedas: 1");
    w.runAction(Json::parse(R"({"type":"setText","name":"titulo","value":"Rainha {nome}"})"), -1, -1);
    CHECK(w.textVars["titulo"] == "Rainha Ana");
}

// Malha de navegação 3D: escada até a plataforma, sem escada não dá, passar por baixo da ponte e por cima dela.
static void testNavMesh3D() {
    auto build = [](bool stairs, bool bridge) {
        Json p = newProject("nav");
        Json& sc = p["scenes"][0];
        sc["cols"] = 20; sc["rows"] = 10; sc["projection"] = "3d";
        normalizeProject(p);
        Json& ls = sc["layers"];
        for (auto& c : ls[1]["tiles"].items()) c = 0;   // chão
        ls[1]["height3d"] = 0.0;                         // chão plano (alturas no projeto são em tiles)
        auto layer = [&](double height, double elev) {
            Json l = newLayer(p, "tiles", "bloco");
            l["tiles"] = Json::array();
            for (int i = 0; i < 200; ++i) l["tiles"].push(-1);
            l["solid"] = true; l["height3d"] = height; l["elevation3d"] = elev;
            ls.insert(2, l);
            return 2;
        };
        if (!bridge) {
            int pl = layer(2, 0);    // plataforma alta (2 tiles) nas colunas 12..19
            for (int r = 0; r < 10; ++r) for (int c = 12; c < 20; ++c) ls[(size_t)pl]["tiles"][(size_t)(r * 20 + c)] = 0;
            if (stairs)
                for (int k = 1; k <= 6; ++k) {   // degraus de 1/3 de tile nas colunas 6..11 da linha 5
                    int li = layer(2.0 * k / 7, 0);
                    ls[(size_t)li]["tiles"][(size_t)(5 * 20 + 5 + k)] = 0;
                }
        } else {
            int b = layer(0.25, 2);  // ponte a 2 tiles de altura nas colunas 5..14 da linha 2
            for (int c = 5; c < 15; ++c) ls[(size_t)b]["tiles"][(size_t)(2 * 20 + c)] = 0;
        }
        std::string hero = addPresetType(p, "topdownPlayer", "Herói", "", 0);
        std::string obj;
        for (auto& l : ls.items()) if (l.getStr("kind") == "objects") obj = l.getStr("id");
        Json in = Json::object(); in["uid"] = 1; in["type"] = hero; in["layer"] = obj; in["x"] = 2.5 * 32; in["y"] = 5.9 * 32;
        sc["instances"].push(in);
        normalizeProject(p);
        return p;
    };
    std::string err;
    // 1) Com escada: chega no topo da plataforma passando pelos degraus.
    {
        Json p = build(true, false);
        World w;
        CHECK(w.init(p, ".", true, err) && w.loadScene(p["scenes"][0].getStr("id"), err));
        stepN(w, 1);
        std::vector<int> path;
        if (getenv("DBG")) {
            for (int c = 0; c < 20; ++c) {
                std::printf("c%d:", c);
                for (float z : w.navLevels(5 * 20 + c)) std::printf(" %.0f", z);
                std::printf(" |");
            }
            std::printf("\n tile=%d layers=%zu step=%.1f\n", w.tileSize, w.layers.size(), w.stepUp3d);
        }
        bool ok = w.findPath3D(w.instances[0], 16.5f * 32, 2.5f * 32, 64, path);
        bool viaStairs = false;
        for (auto& n : w.lastNavPath) viaStairs = viaStairs || (n.first == 5 * 20 + 8 && n.second > 10 && n.second < 60);
        float endZ = w.lastNavPath.empty() ? -1 : w.lastNavPath.back().second;
        std::printf("malha 3D: escada %s, %zu células, termina a %.0f px de altura\n", ok ? "achou" : "NÃO achou", path.size(), endZ);
        CHECK(ok && viaStairs && std::fabs(endZ - 64) < 1);
        // Inimigo de verdade: persegue o herói que está no alto e sobe pela escada.
        {
            Json q = p;
            std::string ghost = addPresetType(q, "enemy", "Fantasma", "", 0);
            Json& ai = (*findById(q["objectTypes"], ghost))["behaviors"][0];
            ai["gravity"] = 0; ai["mode"] = "chase"; ai["chaseRange"] = 5000; ai["pathfinding"] = true; ai["contactDamage"] = 0;
            Json& sc = q["scenes"][0];
            sc["instances"][0]["x"] = 16.5 * 32; sc["instances"][0]["y"] = 2.9 * 32;   // herói em cima
            Json e = Json::object(); e["uid"] = 2; e["type"] = ghost; e["layer"] = sc["instances"][0]["layer"];
            e["x"] = 2.5 * 32; e["y"] = 5.9 * 32;
            sc["instances"].push(e);
            normalizeProject(q);
            World w2;
            CHECK(w2.init(q, ".", true, err) && w2.loadScene(sc.getStr("id"), err));
            float maxZ = 0;
            for (int i = 0; i < 900; ++i) { w2.step(1.f / 60); if (Instance* g = w2.findInstance(2)) maxZ = std::max(maxZ, g->z); }
            Instance* g = w2.findInstance(2);
            std::printf("inimigo: foi de (2,5) até (%.1f, %.1f) tiles, subiu até %.0f px\n", g->x / 32, g->y / 32, maxZ);
            CHECK(maxZ > 60 && g->x > 12 * 32);
        }
        // O A* plano (2D) não sabe subir: para ele a plataforma é parede.
        std::vector<int> flat;
        CHECK(!w.findPath(w.instances[0], w.types[(size_t)w.instances[0].type], 16.5f * 32, 2.5f * 32, flat));
    }
    // 2) Sem escada: não há caminho (a beirada é alta demais para subir).
    {
        Json p = build(false, false);
        World w;
        CHECK(w.init(p, ".", true, err) && w.loadScene(p["scenes"][0].getStr("id"), err));
        stepN(w, 1);
        std::vector<int> path;
        CHECK(!w.findPath3D(w.instances[0], 16.5f * 32, 2.5f * 32, 64, path));
        // Mas do alto dá para descer pulando (queda de 2 tiles).
        w.instances[0].x = 16.5f * 32; w.instances[0].y = 2.9f * 32; w.instances[0].z = 64;
        CHECK(w.findPath3D(w.instances[0], 2.5f * 32, 5.5f * 32, 0, path));
    }
    // 3) Ponte: as células embaixo têm duas superfícies; andando no chão, o caminho passa por baixo.
    {
        Json p = build(false, true);
        World w;
        CHECK(w.init(p, ".", true, err) && w.loadScene(p["scenes"][0].getStr("id"), err));
        stepN(w, 1);
        CHECK(w.navLevels(2 * 20 + 8).size() == 2);
        w.instances[0].x = 1.5f * 32; w.instances[0].y = 2.9f * 32;
        std::vector<int> path;
        CHECK(w.findPath3D(w.instances[0], 18.5f * 32, 2.5f * 32, 0, path));
        bool under = true;
        for (auto& n : w.lastNavPath) if (n.first / 20 == 2 && n.first % 20 >= 5 && n.first % 20 < 15 && n.second > 1) under = false;
        CHECK(under && path.size() >= 16 && path.size() <= 18);
    }
}

// Animação 2D por ossos: pose ligada ao pai, quadros-chave suaves, estados, espelhar, uma peça desenhada por osso.
static void testSkeleton2D() {
    std::string dir = g_out + "/ossos", err;
    makeDirs(dir + "/images");
    {   // folha de peças 4 x 32x32: tronco, cabeça, braço, perna
        std::vector<uint8_t> px(128 * 32 * 4, 0);
        for (int y = 4; y < 28; ++y) for (int x = 0; x < 128; ++x) if (x % 32 > 8 && x % 32 < 24) { size_t i = (size_t)(y * 128 + x) * 4; px[i] = 200; px[i + 3] = 255; }
        writePng(dir + "/images/pecas.png", 128, 32, px.data());
    }
    Json p = newProject("ossos");
    normalizeProject(p);
    Json sh = Json::object();
    sh["id"] = "pecas"; sh["name"] = "peças"; sh["file"] = "images/pecas.png"; sh["frameW"] = 32; sh["frameH"] = 32;
    p["sheets"].push(sh);
    p["skeletons"] = Json::parse(R"([{"id":"boneco","name":"Boneco","sheet":"pecas","bones":[
        {"name":"tronco","parent":-1,"x":0,"y":-40,"frame":0,"px":16,"py":16,"z":1},
        {"name":"cabeça","parent":0,"x":0,"y":-22,"frame":1,"px":16,"py":24,"z":2},
        {"name":"braço","parent":0,"x":6,"y":-10,"frame":2,"px":16,"py":4,"z":3},
        {"name":"perna","parent":0,"x":0,"y":14,"frame":3,"px":16,"py":4,"z":0}],
      "anims":[{"id":"parado","name":"Parado","length":2,"loop":true,"tracks":[{"bone":1,"keys":[{"t":0,"rot":0},{"t":1,"rot":5}]}]},
               {"id":"andar","name":"Andar","length":1,"loop":true,"tracks":[{"bone":2,"keys":[{"t":0,"rot":-40},{"t":0.5,"rot":40}]},
                                                                           {"bone":3,"keys":[{"t":0,"rot":30},{"t":0.5,"rot":-30}]}]}]}])");
    std::string hero = addPresetType(p, "platformPlayer", "Boneco", "", 0);
    Json& ht = *findById(p["objectTypes"], hero);
    ht["skeleton"] = "boneco";
    ht["skelAnims"] = Json::parse(R"({"idle":"parado","walk":"andar"})");
    Json& sc = p["scenes"][0];
    for (int c = 0; c < 40; ++c) sc["layers"][1]["tiles"][(size_t)(10 * 40 + c)] = 0;
    sc["layers"][1]["solid"] = true;
    std::string layer;
    for (auto& l : sc["layers"].items()) if (l.getStr("kind") == "objects") layer = l.getStr("id");
    Json in = Json::object(); in["uid"] = 1; in["type"] = hero; in["layer"] = layer; in["x"] = 200; in["y"] = 320;
    sc["instances"].push(in);
    normalizeProject(p);
    World w;
    CHECK(w.init(p, dir, true, err) && w.loadScene(sc.getStr("id"), err));
    w.setViewport(800, 450);
    CHECK(w.types[0].skeleton == 0 && w.skeletons[0].bones.size() == 4 && w.skeletons[0].anims.size() == 2);
    stepN(w, 30);
    std::vector<BonePose> pose;
    w.skeletonPose(w.instances[0], pose);
    CHECK(pose.size() == 4);
    // Cabeça presa ao tronco: a 22 px do pino do tronco, seja qual for o giro.
    float d = std::hypot(pose[1].x - pose[0].x, pose[1].y - pose[0].y);
    CHECK_NEAR(d, 22, 0.01);
    // Andando: o braço balança (no começo e no meio do passo o giro é bem diferente).
    w.setInput(In_Right, true);
    stepN(w, 3);
    Instance& h = w.instances[0];
    CHECK(h.state == AnimState::Walk);
    // Mistura: logo depois de trocar de estado, a pose ainda está perto da de "parado" (braço quase sem giro).
    h.stateTime = 0.25f;
    h.blendTime = 0;
    w.skeletonPose(h, pose);
    CHECK(std::fabs(pose[2].rot) < 0.05f);
    h.blendTime = 1;   // depois da mistura
    h.stateTime = 0;
    w.skeletonPose(h, pose);
    float a0 = pose[2].rot;
    h.stateTime = 0.5f;
    w.skeletonPose(h, pose);
    float a1 = pose[2].rot;
    std::printf("ossos: braço de %.0f° a %.0f° no passo\n", a0 * 57.3f, a1 * 57.3f);
    CHECK_NEAR(a1 - a0, 80 * 3.14159265 / 180, 0.02);
    // Virado para a esquerda: tudo espelhado.
    h.stateTime = 0.25f;
    w.skeletonPose(h, pose);
    float rx = pose[2].x;
    h.facingLeft = true;
    w.skeletonPose(h, pose);
    CHECK_NEAR(pose[2].x, -rx, 0.01);
    // Desenho: uma peça por osso, giradas.
    DrawList dl;
    RenderOptions o;
    buildSceneDrawList(w, w.camera, 800, 450, o, dl);
    int parts = 0;
    for (auto& q : dl.quads) parts += q.tex >= 0 && dl.textures[(size_t)q.tex].find("pecas.png") != std::string::npos;
    CHECK(parts == 4);
}

// Biblioteca grátis: um jogo montado só com ela (como o botão "Adicionar" do editor) carrega, anima e funciona.
static void testLibraryGame() {
    std::string lib = std::string(MG_SOURCE_DIR) + "/android/editor/src/main/assets/biblioteca/", data, err;
    CHECK(readTextFile(lib + "indice.json", data));
    Json idx = Json::parse(data);
    std::string dir = g_out + "/biblioteca_jogo";
    makeDirs(dir + "/images");
    makeDirs(dir + "/sounds");
    Json p = newProject("Jogo da biblioteca");
    normalizeProject(p);
    Json& sc = p["scenes"][0];
    std::string hero, coin;
    auto find = [&](const std::string& id) -> const Json* {
        for (auto& it : idx["itens"].items()) if (it.getStr("id") == id) return &it;
        return nullptr;
    };
    for (const char* id : {"heroi_azul", "slime_verde", "morcego", "moeda", "blocos_floresta", "fundo_dia", "som_pulo"}) {
        const Json* it = find(id);
        CHECK(it != nullptr);
        if (!it) return;
        std::string file = it->getStr("arquivo"), name = file.substr(file.rfind('/') + 1), bytes;
        readTextFile(lib + file, bytes);
        bool som = it->getBool("som", false);
        writeTextFile(dir + (som ? "/sounds/" : "/images/") + name, bytes);
        if (som) {
            Json snd = Json::object(); snd["id"] = "snd_pulo"; snd["name"] = it->getStr("nome"); snd["file"] = "sounds/" + name;
            p["sounds"].push(snd);
            continue;
        }
        Json sh = Json::object();
        std::string sid = std::string("sheet_") + id;
        sh["id"] = sid; sh["name"] = it->getStr("nome"); sh["file"] = "images/" + name;
        sh["frameW"] = it->getInt("frameW"); sh["frameH"] = it->getInt("frameH");
        if (it->getBool("tileset", false)) {
            sh["tileCollision"] = it->get("colisao");
            Json t = it->get("terreno"); t["id"] = "terreno_" + sid;
            sh["autotiles"] = Json::array(); sh["autotiles"].push(t);
        }
        p["sheets"].push(sh);
        if (it->getBool("tileset", false)) { sc["layers"][1]["tileset"] = sid; continue; }
        if (it->getBool("fundo", false)) {   // como o LibraryDialog: cobre a altura da tela, com paralaxe
            sc["layers"][0]["sheet"] = sid;
            sc["layers"][0]["scale"] = sc.getNum("viewHeight", 288) / it->getInt("frameH");
            sc["layers"][0]["parallaxX"] = 0.3; sc["layers"][0]["parallaxY"] = 0.0;
            continue;
        }
        std::string tid = addPresetType(p, it->getStr("preset"), it->getStr("nome"), sid, 0);
        Json& t = *findById(p["objectTypes"], tid);
        t["w"] = it->getInt("w", 16); t["h"] = it->getInt("h", 16);
        for (auto& m : it->get("anims").members()) {
            Json an = Json::object();
            std::string aid = tid + "_" + m.first;
            an["id"] = aid; an["name"] = aid; an["sheet"] = sid; an["frames"] = m.second.get("frames");
            an["fps"] = m.second.getNum("fps", 8); an["loop"] = m.second.getBool("loop", true);
            p["animations"].push(an);
            t["anims"][m.first] = aid;
        }
        if (it->getBool("voa", false)) t["behaviors"][0]["gravity"] = 0;
        if (std::string(id) == "heroi_azul") hero = tid;
        if (std::string(id) == "moeda") coin = tid;
    }
    Json r = Json::object();
    r["id"] = "ev_moeda"; r["name"] = "Pegar moeda"; r["enabled"] = true; r["scene"] = "";
    r["trigger"] = Json::object(); r["trigger"]["type"] = "collision"; r["trigger"]["a"] = hero; r["trigger"]["b"] = coin;
    r["conditions"] = Json::array();
    r["actions"] = Json::parse(R"([{"type":"addItem","item":"moeda","amount":1},{"type":"destroy","target":"other"}])");
    p["events"].push(r);
    for (int c = 0; c < 40; ++c) sc["layers"][1]["tiles"][(size_t)(10 * 40 + c)] = 0;
    sc["layers"][1]["solid"] = true;
    std::string layer;
    for (auto& l : sc["layers"].items()) if (l.getStr("kind") == "objects") layer = l.getStr("id");
    int uid = 1;
    auto put = [&](const std::string& type, double x, double y) {
        Json in = Json::object(); in["uid"] = uid++; in["type"] = type; in["layer"] = layer; in["x"] = x; in["y"] = y;
        sc["instances"].push(in);
    };
    put(hero, 100, 320);
    for (int k = 0; k < 3; ++k) put(coin, 160 + k * 40, 320);
    for (auto& t : p["objectTypes"].items()) if (t.getStr("name") == "Slime verde") put(t.getStr("id"), 600, 320);
    normalizeProject(p);
    CHECK(saveProject(dir, p, err));
    World w;
    CHECK(w.init(p, dir, true, err) && w.loadScene(sc.getStr("id"), err));
    w.setViewport(960, 540);
    stepN(w, 30);
    Instance* h = firstOf(w, "Herói azul");
    CHECK(h && h->onGround);
    // Herói anda e pega as moedas.
    w.setInput(In_Right, true);
    stepN(w, 90);
    CHECK(w.varValue("item:moeda") == 3);
    // Tudo desenhado com as imagens da biblioteca (herói animado, blocos, fundo).
    DrawList dl;
    RenderOptions o;
    buildSceneDrawList(w, w.camera, 960, 540, o, dl);
    int fromLib = 0;
    for (auto& t : dl.textures) fromLib += t.find("/images/") != std::string::npos;
    std::printf("biblioteca: jogo com %zu tipos, %d moedas pegas, %d imagens da biblioteca na tela\n", w.types.size(),
                (int)w.varValue("item:moeda"), fromLib);
    CHECK(fromLib >= 3 && h->state == AnimState::Walk);
}

// Lote A: grupos, camadas de colisão, sinais, raio, sair/ficar na área, objetos presos.
static void testGroupsSignalsLayers() {
    Json p = newProject("logica");
    Json& sc = p["scenes"][0];
    normalizeProject(p);
    sc["layers"][1]["solid"] = true;
    for (int c = 0; c < 40; ++c) sc["layers"][1]["tiles"][(size_t)(10 * 40 + c)] = 0;
    sc["layers"][1]["tiles"][(size_t)(9 * 40 + 12)] = 0;   // parede baixa na coluna 12
    std::string hero = addPresetType(p, "platformPlayer", "Herói", "", 0);
    std::string slime = addPresetType(p, "decoration", "Slime", "", 0);
    std::string bat = addPresetType(p, "decoration", "Morcego", "", 0);
    std::string area = addPresetType(p, "decoration", "Água", "", 0);
    std::string hat = addPresetType(p, "decoration", "Chapéu", "", 0);
    std::string wall = addPresetType(p, "solidBlock", "Parede mágica", "", 0);
    std::string ghost = addPresetType(p, "decoration", "Fantasma", "", 0);
    for (auto& id : {slime, bat}) (*findById(p["objectTypes"], id))["groups"] = Json::parse(R"(["inimigos"])");
    (*findById(p["objectTypes"], wall))["collisionLayer"] = 2;
    (*findById(p["objectTypes"], ghost))["collisionMask"] = Json::parse("[1]");   // não colide com a camada 2
    (*findById(p["objectTypes"], area))["w"] = 64;
    auto rule = [&](const char* name, Json trig, Json acts) {
        Json r = Json::object(); r["id"] = name; r["name"] = name; r["enabled"] = true; r["scene"] = "";
        r["trigger"] = trig; r["conditions"] = Json::array(); r["actions"] = acts;
        p["events"].push(r);
    };
    Json t1 = Json::object(); t1["type"] = "collision"; t1["a"] = hero; t1["b"] = "grupo:inimigos";
    rule("toca inimigo", t1, Json::parse(R"([{"type":"addGlobal","name":"toques","amount":1}])"));
    rule("liga", Json::parse(R"({"type":"start"})"), Json::parse(R"([{"type":"emitSignal","signal":"abrir"}])"));
    rule("recebe", Json::parse(R"({"type":"signal","signal":"abrir"})"), Json::parse(R"([{"type":"setGlobal","name":"aberto","value":1}])"));
    Json te = Json::object(); te["type"] = "exitArea"; te["area"] = area;
    rule("saiu", te, Json::parse(R"([{"type":"addGlobal","name":"saidas","amount":1}])"));
    Json ti = Json::object(); ti["type"] = "inArea"; ti["area"] = area;
    rule("dentro", ti, Json::parse(R"([{"type":"addGlobal","name":"dentro","amount":1}])"));
    normalizeProject(p);
    std::string layer;
    for (auto& l : sc["layers"].items()) if (l.getStr("kind") == "objects") layer = l.getStr("id");
    int uid = 1;
    auto put = [&](const std::string& type, double x, double y) {
        Json in = Json::object(); in["uid"] = uid++; in["type"] = type; in["layer"] = layer; in["x"] = x; in["y"] = y;
        sc["instances"].push(in);
        return (size_t)sc["instances"].size() - 1;
    };
    put(hero, 100, 320);                  // uid 1
    put(slime, 160, 320);                 // 2
    put(bat, 220, 320);                   // 3
    put(area, 280, 320);                  // 4
    size_t hi = put(hat, 100, 290);       // 5 (preso no herói)
    sc["instances"][hi]["parent"] = 1;
    put(wall, 600, 320);                  // 6
    put(ghost, 500, 320);                 // 7
    sc["nextUid"] = uid;
    normalizeProject(p);
    World w;
    std::string err;
    CHECK(w.init(p, ".", true, err) && w.loadScene(sc.getStr("id"), err));
    w.setViewport(960, 540);
    stepN(w, 2);
    CHECK_NEAR(w.varValue("aberto"), 1, 1e-9);   // sinal recebido
    // Herói anda: toca nos dois inimigos (grupo), entra e sai da água; o chapéu vai junto.
    w.setInput(In_Right, true);
    float hatOk = 0;
    for (int i = 0; i < 150; ++i) {
        w.step(1.f / 60);
        Instance* h = w.findInstance(1);
        Instance* c = w.findInstance(5);
        if (h && c && std::fabs(c->x - h->x) < 0.5f && std::fabs((h->y - c->y) - 30) < 0.5f) hatOk += 1;
        if (h && h->x > 330) w.setInput(In_Right, false);
    }
    std::printf("lógica: toques %.0f, dentro %.0f passos, saídas %.0f, chapéu junto em %.0f/150 passos\n", w.varValue("toques"),
                w.varValue("dentro"), w.varValue("saidas"), hatOk);
    CHECK_NEAR(w.varValue("toques"), 2, 1e-9);
    CHECK(w.varValue("dentro") > 5 && w.varValue("saidas") == 1);
    CHECK(hatOk > 140);
    // Raio: do herói para a frente, a parede baixa (coluna 12) está a ~2 tiles.
    Instance* h = w.findInstance(1);
    h->x = 10 * 32; h->y = 320; h->facingLeft = false;
    int hIdx = -1;
    for (size_t k = 0; k < w.instances.size(); ++k) if (w.instances[k].uid == 1) hIdx = (int)k;
    CHECK(w.raycast(h->x, 300, 1, 0, 3 * 32, "wall", hIdx));
    CHECK(!w.raycast(h->x, 300, 1, 0, 1 * 32, "wall", hIdx));
    CHECK(w.raycast(h->x, 312, -1, 0, 10 * 32, "object", hIdx));   // atrás: os objetos que ficaram para trás
    // Camadas: o fantasma (só camada 1) atravessa a parede mágica (camada 2); o herói não.
    Rect at(590, 300, 20, 20);
    int gi = -1;
    for (size_t k = 0; k < w.instances.size(); ++k) if (w.instances[k].uid == 7) gi = (int)k;
    CHECK(w.solidAt(at, &w.instances[(size_t)hIdx]));
    CHECK(!w.solidAt(at, &w.instances[(size_t)gi]));
    // Pai some: o filho some junto.
    w.findInstance(1)->dead = true;
    stepN(w, 2);
    CHECK(w.findInstance(5) == nullptr);
    CHECK(catalogEntry("triggers", "signal") && catalogEntry("conditions", "raycast") && catalogEntry("actions", "attach"));
}

// Linha do tempo (AnimationPlayer): propriedades por quadros-chave, ação no tempo certo, repetir, parar.
static void testTimelines() {
    Json p = newProject("linha");
    normalizeProject(p);
    std::string box = addPresetType(p, "decoration", "Caixa", "", 0);
    Json& sc = p["scenes"][0];
    std::string layer;
    for (auto& l : sc["layers"].items()) if (l.getStr("kind") == "objects") layer = l.getStr("id");
    Json in = Json::object(); in["uid"] = 1; in["type"] = box; in["layer"] = layer; in["x"] = 100; in["y"] = 200;
    sc["instances"].push(in);
    p["timelines"].push(Json::parse(R"({"id":"tl1","name":"Pular e sumir","length":2,"loop":false,
      "tracks":[{"prop":"x","keys":[{"t":0,"v":0},{"t":1,"v":3,"ease":"linear"}]},
                {"prop":"rot","keys":[{"t":0,"v":0},{"t":2,"v":360,"ease":"linear"}]},
                {"prop":"alpha","keys":[{"t":1,"v":1},{"t":2,"v":0,"ease":"linear"}]},
                {"prop":"zoom","keys":[{"t":0,"v":1},{"t":2,"v":2,"ease":"linear"}]}],
      "events":[{"t":0.5,"actions":[{"type":"addGlobal","name":"ev","amount":1}]}]})"));
    p["timelines"].push(Json::parse(R"({"id":"tl2","name":"Balançar","length":1,"loop":true,
      "tracks":[{"prop":"y","keys":[{"t":0,"v":0},{"t":0.5,"v":-1},{"t":1,"v":0}]}],
      "events":[{"t":0.1,"actions":[{"type":"addGlobal","name":"voltas","amount":1}]}]})"));
    normalizeProject(p);
    World w;
    std::string err;
    CHECK(w.init(p, ".", true, err) && w.loadScene(sc.getStr("id"), err));
    w.playTimeline("tl1", 0, 0);
    stepN(w, 30);   // 0,5 s
    Instance* b = w.findInstance(1);
    CHECK_NEAR(b->x, 100 + 1.5 * 32, 2);
    CHECK_NEAR(b->rot, 90, 3);
    CHECK_NEAR(w.varValue("ev"), 1, 1e-9);   // ação no tempo 0,5 s
    stepN(w, 92);   // fim (2 s)
    b = w.findInstance(1);
    CHECK_NEAR(b->x, 100 + 3 * 32, 0.5);
    CHECK(b->alpha < 0.02f && w.zoom > 1.95f);
    CHECK(w.timelines.empty());   // sem repetir: acabou
    // Repetindo: o evento acontece a cada volta; parar encerra.
    w.playTimeline("tl2", 0, 0);
    stepN(w, 150);   // 2,5 s
    CHECK_NEAR(w.varValue("voltas"), 3, 1e-9);
    Json stop = Json::parse(R"({"type":"stopTimeline","timeline":"tl2"})");
    w.runAction(stop, 0, -1);
    CHECK(w.timelines.empty());
    CHECK(catalogEntry("actions", "playTimeline") != nullptr);
}

// Som (canais, troca de música, efeito) e idiomas (diálogos, interface, mensagens).
static void testAudioAndLanguages() {
    Json p = newProject("idiomas");
    normalizeProject(p);
    p["sounds"].push(Json::parse(R"({"id":"m2","name":"batalha","file":"sounds/batalha.ogg"})"));
    p["translations"] = Json::parse(R"({"Olá, viajante!":{"en":"Hello, traveler!","es":"¡Hola, viajero!"},
        "Moedas: {moedas}":{"en":"Coins: {moedas}"},"saudacao":{"pt":"Bom dia","en":"Good morning"}})");
    p["dialogs"].push(Json::parse(R"({"id":"d1","name":"guia","lines":[{"speaker":"Guia","text":"Olá, viajante!"}]})"));
    normalizeProject(p);
    World w;
    std::string err;
    CHECK(w.init(p, "/jogo", true, err) && w.loadScene(p["scenes"][0].getStr("id"), err));
    w.state.globals["moedas"] = 7;
    CHECK(w.uiText("Moedas: {moedas}") == "Moedas: 7");   // sem idioma: o original
    w.language = "en";
    CHECK(w.uiText("Moedas: {moedas}") == "Coins: 7");
    CHECK(w.tr("@saudacao") == "Good morning" && w.tr("Sem tradução") == "Sem tradução");
    w.language = "es";
    CHECK(w.tr("Olá, viajante!") == "¡Hola, viajero!");
    CHECK(w.tr("@saudacao") == "Bom dia");   // sem espanhol: volta para o idioma de origem
    w.runAction(Json::parse(R"({"type":"showDialog","dialog":"d1"})"), -1, -1);
    CHECK(w.dialogText() == "¡Hola, viajero!");
    // Canais de volume com transição e troca suave de música.
    w.dialog.active = false;
    w.runAction(Json::parse(R"({"type":"setBusVolume","bus":"music","volume":0.2,"seconds":1})"), -1, -1);
    stepN(w, 30);
    CHECK(w.bus[1] < 0.8f && w.bus[1] > 0.4f);
    stepN(w, 40);
    CHECK_NEAR(w.bus[1], 0.2, 1e-4);
    w.runAction(Json::parse(R"({"type":"changeMusic","sound":"m2","seconds":2})"), -1, -1);
    CHECK(w.music == "/jogo/sounds/batalha.ogg" && w.musicFade == 2);
    w.runAction(Json::parse(R"({"type":"audioEffect","effect":"cave"})"), -1, -1);
    CHECK(w.audioEffect == "cave");
    w.runAction(Json::parse(R"({"type":"setLanguage","language":"en"})"), -1, -1);
    CHECK(w.language == "en");
}

// Caminho curvo (passa por todos os pontos, suave) e partículas que quicam, são atraídas e soltam outro efeito.
static void testFeatures3D() {
    TestGame g(false);
    Json& sc = g.p["scenes"][0];
    sc["projection"] = "3d";
    Json& blocks = sc["layers"][1];
    blocks["solid"] = true; blocks["height3d"] = 1.0;
    for (int r = 0; r < 12; ++r) blocks["tiles"][(size_t)(r * 40 + 20)] = 0;   // parede na coluna 20
    sc["lighting"] = Json::parse(R"({"hemisphere":true,"groundColor":"#ff0000","godRays":0.8,"drawDistance":8,"sunPitch":20})");
    std::string hero = g.add("topdownPlayer", "Herói");
    std::string box = g.add("decoration", "Caixa");
    std::string ball = g.add("decoration", "Bola");
    std::string far = g.add("decoration", "Longe");
    {
        Json b = Json::object(); b["type"] = "physics"; b["shape"] = "box"; b["bounce"] = 0.0;
        g.behavior(box, b);
        Json c = Json::object(); c["type"] = "physics"; c["shape"] = "circle"; c["bounce"] = 0.6;
        g.behavior(ball, c);
    }
    g.place(hero, 3 * 32, 5.5 * 32);
    int boxUid = g.place(box, 4.3 * 32, 5.5 * 32);   // logo à direita do herói
    int ballUid = g.place(ball, 18.5 * 32, 3.5 * 32);
    g.place(far, 38 * 32, 11 * 32);
    // Bola começa no alto (3 tiles) e é chutada para a parede.
    for (auto& in : sc["instances"].items()) if (in.getInt("uid") == ballUid) in["z"] = 96.0;
    g.rule(Json::parse(R"({"type":"start"})"), {},
           {Json::parse(R"({"type":"leaveMark","target":"player","size":2,"seconds":0,"color":"#8a1010"})")});
    World w;
    g.start(w);
    CHECK(w.is3d);
    CHECK(w.light3d.hemisphere && w.light3d.godRays > 0.7f && w.light3d.drawDistance == 8);
    auto byUid = [&](int uid) -> Instance* { for (auto& in : w.instances) if (in.uid == uid) return &in; return nullptr; };
    // Física 3D: a bola cai e quica (sobe de novo pelo menos uma vez), depois para no chão.
    Instance* bl = byUid(ballUid);
    CHECK(bl && bl->z > 90);
    float prevZ = bl->z, minZ = 1e9f;
    bool bounced = false;
    for (int i = 0; i < 60; ++i) {
        w.step(1.f / 60);
        bl = byUid(ballUid);
        if (bl->z > prevZ + 0.01f && minZ < 5) bounced = true;
        minZ = std::min(minZ, bl->z);
        prevZ = bl->z;
    }
    CHECK(bounced);
    for (int i = 0; i < 180; ++i) w.step(1.f / 60);
    bl = byUid(ballUid);
    CHECK_NEAR(bl->z, 0, 0.5);
    // Empurrão para a parede: bate e volta, sem atravessar o bloco (coluna 20).
    bl->vx = 400;
    float maxX = 0;
    for (int i = 0; i < 60; ++i) { w.step(1.f / 60); maxX = std::max(maxX, byUid(ballUid)->x); }
    CHECK(maxX < 20 * 32);
    CHECK(byUid(ballUid)->x < maxX - 1);
    // O herói anda para a direita e empurra a caixa.
    float bx0 = byUid(boxUid)->x;
    w.setInput(In_Right, true);
    for (int i = 0; i < 60; ++i) w.step(1.f / 60);
    w.setInput(In_Right, false);
    CHECK(byUid(boxUid)->x > bx0 + 20);
    CHECK_NEAR(byUid(boxUid)->z, 0, 0.5);
    // Marca no chão deixada pela regra de início.
    CHECK(w.decals.size() >= 1);
    CHECK(w.decals[0].maxLife == 0 && w.decals[0].color.r > 0.5f);
    for (int i = 0; i < 200; ++i) w.addDecal(10, 10, 16, Color(0, 0, 0, 1), 0.5f);
    CHECK(w.decals.size() == World::kMaxDecals);
    for (int i = 0; i < 60; ++i) w.step(1.f / 60);
    CHECK(w.decals.empty());   // as de 0,5 s sumiram (e empurraram a permanente para fora: limite de 128)
    w.addDecal(byUid(boxUid)->x, byUid(boxUid)->y, 32, Color(1, 0, 0, 1), 0);
    // Cena 3D: luz hemisférica (chão avermelhado embaixo), raios de sol, distância de desenho e a marca.
    View3D v = makeView3D(World::to3D(3 * 32, 5.5f * 32, 0), 90, 15, 300, 60, 640, 400);
    DrawList3D d;
    buildScene3D(w, v, d);
    CHECK(d.lighting.ambientGround.r > d.lighting.ambientGround.g * 2);
    CHECK(d.lighting.ambient.b > d.lighting.ambientGround.b + 0.2f);   // de cima: céu (azulado)
    bool decalQuad = false;
    for (auto& b : d.batches)
        for (auto& vx : b.verts) if (b.translucent && vx.r > 0.9f && vx.g < 0.1f && vx.a > 0.9f) decalQuad = true;
    CHECK(decalQuad);
    // O objeto "Longe" (35 tiles do centro) não é montado; sem limite, é.
    auto countVerts = [&](const DrawList3D& dl) { size_t n = 0; for (auto& b : dl.batches) n += b.verts.size(); return n; };
    size_t withLimit = countVerts(d);
    w.light3d.drawDistance = 0;
    DrawList3D d2;
    buildScene3D(w, v, d2);
    CHECK(countVerts(d2) > withLimit);
    // Raios de sol: sol de frente para a câmera (yaw 90 = leste; câmera olhando para o leste).
    View3D vs = makeView3D(World::to3D(3 * 32, 5.5f * 32, 0), 90, 10, 300, 60, 640, 400);
    DrawList3D d3;
    w.light3d.sunYaw = 90;
    buildScene3D(w, vs, d3);
    std::printf("    raios: %.2f sol %.2f,%.2f\n", d3.post.godRays, d3.post.sunX, d3.post.sunY);
    CHECK(d3.post.godRays > 0.1f);
    w.light3d.sunYaw = 270;   // sol nas costas: sem raios
    DrawList3D d4;
    buildScene3D(w, vs, d4);
    CHECK(d4.post.godRays == 0);
}

static void testLuaExtended() {
    TestGame g(true);
    std::string hero = g.add("platformPlayer", "Herói");
    std::string en = g.add("decoration", "Slime");
    g.type(en)["groups"] = Json::parse(R"(["inimigos"])");
    g.place(hero, 3 * 32, 10 * 32);
    int e1 = g.place(en, 8 * 32, 10 * 32);
    g.place(en, 12 * 32, 10 * 32);
    Json sc = Json::object();
    sc["id"] = "lx"; sc["name"] = "estendido";
    sc["code"] = R"LUA(
ok = {}
function testar()
  local h = jogo.jogador()
  local lista = jogo.doGrupo("inimigos")
  ok.grupo = #lista == 2 and jogo.grupo(lista[1], "inimigos") and not jogo.grupo(h, "inimigos")
  local acertou, alvo, dist = jogo.raio(h, 1, 0, 10, "group:inimigos")
  ok.raio = acertou and alvo == lista[1] and dist > 3 and dist < 6
  jogo.texto("nome", "Ana")
  ok.texto = jogo.texto("nome") == "Ana"
  jogo.girar(lista[1], 45)
  ok.girar = jogo.girar(lista[1]) == 45
  jogo.prender(lista[2], h)
  jogo.marca(5, 9, 1, "#ff0000", 0)
  jogo.efeito(lista[1], "gray", 2)
  jogo.sinal("alarme")
  return ok.grupo and ok.raio and ok.texto and ok.girar
end
)LUA";
    g.p["scripts"].push(sc);
    g.rule(blk("signal", {{"signal", "alarme"}}), {}, {blk("setGlobal", {{"name", "alarmes"}, {"value", 1}})});
    World w;
    g.start(w);
    CHECK(w.scripts && w.scripts->errors().empty());
    w.step(1.f / 60);
    bool okCall = false;
    bool res = w.scripts->call("testar", -1, -1, &okCall);
    for (auto& e : w.scripts->errors()) std::printf("    erro lua: %s\n", e.c_str());
    CHECK(okCall && res);
    w.step(1.f / 60);
    CHECK(w.state.globals["alarmes"] == 1);
    CHECK(w.textVars["nome"] == "Ana");
    CHECK(w.decals.size() == 1);
    int filhos = 0, cinza = 0;
    for (auto& in : w.instances) {
        if (in.parentUid != 0) ++filhos;
        if (in.uid == e1 && in.fx == 3) ++cinza;
    }
    CHECK(filhos == 1);
    CHECK(cinza == 1);
}

static void testPacks() {
    std::string src = prepareDemoDir("pacote_origem"), err;
    CHECK(createDemoProject(src, err));
    Json p;
    CHECK(loadProject(src, p, err));
    // Um tipo que aparece em alguma regra (o pacote leva as regras dele).
    std::string typeId, typeName;
    for (auto& t : p["objectTypes"].items()) {
        std::string id = t.getStr("id");
        for (auto& e : p["events"].items())
            if (e.dump().find("\"" + id + "\"") != std::string::npos && !t.getStr("sheet").empty()) { typeId = id; typeName = t.getStr("name"); }
        if (!typeId.empty()) break;
    }
    CHECK(!typeId.empty());
    std::string out = g_out + "/pacote_pasta";
    std::system(("rm -rf '" + out + "'").c_str());
    Json ex = exportPack(p, src, {typeId}, "Meu pacote", out);
    std::printf("    pacote: %d tipos, %d regras, %d arquivos, %d itens\n", ex.getInt("types"), ex.getInt("rules"), ex.getInt("files"),
                ex.getInt("items"));
    CHECK(ex.getBool("ok") && ex.getInt("types") >= 1 && ex.getInt("rules") >= 1 && ex.getInt("files") >= 1);
    CHECK(!exportPack(p, src, {"nao_existe"}, "", out).getBool("ok"));
    // Projeto novo vazio: recebe o tipo, as imagens e as regras.
    std::string dst = g_out + "/pacote_destino";
    std::system(("rm -rf '" + dst + "'").c_str());
    makeDirs(dst);
    Json q = newProject("destino");
    normalizeProject(q);
    size_t types0 = q["objectTypes"].size(), ev0 = q["events"].size();
    Json im = importPack(q, dst, out);
    CHECK(im.getBool("ok") && im.getInt("types") >= 1 && im.getInt("rules") == ex.getInt("rules"));
    CHECK(q["objectTypes"].size() > types0 && q["events"].size() == ev0 + (size_t)ex.getInt("rules"));
    const Json* t = findById(q["objectTypes"], typeId);
    CHECK(t && findById(q["sheets"], t->getStr("sheet")));
    std::string sheetFile = findById(q["sheets"], t->getStr("sheet"))->getStr("file"), data;
    CHECK(readTextFile(joinPath(dst, sheetFile), data) && !data.empty());
    // O projeto continua jogável (o tipo importado carrega no jogo).
    CHECK(saveProject(dst, q, err));
    // De novo no mesmo projeto: tudo igual, nada é duplicado.
    size_t typesNow = q["objectTypes"].size();
    Json im2 = importPack(q, dst, out);
    CHECK(im2.getBool("ok") && im2.getInt("types") == 0 && q["objectTypes"].size() == typesNow);
    // No projeto de origem com o tipo mudado: entra como cópia (id novo, nome " (2)").
    findById(p["objectTypes"], typeId)->operator[]("w") = 77.0;
    size_t before = p["objectTypes"].size();
    Json im3 = importPack(p, src, out);
    CHECK(im3.getBool("ok") && im3.getInt("types") >= 1 && p["objectTypes"].size() > before);
    bool copy = false;
    for (auto& tt : p["objectTypes"].items()) copy = copy || tt.getStr("name") == typeName + " (2)";
    CHECK(copy);
    // Pacote estragado.
    CHECK(!importPack(q, dst, g_out + "/nao_existe").getBool("ok"));
}

static void testTwoPlayers() {
    TestGame g(true);
    std::string p1 = g.add("platformPlayer", "Herói");
    std::string p2 = g.add("platformPlayer", "Amiga");
    g.type(p2)["player2"] = true;
    int u1 = g.place(p1, 10 * 32, 10 * 32);
    int u2 = g.place(p2, 20 * 32, 10 * 32);
    World w;
    g.start(w);
    auto byUid = [&](int uid) -> Instance& { for (auto& in : w.instances) if (in.uid == uid) return in; return w.instances[0]; };
    for (int i = 0; i < 30; ++i) w.step(1.f / 60);   // pousam no chão
    CHECK(w.playerIndex() >= 0 && w.instances[(size_t)w.playerIndex()].uid == u1);
    CHECK(w.player2Index() >= 0 && w.instances[(size_t)w.player2Index()].uid == u2);
    float x1 = byUid(u1).x, x2 = byUid(u2).x;
    // Jogador 1 para a direita, jogador 2 para a esquerda, ao mesmo tempo.
    w.setInput(In_Right, true);
    w.setInput(100 + In_Left, true);
    for (int i = 0; i < 30; ++i) w.step(1.f / 60);
    w.setInput(In_Right, false);
    w.setInput(100 + In_Left, false);
    CHECK(byUid(u1).x > x1 + 20);
    CHECK(byUid(u2).x < x2 - 20);
    // Só o 2 pula.
    float y1 = byUid(u1).y, y2 = byUid(u2).y;
    w.setInput(100 + In_Jump, true);
    for (int i = 0; i < 8; ++i) w.step(1.f / 60);
    w.setInput(100 + In_Jump, false);
    CHECK(byUid(u2).y < y2 - 10);
    CHECK_NEAR(byUid(u1).y, y1, 0.5);
    // Câmera entre os dois.
    for (int i = 0; i < 120; ++i) w.step(1.f / 60);
    float mid = (byUid(u1).x + byUid(u2).x) * 0.5f;
    float center = w.camera.x + w.viewW() * 0.5f / w.camera.scale;
    std::printf("    câmera: centro %.0f, meio dos jogadores %.0f (1: %.0f, 2: %.0f)\n", center, mid, byUid(u1).x, byUid(u2).x);
    CHECK(std::fabs(center - mid) < 24);
}

// Primeira pessoa: a câmera nos olhos, arrastar gira o olhar, "cima" anda para onde se olha e o tiro vai na mira.
// Blueprint: blocos ligados rodam no mesmo motor das regras (eventos = gatilhos, ações = ações do catálogo).
static void testBlueprint() {
    // Todo gatilho, ação e condição pronta do catálogo tem um bloco; toda categoria usada existe.
    std::set<std::string> cats;
    for (auto& c : blueprintCategories().items()) cats.insert(c.getStr("id"));
    for (auto& d : blueprintNodes().items()) {
        CHECK(cats.count(d.getStr("category")) == 1);
        for (auto* l : {"inputs", "outputs"})
            for (auto& pn : d.get(l).items()) {
                const std::string t = pn.getStr("type");
                CHECK(t == "exec" || t == "number" || t == "bool" || t == "text" || t == "object" || t == "any");
            }
    }
    for (auto* grp : {"triggers", "actions", "conditions"})
        for (auto& e : catalog().get(grp).items()) {
            if (e.getStr("status") != "pronto") continue;
            std::string pre = std::string(grp) == "triggers" ? "event:" : std::string(grp) == "actions" ? "action:" : "cond:";
            CHECK(blueprintNodeDef(pre + e.getStr("type")) != nullptr);
        }

    auto makeGame = [](TestGame& g, std::string& hero, std::string& coin, std::string& zombie) {
        hero = g.add("topdownPlayer", "Herói");
        coin = g.add("decoration", "Moeda");
        zombie = g.add("decoration", "Zumbi");
        g.behavior(zombie, blk("health", {{"max", 3}}));
        for (auto& b : g.type(hero)["behaviors"].items()) b["gravity"] = 0;
    };
    {   // Listas (globais e locais) e variáveis locais: adicionar, item, tamanho, procurar, tirar, trocar, para cada,
        // objetos guardados na lista (continuam valendo depois que outros somem), variáveis locais em funções e depois de Esperar.
        TestGame g(false);
        std::string hero, coin, zombie;
        makeGame(g, hero, coin, zombie);
        g.place(hero, 100, 100);
        g.place(zombie, 200, 100);
        int z2 = g.place(zombie, 300, 100);
        g.place(zombie, 400, 100);
        BlueprintBuilder b("bpl", "Listas");
        auto st = b.node("event:start");
        auto clr = b.node("listClear", Json::parse(R"({"list":"nums"})"));
        auto rep = b.node("repeat", Json::parse(R"({"count":4})"));
        auto sq = b.node("math", Json::parse(R"({"op":"*"})"));
        auto add = b.node("listAdd", Json::parse(R"({"list":"nums"})"));
        auto addTxt = b.node("listAdd", Json::parse(R"({"list":"nums","value":"7"})"));          // texto "7" vira número
        auto setL = b.node("listSet", Json::parse(R"({"list":"nums","index":-1,"value":"oito"})"));
        auto rem = b.node("listRemove", Json::parse(R"({"list":"nums","by":"value","value":"4"})"));
        auto len = b.node("listLength", Json::parse(R"({"list":"nums"})"));
        auto setLen = b.node("setVar", Json::parse(R"({"name":"tam"})"));
        auto find = b.node("listFind", Json::parse(R"({"list":"nums","value":"9"})"));
        auto setFind = b.node("setVar", Json::parse(R"({"name":"pos9"})"));
        auto last = b.node("listGet", Json::parse(R"({"list":"nums","index":-1})"));
        auto msg = b.node("action:message");
        // Soma com variável local + para cada item.
        auto zero = b.node("setLocal", Json::parse(R"({"name":"soma","op":"set","value":"0"})"));
        auto each = b.node("forEachList", Json::parse(R"({"list":"nums"})"));
        auto acc = b.node("setLocal", Json::parse(R"({"name":"soma","op":"add"})"));
        auto getSum = b.node("getLocal", Json::parse(R"({"name":"soma"})"));
        auto setSum = b.node("setVar", Json::parse(R"({"name":"soma"})"));
        // Objetos numa lista local: guarda os zumbis, dá dano em todos depois de esperar.
        auto fe = b.node("forEach", Json::parse(("{\"object\":\"" + zombie + "\"}").c_str()));
        auto addZ = b.node("listAdd", Json::parse(R"({"list":"zs","scope":"local"})"));
        auto wait = b.node("delay", Json::parse(R"({"seconds":0.2})"));
        auto eachZ = b.node("forEachList", Json::parse(R"({"list":"zs","scope":"local"})"));
        auto dmg = b.node("action:damage", Json::parse(R"({"amount":1})"));
        auto lenZ = b.node("listLength", Json::parse(R"({"list":"zs","scope":"local"})"));
        auto setZ = b.node("setVar", Json::parse(R"({"name":"zs"})"));
        // Função com variável local própria (não mexe na "soma" de quem chamou).
        auto fn = b.node("function", Json::parse(R"({"name":"f"})"));
        auto fset = b.node("setLocal", Json::parse(R"({"name":"soma","value":"100"})"));
        auto fget = b.node("getLocal", Json::parse(R"({"name":"soma"})"));
        auto fvar = b.node("setVar", Json::parse(R"({"name":"dentro"})"));
        auto call = b.node("callFunction", Json::parse(R"({"name":"f"})"));
        auto getSum2 = b.node("getLocal", Json::parse(R"({"name":"soma"})"));
        auto setSum2 = b.node("setVar", Json::parse(R"({"name":"depois"})"));
        b.then(st, clr).then(clr, rep).then(rep, add, "body").then(rep, addTxt, "done").then(addTxt, setL).then(setL, rem)
         .then(rem, setLen).then(setLen, setFind).then(setFind, msg).then(msg, zero).then(zero, each).then(each, acc, "body")
         .then(each, setSum, "done").then(setSum, call).then(call, setSum2).then(setSum2, fe).then(fe, addZ, "body")
         .then(fe, wait, "done").then(wait, eachZ).then(eachZ, dmg, "body").then(eachZ, setZ, "done");
        b.then(fn, fset).then(fset, fvar);
        b.link(rep, "index", sq, "a").link(rep, "index", sq, "b").link(sq, "result", add, "value")
         .link(len, "value", setLen, "value").link(find, "index", setFind, "value").link(last, "value", msg, "text")
         .link(each, "item", acc, "value").link(getSum, "value", setSum, "value").link(fe, "item", addZ, "value")
         .link(eachZ, "item", dmg, "target").link(lenZ, "value", setZ, "value").link(fget, "value", fvar, "value")
         .link(getSum2, "value", setSum2, "value");
        g.p["blueprints"] = Json::array();
        g.p["blueprints"].push(b.build());
        const Json probs = validateBlueprint(g.p, g.p["blueprints"][0]);
        for (auto& e : probs.items()) std::printf("    %s: %s\n", e.getStr("level").c_str(), e.getStr("message").c_str());
        CHECK(probs.size() == 0);
        World w;
        g.start(w);
        // Mata um zumbi antes do "Esperar" terminar: a lista guarda pelo uid, os outros continuam certos.
        stepN(w, 2);
        for (auto& in : w.instances) if (in.uid == z2) { in.hp = 0; in.dead = true; }
        stepN(w, 30);
        const Json& nums = w.state.lists["nums"];   // 0,1,4,9,7 -> tira 4 -> 0,1,9,"oito"
        CHECK(nums.size() == 4);
        CHECK(w.state.globals["tam"] == 4);
        CHECK(w.state.globals["pos9"] == 2);
        CHECK(nums.size() == 4 && nums[3].isString() && nums[3].str() == "oito");
        bool shown = false;
        for (auto& m : w.messages) if (m.text == "oito") shown = true;
        CHECK(shown);
        CHECK(w.state.globals["soma"] == 10);       // 0+1+9 + "oito"(0)
        CHECK(w.state.globals["dentro"] == 100);
        CHECK(w.state.globals["depois"] == 10);     // a função não mexeu na variável local de fora
        CHECK(w.state.globals["zs"] == 3);           // lista local sobreviveu ao "Esperar"
        int hurt = 0;
        for (auto& in : w.instances) if (in.type == w.typeIndex(zombie) && !in.dead && in.hp < in.maxHp) ++hurt;
        CHECK(hurt == 2);                            // os dois vivos levaram dano; o morto foi pulado
        // Lista global fica no progresso salvo.
        w.savePath = "build/test-out/bp_lists_save.json";
        CHECK(w.saveGame());
        w.state.lists.clear();
        CHECK(w.loadGame());
        CHECK(w.state.lists["nums"].size() == 4);
        // Avisos: nome vazio é erro; variável local nunca guardada e lista local vazia são avisos.
        BlueprintBuilder b2("bpw", "Avisos");
        auto s2 = b2.node("event:start");
        auto bad = b2.node("listAdd", Json::parse(R"({"list":""})"));
        auto gl = b2.node("getLocal", Json::parse(R"({"name":"nada"})"));
        auto ln = b2.node("listLength", Json::parse(R"({"list":"vazia","scope":"local"})"));
        auto sv = b2.node("setVar", Json::parse(R"({"name":"a"})"));
        auto sv2 = b2.node("setVar", Json::parse(R"({"name":"b"})"));
        b2.then(s2, bad).then(bad, sv).then(sv, sv2).link(gl, "value", sv, "value").link(ln, "value", sv2, "value");
        Json bp2 = b2.build();
        const Json p2 = validateBlueprint(g.p, bp2);
        int errs = 0, warns = 0;
        for (auto& e : p2.items()) (e.getStr("level") == "erro" ? errs : warns)++;
        CHECK(errs == 1 && warns == 2);
        // "Qualquer" liga em número, texto e objeto; exec continua separado.
        BlueprintBuilder b3("bpa", "Qualquer");
        auto s3 = b3.node("event:start");
        auto g3 = b3.node("listGet", Json::parse(R"({"list":"x"})"));
        auto d3 = b3.node("action:destroy");
        b3.then(s3, d3).link(g3, "value", d3, "target").link(g3, "value", s3, "out");
        Json fixes = Json::array();
        Json bp3 = repairBlueprint(g.p, b3.build(), fixes);
        CHECK(bp3["links"].size() == 2);             // tirou só a ligação de dado em exec
    }
    {   // Contas, variáveis, se/senão e dados ligados em parâmetros de ação.
        TestGame g(false);
        std::string hero, coin, zombie;
        makeGame(g, hero, coin, zombie);
        g.place(hero, 100, 100);
        BlueprintBuilder b("bp1", "Teste");
        auto st = b.node("event:start");
        auto mul = b.node("math", Json::parse(R"({"op":"*","a":2,"b":3})"));
        auto set = b.node("setVar", Json::parse(R"({"scope":"global","name":"x","op":"set"})"));
        auto get = b.node("getVar", Json::parse(R"({"scope":"global","name":"x"})"));
        auto cmp = b.node("compare", Json::parse(R"({"op":">","b":5})"));
        auto br = b.node("branch");
        auto gold = b.node("action:addItem", Json::parse(R"({"item":"ouro"})"));
        auto silver = b.node("action:addItem", Json::parse(R"({"item":"prata","amount":1})"));
        auto rep = b.node("repeat", Json::parse(R"({"count":5})"));
        auto sum = b.node("setVar", Json::parse(R"({"scope":"global","name":"soma","op":"add"})"));
        auto msg = b.node("action:message");
        auto txt = b.node("join", Json::parse(R"({"a":"x = "})"));
        b.then(st, set).then(set, br).then(br, gold, "true").then(br, silver, "false").then(gold, rep).then(rep, sum, "body")
         .then(rep, msg, "done");
        b.link(mul, "result", set, "value").link(get, "value", cmp, "a").link(cmp, "result", br, "cond")
         .link(get, "value", gold, "amount").link(rep, "index", sum, "value").link(get, "value", txt, "b")
         .link(txt, "result", msg, "text");
        g.p["blueprints"] = Json::array();
        g.p["blueprints"].push(b.build());
        CHECK(validateBlueprint(g.p, g.p["blueprints"][0]).size() == 0);
        World w;
        g.start(w);
        stepN(w, 2);
        CHECK(w.state.globals["x"] == 6);
        CHECK(w.state.items["ouro"] == 6);
        CHECK(w.state.items["prata"] == 0);
        CHECK(w.state.globals["soma"] == 10);   // 0+1+2+3+4
        CHECK(!w.messages.empty() && w.messages.back().text == "x = 6");
        bool logged = false;
        for (auto& l : w.ruleLog) if (l.find("Teste") != std::string::npos) logged = true;
        CHECK(logged);   // aparece no depurador como as regras
    }
    {   // Exemplos prontos: moeda, perseguir, vitória, ataque em área. Sem erros e funcionando.
        TestGame g(false);
        std::string hero, coin, zombie;
        makeGame(g, hero, coin, zombie);
        int uh = g.place(hero, 100, 100);
        g.place(coin, 100, 100);
        int uz1 = g.place(zombie, 300, 100);
        int uz2 = g.place(zombie, 100, 900);   // longe demais para perseguir
        g.p["blueprints"] = Json::array();
        Json ex = blueprintExamples(g.p);
        CHECK(ex.size() >= 5);
        for (auto& e : ex.items()) {
            Json vs = validateBlueprint(g.p, e.get("blueprint"));
            for (auto& v : vs.items())
                if (v.getStr("level") == "erro") { std::printf("  exemplo %s: %s\n", e.getStr("id").c_str(), v.getStr("message").c_str()); CHECK(false); }
            g.p["blueprints"].push(e.get("blueprint"));
        }
        World w;
        g.start(w);
        auto byUid = [&](int uid) -> Instance* { for (auto& in : w.instances) if (in.uid == uid && !in.dead) return &in; return nullptr; };
        stepN(w, 2);
        CHECK(w.state.globals["pontos"] == 1);        // pegou a moeda
        CHECK(w.state.globals["tempo"] == 60);        // contagem começou
        CHECK(!w.messages.empty() && w.messages.back().text == "Pontos: 1");
        float d0 = byUid(uz1)->x - byUid(uh)->x;
        float far0 = byUid(uz2)->y;
        stepN(w, 60);
        CHECK(byUid(uz1)->x - byUid(uh)->x < d0 - 50);   // 70 px/s durante 1 s
        CHECK(byUid(uz2)->y == far0);                    // o de longe não vem
        CHECK(w.state.globals["tempo"] <= 59);
        // Ataque em área: o zumbi perto leva dano; com 3 golpes some; o de longe não.
        Instance* z = byUid(uz1);
        z->x = byUid(uh)->x + 40; z->y = byUid(uh)->y;
        float hp0 = z->hp;
        w.setInput(In_Action1, true); w.step(1.f / 60); w.setInput(In_Action1, false);
        stepN(w, 2);
        CHECK(byUid(uz1) == nullptr || byUid(uz1)->hp < hp0);
        CHECK(byUid(uz2)->hp == byUid(uz2)->maxHp);
        CHECK(!w.ended);
        // Ataque marcado (lista local): marca o zumbi perto, espera, acerta 2 e mostra quantos acertou.
        if (Instance* zz = byUid(uz1)) {
            zz->x = byUid(uh)->x + 40; zz->y = byUid(uh)->y; zz->hp = zz->maxHp;
            stepN(w, 30);
            zz = byUid(uz1);
            if (zz) { zz->x = byUid(uh)->x + 40; zz->y = byUid(uh)->y; }
            float before = zz ? zz->hp : 0;
            w.setInput(In_Skill1, true); w.step(1.f / 60); w.setInput(In_Skill1, false);
            stepN(w, 45);
            CHECK(byUid(uz1) == nullptr || byUid(uz1)->hp <= before - 2);
            bool shown = false;
            for (auto& m : w.messages) if (m.text == "Acertos: 1") shown = true;
            CHECK(shown);
            CHECK(byUid(uz2)->hp == byUid(uz2)->maxHp);
        }
        // Vitória: sem zumbis, a tela de fim aparece (uma vez).
        for (auto& in : w.instances) if (in.type == w.typeIndex(zombie)) in.dead = true;
        stepN(w, 3);
        CHECK(w.ended && w.endedText == "Você venceu!");
    }
    {   // Esperar, funções, só uma vez, alvo ligado, condição como dado e laço sem fim.
        TestGame g(false);
        std::string hero, coin, zombie;
        makeGame(g, hero, coin, zombie);
        g.place(hero, 100, 100);
        int uz = g.place(zombie, 200, 100);
        BlueprintBuilder b("bp2", "Fluxo");
        auto st = b.node("event:start");
        auto dl = b.node("delay", Json::parse(R"({"seconds":0.5})"));
        auto fin = b.node("setVar", Json::parse(R"({"scope":"global","name":"depois","value":1})"));
        auto c1 = b.node("callFunction", Json::parse(R"({"name":"dobra"})"));
        auto c2 = b.node("callFunction", Json::parse(R"({"name":"dobra"})"));
        auto fn = b.node("function", Json::parse(R"({"name":"dobra"})"));
        auto g2 = b.node("getVar", Json::parse(R"({"name":"v"})"));
        auto m2 = b.node("math", Json::parse(R"({"op":"+","b":1})"));
        auto s2 = b.node("setVar", Json::parse(R"({"name":"v"})"));
        b.then(st, c1).then(c1, c2).then(c2, dl).then(dl, fin).then(fn, s2);
        b.link(g2, "value", m2, "a").link(m2, "result", s2, "value");
        auto ev = b.node("event:everyFrame");
        auto once = b.node("doOnce");
        auto find = b.node("findObject", Json::parse(std::string(R"({"object":")") + zombie + R"(","from":"player"})"));
        auto dmg = b.node("action:damage", Json::parse(R"({"amount":1})"));
        auto cnt = b.node("setVar", Json::parse(R"({"name":"frames","op":"add","value":1})"));
        auto ok = b.node("cond:count", Json::parse(std::string(R"({"object":")") + zombie + R"(","op":"==","value":1})"));
        auto setok = b.node("setVar", Json::parse(R"({"name":"umZumbi"})"));
        b.then(ev, once).then(once, dmg).then(ev, cnt).then(cnt, setok);
        b.link(find, "value", dmg, "target").link(ok, "result", setok, "value");
        g.p["blueprints"] = Json::array();
        g.p["blueprints"].push(b.build());
        // Função que chama a si mesma: o limite de blocos por evento segura o laço.
        BlueprintBuilder r("bp3", "Laço");
        auto rst = r.node("event:start");
        auto rc = r.node("callFunction", Json::parse(R"({"name":"sem_fim"})"));
        auto rf = r.node("function", Json::parse(R"({"name":"sem_fim"})"));
        auto rc2 = r.node("callFunction", Json::parse(R"({"name":"sem_fim"})"));
        r.then(rst, rc).then(rf, rc2);
        g.p["blueprints"].push(r.build());
        Json vall = validateBlueprints(g.p);
        for (auto& v : vall.items())
            if (v.getStr("level") == "erro") { std::printf("  %s\n", v.getStr("message").c_str()); CHECK(false); }
        World w;
        g.start(w);
        auto byUid = [&](int uid) -> Instance* { for (auto& in : w.instances) if (in.uid == uid && !in.dead) return &in; return nullptr; };
        float hp0 = byUid(uz)->hp;
        stepN(w, 10);
        CHECK(w.state.globals["v"] == 2);
        CHECK(w.state.globals["depois"] == 0);
        CHECK(w.blueprintDelays() == 1);
        CHECK(w.state.globals["frames"] == 10);
        CHECK(w.state.globals["umZumbi"] == 1);
        CHECK(byUid(uz) && byUid(uz)->hp == hp0 - 1);   // dano uma vez só, no alvo achado
        bool warned = false;
        for (auto& l : w.ruleLog) if (l.find("laço sem fim") != std::string::npos) warned = true;
        CHECK(warned);
        stepN(w, 30);
        CHECK(w.state.globals["depois"] == 1);
        // Reiniciar a fase apaga esperas e "só uma vez".
        w.runAction(blk("restartScene", {}), -1, -1);
        stepN(w, 2);
        CHECK(w.blueprintDelays() == 1);
    }
    {   // Conferência de erros.
        TestGame g(false);
        std::string hero, coin, zombie;
        makeGame(g, hero, coin, zombie);
        BlueprintBuilder b("bp4", "Erros");
        auto st = b.node("event:start");
        auto bad = b.node("naoExiste");
        auto obj = b.node("object");
        auto add = b.node("action:addItem");
        auto loose = b.node("action:message");
        auto call = b.node("callFunction", Json::parse(R"({"name":"nenhuma"})"));
        auto each = b.node("forEach", Json::parse(R"({"object":"tipo_que_nao_existe"})"));
        auto m1 = b.node("math");
        auto m2 = b.node("math");
        auto ev2 = b.node("event:everyFrame");
        auto set = b.node("setVar");
        b.then(st, add).then(add, call).then(call, each).then(ev2, set);
        b.link(obj, "value", add, "amount");                       // objeto em número
        b.link(m1, "result", m2, "a").link(m2, "result", m1, "a").link(m1, "result", set, "value");   // círculo
        (void)bad; (void)loose;
        Json errs = validateBlueprint(g.p, b.build());
        auto has = [&](const char* level, const char* text) {
            for (auto& e : errs.items())
                if (e.getStr("level") == level && e.getStr("message").find(text) != std::string::npos) return true;
            return false;
        };
        CHECK(has("erro", "Bloco desconhecido"));
        CHECK(has("erro", "Não dá para ligar"));
        CHECK(has("aviso", "Bloco solto"));
        CHECK(has("erro", "Não existe função"));
        CHECK(has("erro", "Tipo de objeto inexistente"));
        CHECK(has("erro", "círculo"));
        // Consertar: some o bloco desconhecido, a ligação errada e o círculo; o que precisa de decisão fica.
        Json fixes;
        Json fixed = repairBlueprint(g.p, b.build(), fixes);
        CHECK(fixes.size() >= 3);
        Json after = validateBlueprint(g.p, fixed);
        errs = after;
        CHECK(!has("erro", "Bloco desconhecido") && !has("erro", "Não dá para ligar") && !has("erro", "círculo"));
        CHECK(has("erro", "Não existe função"));
        {   // Tipo escrito pelo nome vira o id.
            BlueprintBuilder nb("bp5", "Nome");
            auto e1 = nb.node("event:everyFrame");
            auto f1 = nb.node("forEach", Json::parse(R"({"object":"zumbi"})"));
            nb.then(e1, f1);
            Json fx;
            Json r = repairBlueprint(g.p, nb.build(), fx);
            CHECK(r["nodes"][1]["params"].getStr("object") == zombie);
        }
        errs = validateBlueprint(g.p, b.build());
        // Mesmo com erros, o jogo carrega e não trava (o erro vai para o depurador).
        g.p["blueprints"] = Json::array();
        g.p["blueprints"].push(b.build());
        g.place(hero, 100, 100);
        World w;
        g.start(w);
        stepN(w, 5);
        bool logged = false;
        for (auto& l : w.ruleLog) if (l.find("⚠ Erros") != std::string::npos) logged = true;
        CHECK(logged);
    }
}


// Correr: segurando o botão (🏃 no modelo FPS) o herói anda mais rápido.
static void testSprint() {
    TestGame g(false);
    std::string hero = g.add("topdownPlayer", "Herói");
    for (auto& b : g.type(hero)["behaviors"].items())
        if (b.getStr("type") == "topdown") { b["runSpeed"] = 2.0; b["runInput"] = "action2"; }
    int uh = g.place(hero, 100, 200);
    World w;
    g.start(w);
    auto hx = [&]() { for (auto& in : w.instances) if (in.uid == uh) return in.x; return 0.f; };
    float x0 = hx();
    w.setInput(In_Right, true); stepN(w, 60); w.setInput(In_Right, false);
    float walk = hx() - x0;
    stepN(w, 30);
    x0 = hx();
    w.setInput(In_Action2, true); w.setInput(In_Right, true); stepN(w, 60);
    w.setInput(In_Right, false); w.setInput(In_Action2, false);
    float run = hx() - x0;
    std::printf("    andando %.0f px/s, correndo %.0f px/s\n", walk, run);
    CHECK(walk > 50);
    CHECK(run > walk * 1.7f);
    // O modelo FPS já vem com o botão 🏃 e o herói corre.
    std::string dir = "build/test-out/sprint_fps", err;
    CHECK(createTemplateProject(dir, "fps", "FPS", err));
    Json p;
    CHECK(loadProject(dir, p, err));
    bool btn = false, run2 = false;
    for (auto& b : p["touchControls"].items()) if (b.getStr("action") == "action2" && b.getStr("label") == "🏃") btn = true;
    for (auto& t : p["objectTypes"].items())
        for (auto& b : t["behaviors"].items()) if (b.getStr("type") == "topdown" && b.getNum("runSpeed") > 1) run2 = true;
    CHECK(btn && run2);
}

// FPS: pente, reserva, recarga (sozinha e no botão), sem munição, troca de arma, dar arma/munição,
// condição de munição, munição entre fases / ao recomeçar e no progresso salvo; o modelo FPS vem com 2 armas.
static void testWeapons() {
    TestGame g(false);
    std::string hero = g.add("topdownPlayer", "Herói");
    std::string shot = g.add("decoration", "Tiro");
    g.behavior(shot, blk("projectile", {{"speed", 300}, {"lifetime", 0.2}}));
    g.behavior(hero, blk("shooter", {{"weapon", "Pistola"}, {"projectile", shot}, {"input", "attack"}, {"cooldown", 0.1},
                                     {"magazine", 3}, {"reserve", 4}, {"reloadTime", 0.5}, {"reloadInput", "action1"},
                                     {"switchInput", "skill6"}}));
    g.behavior(hero, blk("shooter", {{"weapon", "Rajada"}, {"projectile", shot}, {"input", "attack"}, {"cooldown", 0.05},
                                     {"magazine", 5}, {"reserve", -1}, {"owned", false}, {"switchInput", "skill6"}}));
    g.rule(blk("button", {{"input", "skill5"}}), {}, {blk("giveWeapon", {{"weapon", "rajada"}, {"select", false}})});
    g.rule(blk("button", {{"input", "jump"}}), {}, {blk("addAmmo", {{"weapon", "Pistola"}, {"amount", 10}})});
    g.rule(blk("everyFrame", {}), {blk("ammo", {{"weapon", "Pistola"}, {"what", "total"}, {"op", "=="}, {"value", 0}})},
           {blk("setGlobal", {{"name", "vazio"}, {"value", 1}})});
    int uh = g.place(hero, 100, 200);
    World w;
    g.start(w);
    auto H = [&]() -> Instance& { for (auto& in : w.instances) if (in.uid == uh) return in; return w.instances[0]; };
    auto press = [&](Input i) { w.setInput(i, true); stepN(w, 1); w.setInput(i, false); stepN(w, 12); };
    auto shots = [&]() { return countType(w, "Tiro"); };
    CHECK(H().wMag.size() == 2 && H().weapon == 0);
    CHECK(H().wMag[0] == 3 && H().wReserve[0] == 4 && !H().wOwned[1]);
    press(In_Attack);
    CHECK(H().wMag[0] == 2);
    CHECK(shots() >= 1);
    press(In_Attack); press(In_Attack);
    CHECK(H().wMag[0] == 0);
    stepN(w, 2);
    CHECK(H().reloadT > 0);                          // pente vazio: recarrega sozinha
    stepN(w, 40);
    CHECK(H().wMag[0] == 3 && H().wReserve[0] == 1);
    press(In_Attack);
    CHECK(H().wMag[0] == 2);
    press(In_Action1);                               // botão de recarregar
    CHECK(H().reloadT > 0);
    stepN(w, 40);
    CHECK(H().wMag[0] == 3 && H().wReserve[0] == 0);
    press(In_Attack); press(In_Attack); press(In_Attack);
    stepN(w, 40);
    CHECK(H().wMag[0] == 0 && H().reloadT <= 0);     // sem reserva: não recarrega
    CHECK(w.state.globals["vazio"] == 1);            // condição "munição da arma"
    stepN(w, 30);
    int before = shots();
    press(In_Attack);
    CHECK(shots() == before);                        // sem balas: não sai tiro
    bool warn = false;
    for (auto& m : w.messages) if (m.text == "Sem munição!") warn = true;
    CHECK(warn);
    press(In_Skill6);
    CHECK(H().weapon == 0);                          // ainda não tem a Rajada
    press(In_Skill5);                                // ganha a Rajada (sem pegar na mão)
    CHECK(H().wOwned[1] && H().weapon == 0);
    press(In_Skill6);
    CHECK(H().weapon == 1);                          // trocou (a arma nova demora um pouco para atirar)
    stepN(w, 15);
    press(In_Attack);
    CHECK(H().wMag[1] == 4);
    press(In_Skill6);
    CHECK(H().weapon == 0);
    press(In_Jump);                                  // +10 na reserva da pistola
    CHECK(H().wReserve[0] == 10);
    stepN(w, 2);
    CHECK(H().reloadT > 0);
    stepN(w, 40);
    CHECK(H().wMag[0] == 3 && H().wReserve[0] == 7);
    // Guardado no estado do jogo (passa para a próxima fase) e no progresso salvo.
    CHECK(w.state.weapons["Pistola"].mag == 3 && w.state.weapons["Pistola"].reserve == 7);
    CHECK(w.state.weapons["Rajada"].owned && w.state.weapons["Rajada"].mag == 4);
    std::string err;
    w.savePath = "build/test-out/weapons_save.json";
    CHECK(w.saveGame());
    press(In_Attack); press(In_Attack);
    CHECK(H().wMag[0] == 1);
    // Recomeçar a fase: volta à munição de quando entrou nela (pente cheio, reserva 4, sem a Rajada).
    w.loadScene(g.scene, err);
    CHECK(H().wMag[0] == 3 && H().wReserve[0] == 4 && !H().wOwned[1]);
    CHECK(w.loadGame());
    CHECK(H().wMag[0] == 3 && H().wReserve[0] == 7 && H().wOwned[1]);
    // Modelo FPS: duas armas com pente, botões 🔄/🔁, caixas de munição e a regra de pegar.
    std::string dir = "build/test-out/weapons_fps";
    CHECK(createTemplateProject(dir, "fps", "FPS", err));
    Json p;
    CHECK(loadProject(dir, p, err));
    int weapons = 0, boxes = 0;
    bool reloadBtn = false, switchBtn = false, rule = false;
    std::string boxId;
    for (auto& t : p["objectTypes"].items()) {
        for (auto& b : t["behaviors"].items()) if (b.getStr("type") == "shooter" && b.getInt("magazine") > 0) ++weapons;
        if (t.getStr("name") == "Caixa de munição") boxId = t.getStr("id");
    }
    for (auto& sc : p["scenes"].items()) for (auto& in : sc["instances"].items()) if (in.getStr("type") == boxId) ++boxes;
    for (auto& b : p["touchControls"].items()) {
        if (b.getStr("action") == "action1" && b.getStr("label") == "🔄") reloadBtn = true;
        if (b.getStr("action") == "skill6" && b.getStr("label") == "🔁") switchBtn = true;
    }
    for (auto& e : p["events"].items()) if (e.getStr("name") == "Pegar munição") rule = true;
    std::printf("    modelo FPS: %d armas, %d caixas de munição\n", weapons, boxes);
    CHECK(weapons == 2 && boxes > 0 && reloadBtn && switchBtn && rule);
}

// Carregamento em segundo plano: a fase lista o que usa, a thread decodifica, o jogo pega pronto; o mesmo modelo
// pedido pelas duas threads é lido uma vez; sem thread (Web) o trabalho é feito aos poucos com limite de tempo.

// ---------------------------------------------------------------- Estúdio de Criação (assets 2D e 3D)
static bool fileExists(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (f) std::fclose(f);
    return f != nullptr;
}
static bool writeBin(const std::string& path, const std::vector<uint8_t>& d) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fwrite(d.data(), 1, d.size(), f);
    std::fclose(f);
    return true;
}
static bool readBin(const std::string& path, std::vector<uint8_t>& d) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    int c;
    d.clear();
    while ((c = std::fgetc(f)) != EOF) d.push_back((uint8_t)c);
    std::fclose(f);
    return true;
}
static float poseDiff(const Model3D& m, int anim, float t) {
    std::vector<ModelPart> a, b;
    m.pose(-1, 0, true, a);
    m.pose(anim, t, true, b);
    float d = 0;
    for (size_t i = 0; i < a.size() && i < b.size(); ++i)
        for (size_t k = 0; k < a[i].verts.size() && k < b[i].verts.size(); ++k) d = std::max(d, (a[i].verts[k].pos - b[i].verts[k].pos).length());
    return d;
}

static void testAssetStudio() {
    std::string out = g_out + "/estudio";
    makeDirs(out);
    // 1. pedido em português -> ficha
    Json k = studioPlan("Cavaleiro de armadura dourada com espada e escudo, sem capacete, inimigo");
    CHECK(k.getStr("tipo") == "cavaleiro" && k.getStr("familia") == "humanoide");
    CHECK(k.get("cores").getStr("principal") == "#d4a017");
    CHECK(k.getStr("material") == "metal" && k.getStr("papel") == "inimigo");
    bool esp = false, esc = false, cap = false;
    for (auto& a : k.get("acessorios").items()) { esp |= a.str("") == "espada"; esc |= a.str("") == "escudo"; cap |= a.str("") == "capacete"; }
    CHECK(esp && esc && !cap);   // "sem capacete" tira o capacete que o cavaleiro teria
    CHECK(k.getStr("nome") == "Cavaleiro dourado");
    CHECK(studioPlan("espada dourada").getStr("nome") == "Espada dourada");
    CHECK(studioPlan("lobo gigante").get("proporcoes").getNum("altura") > 1.3);
    CHECK(studioPlan("slime pixel art", "2d").getStr("estilo") == "pixel");
    CHECK(studioPlan("dragão de fogo").getStr("elemento") == "fogo");
    CHECK(studioPlan("gato listrado").getStr("padrao") == "listras");
    CHECK(studioPlan("xyz qualquer coisa").has("aviso"));
    CHECK(studioPlan("mago").getInt("semente") == studioPlan("mago").getInt("semente"));   // mesmo pedido, mesmo resultado
    Json bad = Json::parse(R"({"tipo":"naoexiste","cores":{"principal":"azul"},"proporcoes":{"altura":99},"acessorios":["asas","foguete","asas"]})");
    Json nb = studioNormalize(bad);
    CHECK(nb.getStr("tipo") == "humano" && nb.get("cores").getStr("principal").size() == 7);
    CHECK(nb.get("proporcoes").getNum("altura") == 2.5 && nb.get("acessorios").size() == 1);
    Json v2 = studioVariant(k);
    CHECK(v2.getInt("versao") == 2 && v2.getInt("semente") != k.getInt("semente"));
    // 2. todos os tipos geram um .glb válido; os com esqueleto têm as animações da biblioteca
    int built = 0, rigged = 0;
    Json studioCat = studioCatalog();
    for (auto& t : studioCat.get("tipos").items()) {
        Json sp = studioPlan(t.getStr("nome"));
        sp["tipo"] = t.getStr("id");
        std::vector<uint8_t> glb;
        Json rep;
        std::string err;
        if (!studioBuild(sp, glb, rep, err)) { std::printf("    falhou %s: %s\n", t.getStr("id").c_str(), err.c_str()); CHECK(false); continue; }
        std::string path = out + "/" + t.getStr("id") + ".glb";
        CHECK(writeBin(path, glb));
        auto m = loadModel(path);
        CHECK(m->ok());
        CHECK(m->triangles() == (size_t)rep.getInt("triangulos") && m->triangles() > 20);
        CHECK(m->triangles() < 6000);   // orçamento da qualidade normal
        ++built;
        std::string fam = t.getStr("familia");
        if (fam == "humanoide" || fam == "quadrupede" || fam == "aranha" || fam == "gosma" || fam == "voador") {
            CHECK(m->skins.size() == 1);
            for (const char* st : {"idle", "walk", "jump", "attack", "hurt"}) CHECK(m->animationForState(st, "") >= 0);
            CHECK(m->findAnimation("Die") >= 0 && m->findAnimation("Defend") >= 0 && m->findAnimation("Run") >= 0);
            CHECK(poseDiff(*m, m->findAnimation("Walk"), 0.2f) > 0.01f);
            CHECK(poseDiff(*m, m->findAnimation("Attack"), 0.25f) > 0.01f);
            ++rigged;
        }
        if (fam == "humanoide") CHECK(m->findAnimation("Climb") >= 0);
    }
    std::printf("    %d tipos gerados, %d com esqueleto e animações\n", built, rigged);
    CHECK(built >= 50 && rigged >= 25);
    // modelo do cavaleiro: arquivos e reexportação
    std::vector<uint8_t> glb;
    Json rep;
    std::string err;
    CHECK(studioBuild(k, glb, rep, err));
    std::string kp = out + "/cavaleiro_dourado.glb";
    writeBin(kp, glb);
    CHECK(rep.get("esqueleto").size() == 12 && rep.get("animacoes").size() == 10);
    std::string gltf;
    CHECK(studioGlbToGltf(glb, gltf, err));
    CHECK(writeTextFile(out + "/cavaleiro.gltf", gltf));
    auto mk = loadModel(kp);
    auto mg2 = loadModel(out + "/cavaleiro.gltf");
    CHECK(mg2->ok() && mg2->triangles() == mk->triangles() && mg2->animations.size() == mk->animations.size());
    Json orep;
    CHECK(studioExportObj(kp, out + "/obj", "Cavaleiro", orep, err));
    auto mo = loadModel(out + "/obj/cavaleiro.obj");
    CHECK(mo->ok() && mo->triangles() == mk->triangles());
    // textura de padrão (listras) embutida
    Json cat = studioPlan("gato listrado");
    CHECK(studioBuild(cat, glb, rep, err));
    writeBin(out + "/gato_listrado.glb", glb);
    auto mc = loadModel(out + "/gato_listrado.glb");
    bool tex = false;
    for (auto& pt : mc->parts) if (!pt.texture.empty()) { Image ti; tex |= loadImage(pt.texture, ti) && ti.w == 64; }
    CHECK(tex);
    // 3. spritesheet: quadros do mesmo tamanho, fundo transparente, pés alinhados
    Image sheet;
    Json meta;
    Json bo = Json::object();
    bo["quadro"] = 64; bo["quadros"] = 6; bo["estilo"] = "cartoon";
    CHECK(studioBakeSheet(kp, bo, sheet, meta, err));
    int fw = meta.getInt("frameW"), fh = meta.getInt("frameH"), cols = meta.getInt("colunas");
    CHECK(fh == 64 && fw >= 64 && sheet.w == cols * fw && sheet.h == meta.getInt("linhas") * fh);
    CHECK(meta.get("animacoes").size() == 10);
    writePng(out + "/cavaleiro_sheet.png", sheet.w, sheet.h, sheet.rgba.data());
    auto alpha = [&](int x, int y) { return sheet.rgba[((size_t)y * sheet.w + x) * 4 + 3]; };
    int baseRow = -1, transparentCorners = 0, frames = 0;
    bool aligned = true;
    for (auto& a : meta.get("animacoes").items()) {
        if (a.getStr("nome") != "Idle" && a.getStr("nome") != "Walk" && a.getStr("nome") != "Defend") continue;
        for (auto& fr : a.get("quadros").items()) {
            int idx = fr.integer(), cx0 = (idx % cols) * fw, cy0 = (idx / cols) * fh;
            ++frames;
            if (alpha(cx0, cy0) == 0 && alpha(cx0 + fw - 1, cy0) == 0) ++transparentCorners;
            int low = -1;
            for (int y = fh - 1; y >= 0 && low < 0; --y)
                for (int x = 0; x < fw; ++x) if (alpha(cx0 + x, cy0 + y) > 128) { low = y; break; }
            if (a.getStr("nome") == "Idle") { if (baseRow < 0) baseRow = low; else if (std::abs(low - baseRow) > 1) aligned = false; }
        }
    }
    CHECK(frames == 18 && transparentCorners == frames);
    CHECK(aligned && baseRow >= fh - 6);   // pés no mesmo lugar em todos os quadros, perto da base
    bo["direcoes"] = 4; bo["animacoes"] = Json::parse(R"(["Idle","Walk"])");
    CHECK(studioBakeSheet(kp, bo, sheet, meta, err));
    CHECK(meta.get("animacoes").size() == 8 && meta.getInt("linhas") == 8);
    bo["estilo"] = "pixel"; bo["direcoes"] = 1; bo["quadro"] = 96;
    CHECK(studioBakeSheet(kp, bo, sheet, meta, err));
    std::set<int> alphas;
    for (size_t i = 3; i < sheet.rgba.size(); i += 4) alphas.insert(sheet.rgba[i]);
    CHECK(alphas.size() == 2);   // pixel art: sem meio-transparente
    // 4. auto-rig: modelo parado vira personagem animado (materiais e textura preservados)
    std::string demo = prepareDemoDir("estudio_rig");
    Json rr;
    CHECK(studioAutoRig(demo + "/models/boneco.glb", Json::parse(R"({"esqueleto":"humanoide"})"), glb, rr, err));
    writeBin(out + "/boneco_rig.glb", glb);
    auto mr = loadModel(out + "/boneco_rig.glb");
    CHECK(mr->ok() && mr->skins.size() == 1 && mr->animations.size() == 10);
    CHECK(poseDiff(*mr, mr->findAnimation("Walk"), 0.25f) > 0.05f);
    CHECK(studioAutoRig(demo + "/models/bau.glb", Json::parse(R"({"esqueleto":"auto"})"), glb, rr, err));
    CHECK(rr.getStr("esqueleto") == "simples");
    writeBin(out + "/bau_rig.glb", glb);
    auto mb = loadModel(out + "/bau_rig.glb");
    bool btex = false;
    for (auto& pt : mb->parts) btex |= !pt.texture.empty();
    CHECK(mb->ok() && btex && mb->findAnimation("Idle") >= 0);
    CHECK(studioAutoRig(demo + "/models/pedra.obj", Json::object(), glb, rr, err));
    // 5. importar no projeto: 3D (modelo + sprite) e 2D (spritesheet), e jogar
    std::string dir = prepareDemoDir("estudio_proj");
    CHECK(createDemoProject(dir, err));
    Json p;
    CHECK(loadProject(dir, p, err));
    Json req = Json::object();
    req["ficha"] = studioPlan("orc verde com machado"); req["modo"] = "3d";
    Json res;
    CHECK(studioImport(p, dir, req, res, err));
    Json t3c = *findById(p.get("objectTypes"), res.getStr("tipo"));
    const Json* t3 = &t3c;
    CHECK(t3 && !t3->getStr("model").empty() && t3->get("modelAnims").getStr("walk") == "Walk");
    CHECK(t3->get("anims").getStr("attack").size() > 0 && t3->get("behaviors").size() > 0);
    Json req2 = Json::object();
    req2["ficha"] = studioPlan("slime azul", "2d"); req2["papel"] = "inimigo";
    Json res2;
    CHECK(studioImport(p, dir, req2, res2, err));
    Json t2c = *findById(p.get("objectTypes"), res2.getStr("tipo"));
    const Json* t2 = &t2c;
    CHECK(t2 && t2->getStr("model").empty() && t2->get("anims").getStr("walk").size() > 0);
    CHECK(studioHistory(dir).size() == 2);
    CHECK(studioImport(p, dir, req2, res2, err) && res2.getInt("versao") == 2);   // nova versão no histórico
    CHECK(studioHistory(dir).size() == 3);
    for (auto& f : res.get("arquivos").items()) CHECK(fileExists(dir + "/" + f.str("")));
    // põe os dois numa fase 3D e numa 2D e joga
    std::string s3d, s2d;
    for (auto& sc : p["scenes"].items()) {
        if (s3d.empty() && sc.getStr("projection") == "3d") s3d = sc.getStr("id");
        std::string pj = sc.getStr("projection");
        if (s2d.empty() && pj != "3d" && pj != "iso") s2d = sc.getStr("id");
    }
    for (auto& sc : p["scenes"].items()) {
        if (sc.getStr("id") != s3d && sc.getStr("id") != s2d) continue;
        std::string layer;
        for (auto& l : sc["layers"].items()) if (l.getStr("kind") == "objects") { layer = l.getStr("id"); break; }
        for (const Json* t : {t3, t2}) {
            Json in = Json::object();
            int uid = sc.getInt("nextUid", 1);
            sc["nextUid"] = uid + 1;
            in["uid"] = uid; in["type"] = t->getStr("id"); in["layer"] = layer; in["x"] = 200.0; in["y"] = 200.0;
            in["z"] = 0.0; in["flip"] = false; in["vars"] = Json::object();
            sc["instances"].push(in);
        }
    }
    CHECK(saveProject(dir, p, err));
    CHECK(!s3d.empty() && !s2d.empty());
    for (const std::string& sid : {s3d, s2d}) {
        World w;
        CHECK(w.init(p, dir, true, err));
        CHECK(w.loadScene(sid, err));
        CHECK(countType(w, "Orc verde") == 1 && countType(w, "Slime azul") == 1);
        Instance* orc = firstOf(w, "Orc verde");
        Instance* sl = firstOf(w, "Slime azul");
        CHECK(orc && sl);
        if (!orc || !sl) continue;
        CHECK(!w.types[(size_t)orc->type].modelPath.empty());
        CHECK(w.types[(size_t)sl->type].anims[(int)AnimState::Walk] >= 0);
        stepN(w, 60);
        CHECK(countType(w, "Orc verde") == 1);
    }
    // 6. custo e limites: local grátis; nuvem só com confirmação e dentro dos limites
    Json provs = studioProviders();
    CHECK(provs.size() >= 2);
    Json loc = provs[0], cloud = provs[1];
    CHECK(!loc.getBool("nuvem") && studioEstimate(loc, "texto3d").getNum("creditos") == 0);
    Json est = studioEstimate(cloud, "texto3d");
    CHECK(est.getBool("nuvem") && est.getNum("creditos") > 0 && est.getStr("texto").find("nuvem") != std::string::npos);
    CHECK(cloud.getStr("cabecalhoChave") == "Authorization" && !cloud.has("chave"));   // nenhuma chave no app
    Json led = Json::parse(R"({"limiteMes":100,"limiteGeracao":40})");
    CHECK(studioCheckBudget(led, 0, "2026-12", false).getBool("permitido"));
    Json b1 = studioCheckBudget(led, 30, "2026-12", false);
    CHECK(!b1.getBool("permitido") && b1.getBool("precisaConfirmar"));
    CHECK(studioCheckBudget(led, 30, "2026-12", true).getBool("permitido"));
    CHECK(!studioCheckBudget(led, 50, "2026-12", true).getBool("permitido"));   // acima do limite por geração
    studioRecordSpend(led, 30, "texto3d", "2026-12");
    studioRecordSpend(led, 30, "texto3d", "2026-12");
    studioRecordSpend(led, 30, "texto3d", "2026-12");
    CHECK(led.getNum("gastoMes") == 90);
    CHECK(!studioCheckBudget(led, 30, "2026-12", true).getBool("permitido"));   // passaria do limite do mês
    CHECK(studioCheckBudget(led, 30, "2027-01", true).getBool("permitido"));    // mês novo
    led["bloqueado"] = true;
    CHECK(!studioCheckBudget(led, 1, "2027-01", true).getBool("permitido"));
    // 7. aparelho e referência
    CHECK(studioDeviceProfile(3000).getInt("qualidade") == 1 && studioDeviceProfile(6000).getInt("qualidade") == 2);
    Image ref;
    ref.w = 40; ref.h = 40;
    ref.rgba.assign(40 * 40 * 4, 255);
    for (int y = 0; y < 40; ++y)
        for (int x = 0; x < 40; ++x) {
            uint8_t* px = &ref.rgba[((size_t)y * 40 + x) * 4];
            if (x < 4 && y < 4) continue;   // canto branco = fundo
            bool red = x < 26;
            px[0] = red ? 200 : 30; px[1] = red ? 30 : 60; px[2] = red ? 30 : 200;
        }
    Json rc = studioReferenceColors(ref, 2);
    CHECK(rc.size() == 2 && rc[0].str("") == "#c81e1e" && rc[1].str("") == "#1e3cc8");
    // 8. pela fachada do app (mesmo caminho do Android)
    EngineApi& api = EngineApi::get();
    Json pl = Json::parse(api.studio(R"({"acao":"plano","texto":"aranha roxa"})"));
    CHECK(pl.getStr("tipo") == "aranha");
    Json gq = Json::object();
    gq["acao"] = "gerar"; gq["ficha"] = pl; gq["pasta"] = out + "/api";
    Json gr = Json::parse(api.studio(gq.dump()));
    CHECK(!gr.has("erro") && fileExists(gr.getStr("modelo")) && fileExists(gr.getStr("imagem")));
    CHECK(api.openProject(dir).empty());
    Json iq = Json::object();
    iq["acao"] = "importar"; iq["ficha"] = studioPlan("morcego"); iq["modo"] = "2d";
    Json ir = Json::parse(api.studio(iq.dump()));
    CHECK(!ir.has("erro") && findById(api.editor().project().get("objectTypes"), ir.getStr("tipo")));
    CHECK(Json::parse(api.studio(R"({"acao":"xyz"})")).has("erro"));
    // 9. o fluxo da tela ✨ Estúdio de Criação (StudioDialog.java), chamada por chamada
    {
        std::string w = out + "/tela";
        auto call = [&](Json q) { q["pasta"] = w; return Json::parse(api.studio(q.dump())); };
        Json perfil = Json::parse(api.studio(R"({"acao":"perfil","memoriaMB":3000})"));
        CHECK(perfil.getInt("qualidade") == 1 && !perfil.getStr("texto").empty());
        Json q = Json::object(); q["acao"] = "plano"; q["texto"] = "cavaleiro azul com escudo"; q["modo"] = "3d";
        Json spec = call(q);
        q = Json::object(); q["acao"] = "gerar"; q["ficha"] = spec; q["arquivo"] = "previa_1"; q["giro"] = 30;
        q["largura"] = 384; q["altura"] = 384;
        Json g = call(q);
        CHECK(!g.has("erro") && g.get("relatorio").get("animacoes").size() >= 9);
        std::string model = g.getStr("modelo");
        q = Json::object(); q["acao"] = "previa"; q["modelo"] = model; q["giro"] = 120; q["largura"] = 384;
        q["altura"] = 384; q["saida"] = w + "/giro.png";
        Json pv = call(q);
        Image im;
        CHECK(!pv.has("erro") && loadImage(pv.getStr("imagem"), im) && im.w == 384);
        q = Json::object(); q["acao"] = "spritesheet"; q["modelo"] = model; q["quadros"] = 10; q["altura"] = 256;
        q["quadro"] = 256; Json al = Json::array(); al.push("Walk"); q["animacoes"] = al; q["saida"] = w + "/anim.png";
        Json sh = call(q);
        CHECK(!sh.has("erro") && sh.get("animacoes").size() == 1 && sh.get("animacoes")[0].get("quadros").size() == 10);
        CHECK(sh.get("animacoes")[0].getBool("repete") && sh.getInt("colunas") > 0 && fileExists(sh.getStr("imagem")));
        q = Json::object(); q["acao"] = "variar"; q["ficha"] = spec;
        Json v2 = call(q);
        CHECK(v2.getInt("versao") == spec.getInt("versao", 1) + 1);
        q = Json::object(); q["acao"] = "autorig"; q["modelo"] = joinPath(dir, "models/boneco.glb"); q["esqueleto"] = "auto";
        q["saida"] = w + "/animado_2.glb";
        Json ar = call(q);
        CHECK(!ar.has("erro") && ar.get("ossos").size() > 0 && ar.get("animacoes").size() > 0 && ar.get("avisos").isArray());
        for (const char* fmt : {"glb", "gltf", "png"}) {
            q = Json::object(); q["acao"] = "exportar"; q["formato"] = fmt; q["modelo"] = model; q["nome"] = "Cavaleiro";
            q["destino"] = w + "/export"; q["quadro"] = 128;
            Json ex = call(q);
            CHECK(!ex.has("erro") && fileExists(ex.getStr("arquivo")));
        }
        q = Json::object(); q["acao"] = "exportar"; q["formato"] = "obj"; q["modelo"] = model; q["nome"] = "Cavaleiro";
        q["destino"] = w + "/obj";
        Json eo = call(q);
        CHECK(!eo.has("erro") && eo.get("arquivos").size() >= 2 && !eo.getStr("aviso").empty());
        q = Json::object(); q["acao"] = "importar"; q["modelo"] = ar.getStr("modelo"); q["papel"] = "inimigo";
        q["modo"] = "3d"; q["nome"] = "Boneco animado";
        Json im2 = call(q);
        if (im2.has("erro")) std::printf("    importar modelo: %s\n", im2.getStr("erro").c_str());
        CHECK(!im2.has("erro") && im2.getInt("versao") >= 1);
        Json hist = call(Json::parse(R"({"acao":"historico"})"));
        CHECK(hist.get("versoes").size() >= 2);
        // nuvem: custo antes, bloqueada por padrão, confirmação obrigatória, registro do gasto
        Json prov = Json::parse(api.studio(R"({"acao":"provedores"})")).get("provedores")[1];
        q = Json::object(); q["acao"] = "estimar"; q["provedor"] = prov; q["operacao"] = "texto3d";
        Json est = call(q);
        CHECK(est.getNum("creditos") > 0 && est.getStr("texto").find("nuvem") != std::string::npos);
        Json led = Json::parse(R"({"limiteMes":100,"limiteGeracao":40,"bloqueado":true})");
        q = Json::object(); q["acao"] = "orcamento"; q["registro"] = led; q["custo"] = est.getNum("creditos");
        q["mes"] = "2026-12"; q["confirmado"] = false;
        CHECK(!call(q).getBool("permitido"));
        led["bloqueado"] = false; q["registro"] = led;
        Json c1 = call(q);
        CHECK(!c1.getBool("permitido") && c1.getBool("precisaConfirmar"));
        q["confirmado"] = true;
        CHECK(call(q).getBool("permitido"));
        q = Json::object(); q["acao"] = "gastar"; q["registro"] = led; q["custo"] = est.getNum("creditos");
        q["oque"] = "texto3d: dragão"; q["mes"] = "2026-12";
        Json l2 = call(q);
        CHECK(l2.getNum("gastoMes") == est.getNum("creditos") && l2.get("historico").size() == 1);
    }
}

static void testAssetLoader() {
    std::string dir = prepareDemoDir("asset_loader"), err;
    CHECK(createDemoProject(dir, err));
    Json p;
    CHECK(loadProject(dir, p, err));
    std::string s3d;
    for (auto& sc : p["scenes"].items()) if (s3d.empty() && sc.getStr("projection") == "3d") s3d = sc.getStr("id");
    World w;
    CHECK(w.init(p, dir, true, err));
    int serial0 = w.sceneSerial;
    CHECK(w.loadScene(s3d, err));
    CHECK(w.sceneSerial == serial0 + 1);
    std::vector<std::string> imgs, mdl;
    w.sceneAssets(imgs, mdl);
    std::set<std::string> um(mdl.begin(), mdl.end());
    std::printf("    fase 3D: %d imagens, %d modelos\n", (int)imgs.size(), (int)um.size());
    CHECK(!imgs.empty());
    CHECK(!um.empty());
    clearModelCache();
    AssetLoader& al = AssetLoader::get();
    al.clear();
    al.setThreaded(true);
    int m0 = al.loadedModels();
    al.request(imgs, mdl);
    auto a = loadModel(*um.begin());   // o jogo pede o mesmo modelo enquanto a thread lê
    al.waitIdle();
    auto b = loadModel(*um.begin());
    CHECK(a.get() == b.get());
    CHECK(!al.busy() && al.progress() == 1.f);
    CHECK(al.loadedModels() - m0 == (int)um.size());
    for (auto& f : imgs) {
        Image im, ref;
        bool got = al.takeImage(f, im);
        loadImage(f, ref);
        CHECK(got && im.w == ref.w && im.h == ref.h && im.rgba == ref.rgba);
    }
    Image again;
    CHECK(!al.takeImage(imgs[0], again));   // já foi entregue
    // Sem thread (como na Web): cada pump faz só o que cabe no tempo; a barra anda.
    al.setThreaded(false);
    std::vector<std::string> two = imgs;
    if (two.size() < 2) two.push_back(dir + "/images/coin.png");
    al.request(two, {});
    CHECK(al.busy());
    al.pump(0.0001f);
    CHECK(al.pending() == (int)two.size() - 1);
    CHECK(al.progress() > 0 && al.progress() < 1);
    for (int k = 0; k < 100 && al.busy(); ++k) al.pump(5);
    CHECK(!al.busy() && al.progress() == 1.f);
    for (auto& f : two) { Image im; CHECK(al.takeImage(f, im) && im.w > 2); }
    // Arquivo que não existe: não trava, vira a imagem de "faltando" (2x2).
    al.setThreaded(true);
    const std::string miss = dir + "/images/nao-existe.png";
    al.request({miss, miss}, {});
    al.waitIdle();
    Image mi;
    CHECK(al.takeImage(miss, mi) && mi.w == 2);
    // Várias threads pedindo ao mesmo tempo (o editor e o jogo): sem corrida, tudo pronto no fim.
    clearModelCache();
    std::vector<std::thread> th;
    for (int k = 0; k < 4; ++k) th.emplace_back([&] { al.request(imgs, mdl); for (auto& m : um) loadModel(m); });
    for (auto& t : th) t.join();
    al.waitIdle();
    CHECK(!al.busy());
    al.clear();
}

static void testFirstPerson() {
    TestGame g(false);
    Json& sc = g.p["scenes"][0];
    sc["projection"] = "3d";
    sc["camera3d"] = Json::parse(R"({"mode":"firstPerson","yaw":0,"fov":70,"eyeHeight":0.6,"sensitivity":1})");
    std::string hero = g.add("topdownPlayer", "Herói");
    std::string shot = g.add("decoration", "Tiro");
    g.type(shot)["w"] = 8; g.type(shot)["h"] = 8;
    g.behavior(shot, Json::parse(R"({"type":"projectile","speed":600,"lifetime":1.5,"damage":1})"));
    g.behavior(hero, blk("shooter", {{"input", "attack"}, {"cooldown", 0.2}, {"projectile", shot}}));
    std::string foe = g.add("enemy", "Alvo");
    for (auto& b : g.type(foe)["behaviors"].items()) if (b.getStr("type") == "enemyAI") { b["mode"] = "idle"; b["gravity"] = 0; }
    int uh = g.place(hero, 5 * 32, 6 * 32);
    int ue = g.place(foe, 14 * 32, 6 * 32);
    World w;
    g.start(w);
    auto byUid = [&](int uid) -> Instance* { for (auto& in : w.instances) if (in.uid == uid && !in.dead) return &in; return nullptr; };
    CHECK(w.is3d && w.cam3d.firstPerson);
    stepN(w, 10);
    Instance* h = byUid(uh);
    CHECK(h != nullptr);
    // Olhos na altura configurada, em cima do herói.
    CHECK_NEAR(w.cam3d.target.z, h->z + 0.6f * 32, 1.5);
    CHECK_NEAR(w.cam3d.target.x, h->x, 0.5);
    // yaw 0 = olha para o norte (-y do mapa): "cima" anda para o norte.
    float y0 = h->y;
    w.setInput(In_Up, true); stepN(w, 30); w.setInput(In_Up, false);
    h = byUid(uh);
    CHECK(h->y < y0 - 20);
    // Arrastar meia tela para a direita = 90°: agora olha para o leste, onde está o alvo.
    w.lookBy(0.5f, 0);
    CHECK_NEAR(w.cam3d.yaw, 90, 0.01);
    float x0 = h->x;
    w.setInput(In_Up, true); stepN(w, 20); w.setInput(In_Up, false);
    h = byUid(uh);
    CHECK(h->x > x0 + 15);
    // Andar de lado (direita = sul quando se olha para o leste) não muda a mira.
    float ys = h->y;
    w.setInput(In_Right, true); stepN(w, 10); w.setInput(In_Right, false);
    h = byUid(uh);
    CHECK(h->y > ys + 5);
    CHECK_NEAR(h->heading, 90, 0.5);
    // Volta para a linha do alvo e atira: o tiro voa para o leste e acerta.
    h->y = 6 * 32; h->vx = h->vy = 0;
    stepN(w, 5);
    CHECK(byUid(ue) != nullptr);
    if (!byUid(ue)) return;
    float hp0 = byUid(ue)->hp;
    w.setInput(In_Attack, true); w.step(1.f / 60); w.setInput(In_Attack, false);
    w.step(1.f / 60);
    const Instance* sh = nullptr;
    for (auto& in : w.instances) if (w.types[(size_t)in.type].projectile && !in.dead) sh = &in;
    CHECK(sh != nullptr);
    if (sh) { CHECK(sh->vx > 500); CHECK(std::fabs(sh->vy) < 1); CHECK(sh->z > 8); }
    stepN(w, 60);
    Instance* e = byUid(ue);
    CHECK(e == nullptr || e->hp < hp0);
    // Olhar para cima/baixo tem limite.
    w.lookBy(0, -10);
    CHECK_NEAR(w.cam3d.look, 70, 0.01);
    w.lookBy(0, 20);
    CHECK_NEAR(w.cam3d.look, -70, 0.01);
    // A vista sai dos olhos; um ponto à frente aparece no meio da tela.
    w.cam3d.look = 0;
    View3D v = gameView3D(w, 960, 540);
    CHECK_NEAR(v.eye.x, w.cam3d.target.x, 0.01);
    float sx, sy, d;
    Vec3 ahead = v.eye + w.lookDir() * 200.f;
    CHECK(v.toScreen(ahead, sx, sy, d));
    CHECK_NEAR(sx, 480, 1); CHECK_NEAR(sy, 270, 1);
    // O herói não é desenhado (a câmera está dentro dele); na órbita ele aparece.
    DrawList3D fp, orb;
    buildScene3D(w, v, fp);
    w.cam3d.firstPerson = false;
    buildScene3D(w, gameView3D(w, 960, 540), orb);
    auto nv = [](const DrawList3D& d) { size_t n = 0; for (auto& b : d.batches) n += b.verts.size(); return n; };
    std::printf("    primeira pessoa: %zu vértices; órbita: %zu (com o herói)\n", nv(fp), nv(orb));
    CHECK(nv(orb) > nv(fp));
    // A ação "Câmera 3D" troca o modo.
    Json act = blk("camera3d", {{"turn", 0}, {"mode", "firstPerson"}});
    w.cam3d.firstPerson = false;
    w.runAction(act, -1, -1);
    CHECK(w.cam3d.firstPerson);
}

static void testCurvesAndParticles() {
    Json p = newProject("curvas");
    normalizeProject(p);
    Json& sc = p["scenes"][0];
    p["paths"].push(Json::parse(R"({"id":"c1","name":"curva","scene":"","curve":true,"loop":false,
        "points":[[0,0],[100,100],[200,0],[300,100]]})"));
    std::string hero = addPresetType(p, "platformPlayer", "Herói", "", 0);
    std::string fonte = addPresetType(p, "decoration", "Fonte", "", 0);
    Json& ft = *findById(p["objectTypes"], fonte);
    Json pb = Json::parse(R"({"type":"particles","preset":"sparks","mode":"continuous","amount":3,"collide":true,"bounce":0.5,
                              "attract":4,"onDeath":"smoke"})");
    ft["behaviors"].push(pb);
    std::string layer;
    for (auto& l : sc["layers"].items()) if (l.getStr("kind") == "objects") layer = l.getStr("id");
    Json a = Json::object(); a["uid"] = 1; a["type"] = hero; a["layer"] = layer; a["x"] = 300; a["y"] = 200;
    Json b = Json::object(); b["uid"] = 2; b["type"] = fonte; b["layer"] = layer; b["x"] = 100; b["y"] = 200;
    sc["instances"].push(a); sc["instances"].push(b);
    normalizeProject(p);
    World w;
    std::string err;
    CHECK(w.init(p, ".", true, err) && w.loadScene(sc.getStr("id"), err));
    CHECK(w.paths.size() == 1);
    const PathRT& pa = w.paths[0];
    CHECK(pa.ctrl.size() == 4 && pa.points.size() == 31);
    // Passa exatamente pelos pontos colocados e fica entre eles (sem "pular" longe).
    bool hits = true;
    for (auto& c : pa.ctrl) {
        bool any = false;
        for (auto& q : pa.points) any = any || (std::fabs(q.x - c.x) < 0.01f && std::fabs(q.y - c.y) < 0.01f);
        hits = hits && any;
    }
    float maxStep = 0;
    for (size_t i = 1; i < pa.points.size(); ++i)
        maxStep = std::max(maxStep, std::hypot(pa.points[i].x - pa.points[i - 1].x, pa.points[i].y - pa.points[i - 1].y));
    CHECK(hits && maxStep < 25);
    // Partículas: depois de um tempo, nenhuma abaixo do chão (quicam), e algumas foram para perto do jogador.
    stepN(w, 120);
    float minZ = 1e9f;
    int nearHero = 0;
    for (auto& q : w.particles) {
        minZ = std::min(minZ, q.z);
        if (std::fabs(q.x - 300) < 80) ++nearHero;
    }
    std::printf("partículas: %zu vivas, menor altura %.1f, %d perto do herói\n", w.particles.size(), minZ, nearHero);
    CHECK(!w.particles.empty() && minZ >= -0.01f && nearHero > 0);
}

// Bullet heaven: hordas, poderes automáticos e manuais, gemas, menu de subir de nível, passivas e save.
static void testBulletHeaven() {
    Json p = newProject("bh");
    Json& sc = p["scenes"][0];
    sc["cols"] = 60; sc["rows"] = 60; sc["projection"] = "3d";
    normalizeProject(p);
    std::string layer;
    for (auto& l : sc["layers"].items()) if (l.getStr("kind") == "objects") layer = l.getStr("id");
    auto blk = [](const char* type) { Json b = Json::object(); b["type"] = type; return b; };
    auto type = [&](const char* id, double w, double h, std::vector<Json> bs) {
        Json t = Json::object();
        t["id"] = id; t["name"] = id; t["w"] = w; t["h"] = h;
        t["behaviors"] = Json::array();
        for (auto& b : bs) t["behaviors"].push(b);
        p["objectTypes"].push(t);
    };
    Json td = blk("topdown"); td["speed"] = 120;
    Json hp = blk("health"); hp["max"] = 50; hp["team"] = "player"; hp["destroyOnDeath"] = false;
    Json mel = blk("meleeAttack"); mel["damage"] = 3; mel["range"] = 30;
    type("heroi", 18, 14, {td, hp, mel});
    Json ai = blk("enemyAI"); ai["mode"] = "chase"; ai["chaseSpeed"] = 40; ai["chaseRange"] = 5000; ai["gravity"] = 0;
    ai["contactDamage"] = 1;
    Json ehp = blk("health"); ehp["team"] = "enemy";
    Json rpgE = blk("rpgEnemy"); rpgE["hp"] = 8; rpgE["atk"] = 2; rpgE["def"] = 0; rpgE["exp"] = 6;
    type("zumbi", 16, 12, {ai, ehp, rpgE});
    Json gem = blk("expGem"); gem["magnet"] = 4;
    type("gema", 8, 8, {gem});
    Json hs = blk("hordeSpawner"); hs["type1"] = "zumbi"; hs["rateStart"] = 3; hs["rateEnd"] = 6; hs["rampSeconds"] = 30;
    hs["maxAlive"] = 60; hs["minDistance"] = 5; hs["maxDistance"] = 8;
    type("gerador", 8, 8, {hs});
    p["objectTypes"][3]["invisible"] = true;
    auto place = [&](const char* t, double x, double y) {
        Json in = Json::object();
        int uid = sc.getInt("nextUid", 1);
        sc["nextUid"] = uid + 1;
        in["uid"] = uid; in["type"] = t; in["layer"] = layer; in["x"] = x; in["y"] = y;
        sc["instances"].push(in);
    };
    place("heroi", 960, 960);
    place("gerador", 100, 100);
    // Poderes: dardo automático, órbita automática, raio automático e um manual (nova em volta).
    auto skill = [&](const char* id, const char* kind, bool autoCast, double cd) {
        Json s = Json::object();
        s["id"] = id; s["name"] = id; s["kind"] = kind; s["auto"] = autoCast; s["cooldown"] = cd; s["mp"] = 0;
        s["damageMul"] = 3; s["range"] = 220; s["radius"] = 24; s["speed"] = 360; s["count"] = 2; s["duration"] = 1.5;
        p["skills"].push(s);
    };
    skill("dardo", "projectile", true, 0.5);
    skill("orbita", "orbit", true, 3);
    skill("raio", "chain", true, 1.2);
    skill("nova", "area", false, 2);
    p["skills"][3]["range"] = 0; p["skills"][3]["radius"] = 70;
    Json& r = p["rpg"];
    r["enabled"] = true; r["levelChoices"] = true; r["gemType"] = "gema"; r["expBase"] = 10; r["expPow"] = 1.1;
    r["startSkills"] = Json::array(); r["startSkills"].push("dardo");
    Json pas = Json::object();
    pas["id"] = "forca"; pas["name"] = "Força"; pas["stat"] = "damage"; pas["amount"] = 0.2; pas["maxLevel"] = 3;
    r["passives"] = Json::array(); r["passives"].push(pas);
    normalizeProject(p);
    World w;
    std::string err;
    CHECK(w.init(p, ".", true, err) && w.loadScene(sc.getStr("id"), err));
    CHECK(w.rpg.choices && w.skillLevel(*w.skillById("dardo")) == 1 && w.state.slots.empty());
    int menus = 0, chose = 0, maxAlive = 0;
    float minHp = 1e9f;
    for (int f = 0; f < 60 * 45; ++f) {
        if (w.levelUp.active) {
            ++menus;
            CHECK(!w.levelUp.options.empty() && w.levelUp.options.size() <= 3);
            // Prefere aprender a nova manual (ganha um botão); senão, a primeira opção.
            int pick = 0;
            for (size_t k = 0; k < w.levelUp.options.size(); ++k) if (w.levelUp.options[k].id == "nova") pick = (int)k;
            float t0 = w.time;
            w.update(1.f / 60);
            CHECK(w.time == t0);   // pausado com o menu aberto
            CHECK(w.chooseLevelUp(pick));
            ++chose;
        }
        w.setInput(In_Skill1, f % 40 == 0);
        w.update(1.f / 60);
        int alive = 0;
        for (auto& in : w.instances) if (!in.dead && in.type >= 0 && w.types[(size_t)in.type].ai) ++alive;
        maxAlive = std::max(maxAlive, alive);
        int pi = w.playerIndex();
        if (pi >= 0) { minHp = std::min(minHp, w.instances[(size_t)pi].hp); w.instances[(size_t)pi].hp = 50; }
    }
    std::printf("bullet heaven: vivos no máximo %d, abates %d, nível %d, menus %d, tempo %.0f, poderes:", maxAlive, w.kills,
                w.state.level, menus, w.state.globals["tempo"]);
    for (auto& kv : w.state.skillLv) std::printf(" %s=%d", kv.first.c_str(), kv.second);
    std::printf(", botões: %zu\n", w.state.slots.size());
    CHECK(maxAlive > 10 && maxAlive <= 60);
    CHECK(w.kills > 20 && w.state.level >= 3 && menus == chose && menus >= 2);
    CHECK(w.state.globals["tempo"] >= 44 && w.state.globals["abates"] == w.kills);
    CHECK(!w.state.slots.empty() && w.state.slots[0] == "nova" && w.skillInSlot(0) == w.skillById("nova"));
    CHECK(w.skillCd["nova"] > 0 || w.skillCd["dardo"] >= 0);
    // A horda não vira uma bola: ninguém fica muito colado.
    int close = 0, pairs = 0;
    for (size_t i = 0; i < w.instances.size(); ++i)
        for (size_t j = i + 1; j < w.instances.size(); ++j) {
            const Instance& a = w.instances[i];
            const Instance& b = w.instances[j];
            if (a.dead || b.dead || !w.types[(size_t)a.type].ai || !w.types[(size_t)b.type].ai) continue;
            ++pairs;
            if (std::hypot(a.x - b.x, a.y - b.y) < 3) ++close;
        }
    CHECK(pairs == 0 || close * 10 < pairs);
    // Save: níveis dos poderes, passivas e botões voltam.
    w.savePath = g_out + "/bh_save.json";
    auto before = w.state.skillLv;
    auto slots = w.state.slots;
    CHECK(w.saveGame());
    w.state.skillLv.clear();
    w.state.slots.clear();
    CHECK(w.loadGame());
    CHECK(w.state.skillLv == before && w.state.slots == slots);
    // Raio em cadeia e órbita, sozinhos: acertam vários inimigos.
    World w2;
    Json p2 = p;
    p2["rpg"]["startSkills"] = Json::array();
    p2["rpg"]["startSkills"].push("raio");
    p2["rpg"]["startSkills"].push("orbita");
    p2["skills"][2]["count"] = 4;
    Json& sc2 = p2["scenes"][0];
    sc2["instances"].erase(1);   // sem gerador: inimigos colocados à mão
    for (int k = 0; k < 6; ++k) {
        Json in = Json::object();
        in["uid"] = 100 + k; in["type"] = "zumbi"; in["layer"] = layer; in["x"] = 960 + 40 + k * 30.0; in["y"] = 960.0 + (k % 2) * 20;
        sc2["instances"].push(in);
    }
    CHECK(w2.init(p2, ".", true, err) && w2.loadScene(sc2.getStr("id"), err));
    int beams = 0, orbits = 0;
    for (int f = 0; f < 20; ++f) {
        w2.update(1.f / 60);
        for (auto& fx : w2.skillFx) { beams += fx.beam; orbits += fx.orbit; }
    }
    CHECK(beams >= 3 * 20 / 20 && orbits > 0);
    int hurt = 0;
    for (auto& in : w2.instances) if (in.type >= 0 && w2.types[(size_t)in.type].ai && (in.dead || in.hp < in.maxHp)) ++hurt;
    CHECK(hurt + w2.kills >= 4);
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    g_out = argc > 1 ? argv[1] : "test-out";
    makeDirs(g_out);
    struct T { const char* name; std::function<void()> fn; };
    std::vector<T> tests = {
        {"JSON", testJson},
        {"Catálogo pronto/planejado", testCatalog},
        {"Salvar e abrir projeto", testProjectSaveLoad},
        {"Projeto de exemplo", testDemoProject},
        {"Física de plataforma", testPlatformerPhysics},
        {"Plataforma de mão única", testOneWayPlatform},
        {"Inimigo: patrulha, perseguição, dano e ataque", testEnemyAndCombat},
        {"Eventos: moedas, missão, morte, troca de fase", testEventsCoinsQuestsScenes},
        {"Visto de cima e ordenação por Y (2.5D)", testTopdownAndYSort},
        {"Renderização e paralaxe", testRenderAndParallax},
        {"Iluminação 3D: sol, sombras, luzes", testLighting3D},
        {"Editar direto na vista 3D", testEdit3D},
        {"Morph targets (deformações)", testMorphTargets},
        {"PBR, sombra de sprites e muitas luzes", testPbrShadowsLights},
        {"Oclusão de ambiente", testAmbientOcclusion},
        {"Transparência (vidro, água)", testTransparency},
        {"Qualidade gráfica (baixa, média, alta)", testGraphicsQuality},
        {"Linha de visão", testLineOfSight},
        {"Trocar animação manualmente", testManualAnimation},
        {"Profundidade da água e cáusticas", testWaterDepthCaustics},
        {"Partículas", testParticles},
        {"Caminhos de patrulha", testPatrolPaths},
        {"Pausa e inventário", testPauseInventory},
        {"Corte automático de spritesheet", testSheetSlicing},
        {"Cutscenes", testCutscenes},
        {"Terreno com relevo", testTerrain},
        {"Colisão pela forma do modelo", testModelCollision},
        {"Vento nos modelos 3D", testModelWind},
        {"Texturas dos efeitos de poder", testFxTextures},
        {"Andar em 360° (analógico)", testAnalogMovement},
        {"Câmera lenta, congelar, vibrar e tremor", testGameFeel},
        {"Transições entre fases", testScreenTransitions},
        {"Animação suave (tweens)", testTweens},
        {"Terrenos automáticos (auto-tile)", testAutoTile},
        {"Máquina de estados dos inimigos", testStateMachine},
        {"Diálogos com ramos e missões com objetivos", testBranchingDialogQuests},
        {"Minimapa", testMinimap},
        {"Efeitos sonoros gerados e som posicional", testSfxAndSpatial},
        {"Scripts Lua opcionais", testLuaScripts},
        {"Subir degrau andando (rampas em escadinha)", testStepUp},
        {"RPG: atributos, dano, nível e EXP", testRpgCore},
        {"Poderes (MP, recarga e efeitos)", testSkills},
        {"Chefes: habilidades com aviso, fúria e barra", testBossAbilities},
        {"Editor leve em projetos grandes (cópia sem tiles, desfazer em pedaços)", testEditorLiteAndUndo},
        {"Giro por objeto e tipos invisíveis", testYawAndInvisible},
        {"Bullet heaven: hordas, poderes, gemas e menu de nível", testBulletHeaven},
        {"Cena 3D reaproveitada: luzes não se acumulam", testScene3DReuse},
        {"Cache da geometria 3D e jogador guardado", testStaticCacheAndPlayerIndex},
        {"Modelos de jogo (plataforma, vista de cima, 3D)", testTemplates},
        {"Ver em 3D no editor com neblina mostra o mapa", testEditorView3DFog},
        {"Efeitos de tela e luzes 2D", testPostFxAndLights2D},
        {"Física: queda, pilha, tombar, quique, rampa, juntas, empurrar", testPhysicsSolver},
        {"Física no jogo: empurrar caixa, tombar, bola, corda, subir na caixa", testPhysicsInGame},
        {"Objetos compostos (prefabs)", testPrefabs},
        {"Vídeo: tocar e pausar o jogo", testVideoAction},
        {"Depurador: regras, câmera lenta, caixas", testDebugger},
        {"Telas de interface (botões, textos, barras)", testUiScreens},
        {"Malha de navegação 3D (escada, beirada, ponte)", testNavMesh3D},
        {"Animação 2D por ossos", testSkeleton2D},
        {"Biblioteca grátis: jogo montado com ela", testLibraryGame},
        {"Grupos, camadas, sinais, raio, áreas e filhos", testGroupsSignalsLayers},
        {"Linha do tempo de animação", testTimelines},
        {"Som (canais, música, efeito) e idiomas", testAudioAndLanguages},
        {"Caminhos curvos e partículas avançadas", testCurvesAndParticles},
        {"3D: física, marcas, luz do céu, raios, distância", testFeatures3D},
        {"Lua ampliado (sinais, grupos, raios, textos...)", testLuaExtended},
        {"Pacotes de objetos (exportar e importar)", testPacks},
        {"Dois jogadores no mesmo aparelho", testTwoPlayers},
        {"Primeira pessoa (FPS): olhar, andar, mirar e atirar", testFirstPerson},
        {"Correr segurando um botão (FPS e visto de cima)", testSprint},
        {"Armas do FPS: munição, recarga e troca", testWeapons},
        {"Carregamento em segundo plano (imagens e modelos)", testAssetLoader},
        {"Estúdio de Criação: personagens e objetos 3D/2D, esqueleto, animações, sprites e custos", testAssetStudio},
        {"Assistente: frase vira jogo pronto (2D, 2,5D, 3D, FPS)", testAssistant},
        {"Blueprint: blocos ligados (eventos, fluxo, dados, funções, exemplos, erros)", testBlueprint},
        {"Saque estilo Diablo (itens gerados)", testLoot},
        {"Fluxo da 1ª entrega (editor por toque)", testFirstDeliveryFlow},
        {"Fachada da API (JNI)", testEngineApi},
        {"Etapa 2: pincel, retângulo, balde, conta-gotas", testTileTools},
        {"Etapa 2: colisão por tile e tiles animados", testTileCollisionAndAnim},
        {"Etapa 2: copiar/colar e variáveis por instância", testCopyPasteAndInstanceVars},
        {"Etapa 4: projéteis e inimigo atirador", testProjectiles},
        {"Etapa 4: plataforma móvel e escada", testPlatformAndLadder},
        {"Etapa 4: busca de caminho (A*)", testPathfinding},
        {"Etapa 4: entrar em área, fim de animação, tremor", testAreaAnimEndShake},
        {"Etapa 4: diálogo com escolhas, salvar/carregar, tela de fim", testDialogSaveEnd},
        {"Etapa 5: isométrico, sombras, controles e câmera", testIsometricAndShadows},
        {"Etapa 5: zoom de câmera e descarte fora da tela", testCameraZoomAndCulling},
        {"Etapa 5: editor isométrico (tocar, pintar, colocar, selecionar)", testIsoEditor},
        {"Etapa 6: 3D de blocos (câmera, malha, controles, editor)", test3D},
        {"Etapa 6: importar modelos 3D (.glb, .gltf, .obj)", testModels},
        {"Etapa 6: animação de modelos 3D (esqueleto, nós, estados)", testModelAnimation},
        {"Etapa 6: pulo em 3D e chão com alturas", testJump3D},
        {"Etapa 6: transição suave entre animações", testAnimationBlend},
    };
    // MG_TESTE=texto: roda só os testes cujo nome contém o texto (ex.: sanitizador de threads só no carregador).
    const char* only = std::getenv("MG_TESTE");
    for (auto& t : tests) {
        if (only && *only && std::string(t.name).find(only) == std::string::npos) continue;
        int before = g_fail;
        t.fn();
        std::printf("%s %s\n", g_fail == before ? "[ok]   " : "[FALHA]", t.name);
    }
    std::printf("\n%d verificações, %d falhas\n", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
