// main.cpp (Web) - o jogo exportado rodando no navegador (WebGL 1 = OpenGL ES 2.0, o mesmo renderer do app).
// O projeto vem num pacote de dados (file_packager) montado em /game; o progresso fica em /save (IndexedDB).
// A página (shell.html) cuida do teclado, toque, controles, sons (Web Audio), mensagens e diálogos lendo mg_poll().
#include <emscripten.h>
#include <emscripten/html5.h>

#include <cstdio>
#include <string>

#include "api/EngineApi.h"

using mg::EngineApi;

namespace {
int g_w = 0, g_h = 0;   // 0 = o primeiro quadro ajusta o canvas ao tamanho da página
bool g_started = false;

void frame() {
    double cw = 0, ch = 0;
    emscripten_get_element_css_size("#canvas", &cw, &ch);
    double dpr = emscripten_get_device_pixel_ratio();
    int w = (int)(cw * dpr), h = (int)(ch * dpr);
    if (w > 0 && h > 0 && (w != g_w || h != g_h)) {
        g_w = w;
        g_h = h;
        emscripten_set_canvas_element_size("#canvas", w, h);
        EngineApi::get().surfaceChanged(w, h, (float)dpr);
    }
    if (g_started) EngineApi::get().drawFrame();
}
}  // namespace

extern "C" {
EMSCRIPTEN_KEEPALIVE void mg_input(const char* action, int down) { EngineApi::get().setInput(action, down != 0); }
EMSCRIPTEN_KEEPALIVE void mg_axis(float x, float y) { EngineApi::get().setAxis(x, y); }
EMSCRIPTEN_KEEPALIVE void mg_touch(int action, int id, float x, float y) { EngineApi::get().touch(action, id, x, y); }
EMSCRIPTEN_KEEPALIVE const char* mg_poll() {
    static std::string s;
    s = EngineApi::get().pollGame();
    return s.c_str();
}
EMSCRIPTEN_KEEPALIVE const char* mg_command(const char* json) {
    static std::string s;
    s = EngineApi::get().gameCommand(json);
    return s.c_str();
}
EMSCRIPTEN_KEEPALIVE const char* mg_project() {
    static std::string s;
    s = EngineApi::get().getProject();
    return s.c_str();
}
// Chamado pela página depois de montar o /save (IndexedDB): abre o projeto e começa o jogo.
EMSCRIPTEN_KEEPALIVE int mg_start(const char* scene) {
    EngineApi& api = EngineApi::get();
    std::string err = api.openProject("/game");
    if (!err.empty()) {
        std::printf("Erro ao abrir o jogo: %s\n", err.c_str());
        return 0;
    }
    api.gameCommand("{\"cmd\":\"setSavePath\",\"path\":\"/save/progresso.json\"}");
    err = api.startPlay(scene ? scene : "");
    if (!err.empty()) {
        std::printf("Erro ao começar: %s\n", err.c_str());
        return 0;
    }
    g_started = true;
    return 1;
}
}

int main() {
    EmscriptenWebGLContextAttributes at;
    emscripten_webgl_init_context_attributes(&at);
    at.majorVersion = 1;
    at.alpha = false;
    at.depth = true;
    at.stencil = true;     // sombras das luzes 2D
    at.antialias = true;
    at.preserveDrawingBuffer = false;
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE ctx = emscripten_webgl_create_context("#canvas", &at);
    if (ctx <= 0) {
        std::printf("Este navegador não tem WebGL.\n");
        return 1;
    }
    emscripten_webgl_make_context_current(ctx);
    // Extensões que o renderer usa quando existem (índices de 32 bits, profundidade em textura, mipmaps de cubo...).
    for (const char* e : {"OES_element_index_uint", "OES_standard_derivatives", "WEBGL_depth_texture", "OES_texture_float",
                          "OES_texture_half_float", "EXT_shader_texture_lod"})
        emscripten_webgl_enable_extension(ctx, e);
    EngineApi::get().surfaceCreated();
    EngineApi::get().surfaceChanged(960, 540, 1);
    emscripten_set_main_loop(frame, 0, false);
    return 0;
}
