// bench3d.cpp - mede o custo por quadro (CPU) de fases 3D reais: lógica + montagem da cena 3D
// (blocos, modelos animados, luzes, transparentes). Sem GPU: no tablet use o contador de FPS.
// Uso: engine_bench3d <pasta do projeto> [quadros]
#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "game/Project.h"
#include "game/World.h"
#include "render/Scene3D.h"

using namespace mg;
using Clock = std::chrono::steady_clock;

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "uso: %s <projeto> [quadros]\n", argv[0]); return 2; }
    int steps = argc > 2 ? std::atoi(argv[2]) : 300;
    Json p;
    std::string err;
    if (!loadProject(argv[1], p, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    for (size_t s = 0; s < p["scenes"].size(); ++s) {
        const Json& sc = p["scenes"][s];
        if (sc.getStr("projection") != "3d") continue;
        for (int q = 0; q <= 2; q += 2) {
            setGraphicsQuality(q);
            World w;
            if (!w.init(p, argv[1], true, err) || !w.loadScene(sc.getStr("id"), err)) {
                std::fprintf(stderr, "%s\n", err.c_str());
                return 1;
            }
            w.setViewport(1920, 1200);
            w.setInput(In_Right, true);
            DrawList3D dl;
            double stepMs = 0, drawMs = 0, worst = 0;
            size_t tris = 0, batches = 0;
            for (int i = 0; i < steps; ++i) {
                if (i == steps / 3) { w.setInput(In_Right, false); w.setInput(In_Down, true); }
                auto t0 = Clock::now();
                w.update(1.f / 60);
                auto t1 = Clock::now();
                View3D v = makeView3D(w.cam3d.target + w.cam3d.shake, w.cam3d.yaw, w.cam3d.pitch, w.cam3d.distance, w.cam3d.fov,
                                      1920, 1200);
                buildScene3D(w, v, dl);
                auto t2 = Clock::now();
                double a = std::chrono::duration<double, std::milli>(t1 - t0).count();
                double b = std::chrono::duration<double, std::milli>(t2 - t1).count();
                stepMs += a;
                drawMs += b;
                if (i > 2 && a + b > worst) worst = a + b;
                tris += dl.triangles();
                batches += dl.batches.size();
            }
            std::printf("%-28s q=%d  lógica %6.3f ms  cena 3D %6.3f ms  pior %6.2f ms  triângulos %7zu  lotes %4zu\n",
                        sc.getStr("name").c_str(), q, stepMs / steps, drawMs / steps, worst, tris / (size_t)steps,
                        batches / (size_t)steps);
        }
    }
    return 0;
}
