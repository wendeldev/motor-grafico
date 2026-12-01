// Editor.h - lógica do editor visual (independente de Android).
//
// O app Android só repassa toques e comandos; toda a edição do mapa (pintar tiles,
// apagar, colocar/arrastar objetos, pan/zoom com dois dedos, desfazer) acontece aqui,
// o que permite testar o editor em Linux sem tablet.
#pragma once
#include <chrono>
#include <memory>
#include <string>
#include <vector>

#include "../core/Json.h"
#include "../game/World.h"
#include "../render/DrawList.h"
#include "../render/DrawList3D.h"
#include "../render/Scene3D.h"

namespace mg {

enum class Tool { Select, Paint, Erase, Place, Pan, Fill, Rect, Pick, Path, Sculpt };

enum TouchAction { Touch_Down = 0, Touch_Move = 1, Touch_Up = 2, Touch_Cancel = 3 };

// Terreno automático: tile escolhido pela máscara dos vizinhos (1 = cima, 2 = direita, 4 = baixo, 8 = esquerda).
// kind "3x3": 9 tiles (linha a linha: cantos, bordas e centro); "16": um tile por máscara.
int autoTilePick(const std::string& kind, const Json& tiles, int mask);

class Editor {
public:
    Editor();

    // ---- projeto
    bool createProject(const std::string& dir, const std::string& name, std::string& err);
    bool createDemo(const std::string& dir, std::string& err);
    bool createTemplate(const std::string& dir, const std::string& kind, const std::string& name, std::string& err);
    bool openProject(const std::string& dir, std::string& err);
    bool save(std::string& err);
    bool hasProject() const { return !dir_.empty(); }
    const Json& project() const { return proj_; }
    // Testes: quantos passos de desfazer e quantas fases guardadas são diferentes (o resto é compartilhado).
    size_t undoCount() const { return undo_.size(); }
    size_t undoDistinctScenes() const;
    const std::string& dir() const { return dir_; }
    // Substitui o projeto inteiro (edição feita pelos painéis do app). Entra no desfazer.
    bool setProjectJson(const std::string& json, std::string& err);
    // Cópia leve para os painéis do app: sem os tiles das camadas e o relevo (as partes grandes que os painéis
    // não usam), marcada com "__lite". setProjectJson recoloca essas partes a partir do projeto atual.
    std::string projectLiteJson() const;

    // ---- comandos do editor (JSON in/out, ver Editor.cpp para a lista)
    Json command(const Json& cmd);

    // ---- toque e visualização
    void setViewport(int w, int h, float density);
    void touch(int action, int pointerId, float x, float y);
    void buildDrawList(DrawList& out);
    // Modo 3D: jogo numa fase 3D, ou pré-visualização "Ver em 3D" no editor.
    bool wants3D();
    void buildDrawList3D(DrawList3D& out);

    // ---- modo jogar
    bool startPlay(const std::string& sceneId, std::string& err);
    void stopPlay();
    World* play() { return play_.get(); }

    // A textura de alguma imagem pode ter mudado (reimportação): o renderer deve recarregar.
    bool takeTexturesDirty() { bool d = texturesDirty_; texturesDirty_ = false; return d; }

    // Estado (para testes e para a interface)
    Tool tool() const { return tool_; }
    const std::string& sceneId() const { return sceneId_; }
    int selectedUid() const { return selected_; }
    const Camera2D& camera() const { return cam_; }
    Json state() const;
    World& preview();
    // Tela -> plano de desenho (onde vive a câmera) -> mapa (projeção isométrica desfeita).
    Vec2 screenToPlane(float x, float y) const { return {cam_.x + x / cam_.scale, cam_.y + y / cam_.scale}; }
    Vec2 screenToWorld(float x, float y) const {
        if (edit3d_) return const_cast<Editor*>(this)->pick3D(x, y);
        Vec2 p = screenToPlane(x, y);
        return iso_ ? isoWorld_.unproject(p.x, p.y) : p;
    }
    // Vista 3D do editor: câmera em órbita atual, e o ponto do mapa sob um pixel da tela (o raio
    // para no topo dos blocos da camada ativa, ou no chão/altura do que há embaixo numa camada de objetos).
    View3D editView3D();
    Vec2 pick3D(float sx, float sy);
    int hitInstance3D(float sx, float sy);

private:
    Json* sceneJson();
    Json* layerJson();
    Json* instanceJson(int uid);
    void markChanged();
    // Desfazer: o projeto guardado em pedaços (o resto e cada fase), reaproveitando os pedaços que não mudaram
    // entre um passo e outro. Tocar no mapa só copia a fase que está sendo editada.
    struct Snapshot {
        std::shared_ptr<const std::string> rest;                       // projeto sem "scenes"
        std::vector<std::shared_ptr<const std::string>> scenes;        // cada fase, em ordem
        size_t scenesPos = 0;                                           // posição da chave "scenes" (mantém a ordem)
        bool empty() const { return !rest; }
    };
    Snapshot snapshot();
    void pushUndo(Snapshot snapshot);
    void restore(const Snapshot& snapshot);
    // Cache dos pedaços do estado atual: válido enquanto changes_ == cleanChanges_ (mais as fases editadas
    // por traços, que ficam em strokeScenes_).
    std::shared_ptr<const std::string> restCache_;
    std::vector<std::pair<std::string, std::shared_ptr<const std::string>>> sceneCache_;
    int cleanChanges_ = -1;
    std::vector<std::string> strokeScenes_;
    void validateSelection();
    void centerView();
    int hitInstance(float wx, float wy);
    bool paintAt(float wx, float wy, int value);
    bool paintBrush(float wx, float wy, int value);
    bool fillAt(float wx, float wy);
    bool cellAt(float wx, float wy, int& c, int& r);
    int tileAt(int c, int r);
    void paintLine(float x0, float y0, float x1, float y1, int value);
    bool eraseAt(float wx, float wy);
    int placeAt(float wx, float wy);
    void moveSelectedTo(float wx, float wy);
    void beginStroke(float x, float y);
    void continueStroke(float x, float y);
    void endStroke();
    int objectLayerIndex();

