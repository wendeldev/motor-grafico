// bench.cpp - mede o custo por quadro da engine em fases grandes (CPU, sem GPU).
// Uso: engine_bench  (compile em Release: cmake -DCMAKE_BUILD_TYPE=Release)
// Os números do tablet serão diferentes: use o contador de FPS do modo Jogar para medir lá.
#include <chrono>
#include <cstdio>

#include "game/Catalog.h"
#include "game/Project.h"
#include "game/World.h"
#include "render/SceneRenderer.h"

using namespace mg;
using Clock = std::chrono::steady_clock;

static Json blk(const char* type, std::initializer_list<std::pair<const char*, Json>> kv) {
    Json b = Json::object();
    b["type"] = type;
    for (auto& e : kv) b[e.first] = e.second;
    return b;
}

static void place(Json& sc, const std::string& type, const std::string& layer, double x, double y) {
    Json in = Json::object();
    int uid = sc.getInt("nextUid");
    sc["nextUid"] = uid + 1;
    in["uid"] = uid; in["type"] = type; in["layer"] = layer; in["x"] = x; in["y"] = y;
    sc["instances"].push(in);
}

static void run(const char* name, Json p, int steps) {
    normalizeProject(p);
    World w;
    std::string err;
    w.init(p, "", true, err);
    w.setViewport(1920, 1200);
    w.loadScene(p["scenes"][0].getStr("id"), err);
    w.setInput(In_Right, true);
    double stepMs = 0, drawMs = 0, worstMs = 0;
    size_t quads = 0;
    DrawList dl;
    RenderOptions opt;
    for (int i = 0; i < steps; ++i) {
        auto t0 = Clock::now();
        w.step(1.f / 60);
        auto t1 = Clock::now();
        buildSceneDrawList(w, w.camera, 1920, 1200, opt, dl);
        auto t2 = Clock::now();
        double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        stepMs += ms;
        if (i > 0 && ms > worstMs) worstMs = ms;
        drawMs += std::chrono::duration<double, std::milli>(t2 - t1).count();
        quads += dl.quads.size();
    }
    std::printf("%-40s objetos: %4zu  lógica: %6.3f ms (pior quadro %6.3f)  montar quadro: %6.3f ms  quads: %5zu\n",
                name, w.instances.size(), stepMs / steps, worstMs, drawMs / steps, quads / (size_t)steps);
}

int main() {
    // 1) Plataforma: mapa 300x40, 400 inimigos patrulhando, 400 moedas, regras de contato.
    {
        Json p = newProject("bench");
        Json& sc = p["scenes"][0];
        sc["cols"] = 300; sc["rows"] = 40;
        normalizeProject(p);
        std::string layer = sc["layers"][2].getStr("id");
        for (int c = 0; c < 300; ++c) {
            sc["layers"][1]["tiles"][(size_t)(38 * 300 + c)] = 0;
            if (c % 7 < 4) sc["layers"][1]["tiles"][(size_t)(30 * 300 + c)] = 0;
        }
        std::string hero = addPresetType(p, "platformPlayer", "Herói", "", 0);
        std::string enemy = addPresetType(p, "enemy", "Inimigo", "", 0);
        std::string coin = addPresetType(p, "collectible", "Moeda", "", 0);
        place(sc, hero, layer, 100, 38 * 32);
        for (int i = 0; i < 400; ++i) place(sc, enemy, layer, 200 + i * 23.0, (i % 2 ? 38 : 30) * 32);
        for (int i = 0; i < 400; ++i) place(sc, coin, layer, 150 + i * 23.0, 36 * 32);
        Json r = Json::object();
        r["id"] = "ev1"; r["name"] = "moeda"; r["enabled"] = true; r["scene"] = "";
        r["trigger"] = blk("collision", {{"a", hero}, {"b", coin}});
        r["conditions"] = Json::array();
        r["actions"] = Json::array();
        r["actions"].push(blk("destroy", {{"target", "other"}}));
        p["events"].push(r);
        run("plataforma 300x40, 800 objetos", p, 600);
    }
    // 2) Isométrico 64x64 com 200 inimigos usando busca de caminho.
    {
        Json p = newProject("bench-iso");
        Json& sc = p["scenes"][0];
        sc["cols"] = 64; sc["rows"] = 64; sc["projection"] = "iso";
        normalizeProject(p);
        std::string layer = sc["layers"][2].getStr("id");
        for (int i = 0; i < 64 * 64; ++i) sc["layers"][1]["tiles"][(size_t)i] = (i % 64 == 20 && i / 64 < 50) ? 0 : -1;
        sc["layers"][1]["solid"] = true;
        std::string hero = addPresetType(p, "topdownPlayer", "Herói", "", 0);
        std::string ghost = addPresetType(p, "enemy", "Fantasma", "", 0);
        Json& ai = (*findById(p["objectTypes"], ghost))["behaviors"][0];
        ai["gravity"] = 0; ai["mode"] = "chase"; ai["chaseRange"] = 5000; ai["pathfinding"] = true; ai["contactDamage"] = 0;
        place(sc, hero, layer, 40 * 32, 10 * 32);
        for (int i = 0; i < 200; ++i) place(sc, ghost, layer, (2 + i % 15) * 32, (2 + i / 15 * 4) * 32);
        run("isométrico 64x64, 200 inimigos com A*", p, 300);
    }
    return 0;
}
