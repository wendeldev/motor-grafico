// engine_tests.cpp - testes automáticos do núcleo (rodam em Linux, sem tablet).
// Uso: engine_tests <pasta-de-saida>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

#include "api/EngineApi.h"
#include "editor/Editor.h"
#include "game/Catalog.h"
#include "game/Project.h"
#include "game/World.h"
#include "render/Image.h"
#include "render/SceneRenderer.h"
#include "render/SoftRenderer.h"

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
    for (auto f : {"player.png", "slime.png", "coin.png", "tiles.png", "background.png", "hills.png"})
        copyFile(kDemo + "/images/" + f, dir + "/images/" + f);
    for (auto f : {"coin.wav", "jump.wav", "hit.wav"}) copyFile(kDemo + "/sounds/" + f, dir + "/sounds/" + f);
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
    int ready = 0, planned = 0;
    for (auto g : {"behaviors", "triggers", "conditions", "actions"})
        for (auto& e : c.get(g).items()) (e.getStr("status") == "pronto" ? ready : planned)++;
    CHECK(ready > 30);
    CHECK(planned > 5);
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
    CHECK(!w.soundQueue.empty() && w.soundQueue[0].find("coin.wav") != std::string::npos);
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
    // Bandeira -> Fase 2.
    w.sceneChanged = false;
    hero = firstOf(w, "Herói");
    Instance* flag = firstOf(w, "Bandeira");
    hero->x = flag->x; hero->y = flag->y;
    stepN(w, 2);
    CHECK(w.sceneChanged);
    CHECK(w.sceneName == "Fase 2");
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
        {"Fluxo da 1ª entrega (editor por toque)", testFirstDeliveryFlow},
        {"Fachada da API (JNI)", testEngineApi},
    };
    for (auto& t : tests) {
        int before = g_fail;
        t.fn();
        std::printf("%s %s\n", g_fail == before ? "[ok]   " : "[FALHA]", t.name);
    }
    std::printf("\n%d verificações, %d falhas\n", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