    Json proj_;
    std::string dir_;
    World preview_;
    bool previewDirty_ = true;
    std::unique_ptr<World> play_;

    std::string sceneId_;
    int layer_ = 0;
    int tile_ = 0;
    std::string terrain_;   // terreno automático escolhido na paleta ("" = tile a tile)
    const Json* terrainDef();
    bool terrainMember(const Json& def, int tile) const;
    void retile(int c, int r, const Json& def);
    std::string placeType_;
    Tool tool_ = Tool::Select;
    int selected_ = -1;
    bool grid_ = true, snap_ = true, hitboxes_ = true, dim_ = false;
    int brush_ = 1;                       // tamanho do pincel (1..5 tiles)
    bool navmesh_ = false;                // "Ver em 3D": mostra a malha de navegação (onde os inimigos andam)
    bool view3d_ = false;                 // "Ver em 3D" (só fases 3D): edição com raios; órbita com 2 dedos ou Mover
    bool edit3d_ = false;                 // toque atual está na vista 3D
    float tapSX_ = 0, tapSY_ = 0, lastSX_ = 0, lastSY_ = 0, pinchMidX_ = 0, pinchMidY_ = 0;
    float orbitYaw_ = 0, orbitPitch_ = 50, orbitDist_ = 0;   // 0 = usa a da fase
    void orbit3D(float dx, float dy);
    bool rectActive_ = false;             // ferramenta Retângulo arrastando
    int rectC0_ = 0, rectR0_ = 0, rectC1_ = 0, rectR1_ = 0;
    Json clipboard_;                      // objeto copiado
    std::string pathId_;                  // caminho ativo (ferramenta Caminho)
    int dragPoint_ = -1;                  // ponto do caminho sendo arrastado
    // Relevo: 0 subir, 1 descer, 2 suavizar, 3 nivelar; raio (tiles) e força (tiles por toque).
    int sculptMode_ = 0;
    float sculptRadius_ = 2.5f, sculptStrength_ = 0.15f, flattenTo_ = 0;
    void sculptAt(float wx, float wy);
    Json* pathJson();
    int pathPointNear(float sx, float sy, Vec2 world);
    std::chrono::steady_clock::time_point t0_ = std::chrono::steady_clock::now();

    Camera2D cam_;
    int vw_ = 960, vh_ = 540;
    float density_ = 1;
    bool viewInit_ = false;

    struct Pointer { int id; float x, y; };
    std::vector<Pointer> ptrs_;
    bool stroke_ = false, strokeModified_ = false, pinch_ = false, panning_ = false, blocked_ = false;
    std::chrono::steady_clock::time_point strokeStart_;
    Snapshot strokeSnapshot_;
    float lastX_ = 0, lastY_ = 0;
    float lastPX_ = 0, lastPY_ = 0;   // último ponto no plano de desenho (pan)
    bool iso_ = false;
    World isoWorld_;                  // só para as funções de projeção (cols/rows/tileSize)
    void syncProjection();
    float dragDX_ = 0, dragDY_ = 0;
    float pinchDist0_ = 1, pinchScale0_ = 1;
    Vec2 pinchWorld_;

    std::vector<Snapshot> undo_, redo_;
    int changes_ = 0, savedChanges_ = 0;
    bool texturesDirty_ = false;
};

} // namespace mg
