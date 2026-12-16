// EngineApi.h - fachada única usada pela ponte JNI (e pelos testes).
// Todas as funções são protegidas por um mutex: a interface Android chama da thread
// principal e o GLSurfaceView desenha na thread GL.
// Troca de dados com Java é feita por strings JSON para manter a ponte JNI pequena.
#pragma once
#include <chrono>
#include <mutex>
#include <string>

#include "../editor/Editor.h"
#include "../render/DrawList.h"
#include "../render/GLRenderer.h"

namespace mg {

class EngineApi {
public:
    static EngineApi& get();

    std::string createProject(const std::string& dir, const std::string& name);
    std::string createDemo(const std::string& dir);
    std::string createTemplate(const std::string& dir, const std::string& kind, const std::string& name);
    // Assistente: frase -> plano JSON (com "summary" e "files": arquivos da biblioteca a copiar antes de criar).
    std::string assistantPlan(const std::string& text, const std::string& defaultStyle);
    // Cria o jogo do plano em dir (exemplo + arquivos do plano já copiados) e o abre no editor. "" = ok.
    std::string createAssistant(const std::string& dir, const std::string& planJson, const std::string& name);
    std::string openProject(const std::string& dir);
    std::string saveProject();
    std::string getProject();
    std::string getProjectLite();   // sem tiles nem relevo (painéis do editor); setProject recoloca
    std::string setProject(const std::string& json);
    std::string catalogJson();
    // Blueprint: blocos e categorias; conferência de um blueprint (com a lista de todos, para as funções)
    // contra os tipos/fases/sons do projeto aberto; exemplos prontos para o projeto aberto.
    std::string blueprintCatalog();
    std::string blueprintCheck(const std::string& bpJson, const std::string& allJson);
    std::string blueprintExamples();
    std::string blueprintRepair(const std::string& bpJson);   // {blueprint, fixes}
    // Estúdio de Criação (personagens, criaturas, armas, cenário em 3D/2D). Pedido JSON {"acao": ...}:
    // catalogo, plano, normalizar, variar, gerar (modelo + prévia em pasta temporária), previa, spritesheet,
    // importar (no projeto aberto, com desfazer), autorig, exportar (glb|gltf|obj|png), historico, perfil,
    // provedores, estimar, orcamento, gastar, cores. Resposta JSON ({"erro": "..."} quando falha).
    std::string studio(const std::string& json);
    std::string command(const std::string& json);
    void touch(int action, int id, float x, float y);

    // Thread GL
    std::string surfaceCreated();
    void surfaceChanged(int w, int h, float density);
    void drawFrame();
    // Sem GPU (testes): monta a DrawList do quadro atual.
    void buildFrame(DrawList& out, float dt);
    // Igual, para o modo 3D (retorna false se o quadro atual é 2D).
    bool buildFrame3D(DrawList3D& out, float dt);

    std::string startPlay(const std::string& sceneId);
    void stopPlay();
    void setInput(const std::string& action, bool down);
    void setAxis(float x, float y);
    std::string pollGame();
    // Comandos do jogo em andamento (JSON): {"cmd":"dialog","choice":n|-1}, {"cmd":"load"},
    // {"cmd":"restart"}, {"cmd":"save"}, {"cmd":"hasSave"}. setSavePath vale para os próximos jogos.
    std::string gameCommand(const std::string& json);
    std::string imageInfo(const std::string& path);

    Editor& editor() { return editor_; }

private:
    std::mutex m_;
    Editor editor_;
    GLRenderer gl_;
    DrawList list_;
    DrawList3D list3d_;
    int w_ = 1, h_ = 1;
    float density_ = 1;
    bool hasLast_ = false;
    // Carregamento em segundo plano da fase (AssetLoader): o jogo espera, mostrando a barra, até as imagens e
    // modelos da fase estarem prontos.
    int loadSerial_ = -1;
    bool loading_ = false;
    float loadingT_ = 0, loadingShown_ = 0;
    bool loadingFrame(float dt);
    std::chrono::steady_clock::time_point last_;
    std::string savePath_;
    // Desempenho (média móvel): intervalo entre quadros e tempo gasto montando + desenhando.
    float frameMs_ = 16.7f, workMs_ = 0;
};

} // namespace mg
