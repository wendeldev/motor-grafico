#include "Editor.h"
#include "../render/Image.h"

#include <algorithm>
#include <cmath>

#include "../audio/Sfx.h"
#include "../script/Script.h"
#include "../game/Pack.h"
#include "../game/Project.h"
#include "../render/Model3D.h"
#include "../render/Scene3D.h"
#include "../render/SceneRenderer.h"

namespace mg {

static const size_t kMaxUndo = 60;
static const int kCancelStrokeMs = 300;  // segundo dedo antes disso cancela o traço (era um pinça)

Editor::Editor() { proj_ = Json::object(); }

// ------------------------------------------------------------------ projeto

bool Editor::createProject(const std::string& dir, const std::string& name, std::string& err) {
    Json p = newProject(name);
    if (!saveProject(dir, p, err)) return false;
    makeDirs(joinPath(dir, "images"));
    makeDirs(joinPath(dir, "sounds"));
    return openProject(dir, err);
}

bool Editor::createDemo(const std::string& dir, std::string& err) {
    if (!createDemoProject(dir, err)) return false;
    return openProject(dir, err);
}

bool Editor::createTemplate(const std::string& dir, const std::string& kind, const std::string& name, std::string& err) {
    if (!createTemplateProject(dir, kind, name, err)) return false;
    return openProject(dir, err);
}

bool Editor::openProject(const std::string& dir, std::string& err) {
    Json p;
    if (!loadProject(dir, p, err)) return false;
    stopPlay();
    proj_ = std::move(p);
    dir_ = dir;
    sceneId_ = proj_["settings"].getStr("startScene");
    layer_ = 0;
    tile_ = 0;
    selected_ = -1;
    placeType_ = proj_["objectTypes"].size() ? proj_["objectTypes"][0].getStr("id") : "";
    undo_.clear();
    redo_.clear();
    changes_ = savedChanges_ = 0;
    previewDirty_ = true;
    texturesDirty_ = true;
    viewInit_ = false;
    // Começa numa camada útil: a primeira de tiles.
    if (Json* s = sceneJson()) {
        for (size_t i = 0; i < s->get("layers").size(); ++i)
            if ((*s)["layers"][i].getStr("kind") == "tiles") { layer_ = (int)i; break; }
    }
    return true;
}

bool Editor::save(std::string& err) {
    if (dir_.empty()) { err = "Nenhum projeto aberto"; return false; }
    if (!saveProject(dir_, proj_, err)) return false;
    savedChanges_ = changes_;
    return true;
}

std::string Editor::projectLiteJson() const {
    Json out = Json::object();
    for (auto& m : proj_.members()) {
        if (m.first != "scenes") { out[m.first] = m.second; continue; }
        Json scenes = Json::array();
        for (auto& sc : m.second.items()) {
            Json s = Json::object();
            for (auto& sm : sc.members()) {
                if (sm.first == "terrainH") continue;
                if (sm.first != "layers") { s[sm.first] = sm.second; continue; }
                Json layers = Json::array();
                for (auto& l : sm.second.items()) {
                    Json lj = Json::object();
                    for (auto& lm : l.members()) if (lm.first != "tiles") lj[lm.first] = lm.second;
                    layers.push(std::move(lj));
                }
                s["layers"] = std::move(layers);
            }
            s["__src"] = sc.getStr("id");   // fase de origem (para recolocar os tiles mesmo se o painel duplicar a fase)
            scenes.push(std::move(s));
        }
        out["scenes"] = std::move(scenes);
    }
    out["__lite"] = true;
    return out.dump();
}

bool Editor::setProjectJson(const std::string& json, std::string& err) {
    Json p = Json::parse(json, &err);
    if (!err.empty() || !p.isObject()) {
        if (err.empty()) err = "JSON inválido";
        return false;
    }
    if (p.getBool("__lite", false)) {
        // Veio da cópia leve: recoloca tiles e relevo das fases e camadas que já existem (pelo id).
        Json lite = Json::object();
        for (auto& m : p.members()) if (m.first != "__lite") lite[m.first] = std::move(m.second);
        p = std::move(lite);
        for (auto& sc : p["scenes"].items()) {
            std::string src = sc.getStr("__src", sc.getStr("id"));
            if (sc.has("__src")) {
                Json clean = Json::object();
                for (auto& m : sc.members()) if (m.first != "__src") clean[m.first] = std::move(m.second);
                sc = std::move(clean);
            }
            const Json* cur = findById(proj_.get("scenes"), src);
            if (!cur) continue;
            // Mesmo tamanho: copia; tamanho novo (painel de Fases): cada tile fica na mesma linha e coluna.
            int oc = cur->getInt("cols"), orow = cur->getInt("rows");
            int nc = sc.getInt("cols", oc), nr = sc.getInt("rows", orow);
            auto remap = [&](const Json& old, int ow, int oh, int nw, int nh, double fill) {
                if (ow == nw && oh == nh) return old;
                Json a = Json::array();
                for (int r = 0; r < nh; ++r)
                    for (int c = 0; c < nw; ++c)
                        a.push(r < oh && c < ow && (size_t)(r * ow + c) < old.size() ? old[(size_t)(r * ow + c)] : Json(fill));
                return a;
            };
            if (!sc.has("terrainH") && cur->has("terrainH"))
                sc["terrainH"] = remap(cur->get("terrainH"), oc + 1, orow + 1, nc + 1, nr + 1, 0);
            for (auto& l : sc["layers"].items()) {
                if (l.has("tiles")) continue;
                const Json* cl = findById(cur->get("layers"), l.getStr("id"));
                if (cl && cl->has("tiles")) l["tiles"] = remap(cl->get("tiles"), oc, orow, nc, nr, -1);
            }
        }
    }
    normalizeProject(p);
    if (p == proj_) return true;
    pushUndo(snapshot());
    proj_ = std::move(p);
    texturesDirty_ = true;
    clearModelCache();   // modelo reimportado com o mesmo nome
    markChanged();
    validateSelection();
    return true;
}

// ------------------------------------------------------------------ utilidades

Json* Editor::sceneJson() { return findById(proj_["scenes"], sceneId_); }

Json* Editor::layerJson() {
    Json* s = sceneJson();
    if (!s) return nullptr;
    Json& ls = (*s)["layers"];
    if (layer_ < 0 || layer_ >= (int)ls.size()) return nullptr;
    return &ls[(size_t)layer_];
}

Json* Editor::instanceJson(int uid) {
    Json* s = sceneJson();
    if (!s) return nullptr;
    for (auto& in : (*s)["instances"].items())
        if (in.getInt("uid") == uid) return &in;
    return nullptr;
}

void Editor::markChanged() {
    ++changes_;
    previewDirty_ = true;
}

size_t Editor::undoDistinctScenes() const {
    std::vector<const std::string*> seen;
    for (auto& u : undo_)
        for (auto& s : u.scenes)
            if (std::find(seen.begin(), seen.end(), s.get()) == seen.end()) seen.push_back(s.get());
    return seen.size();
}

Editor::Snapshot Editor::snapshot() {
    Snapshot sn;
    bool allDirty = changes_ != cleanChanges_ || !restCache_;
    if (allDirty) {
        // Mudança fora de um traço no mapa (ou a primeira vez): refaz todos os pedaços.
        Json rest = Json::object();
        for (auto& m : proj_.members()) if (m.first != "scenes") rest[m.first] = m.second;
        restCache_ = std::make_shared<const std::string>(rest.dump());
    }
    std::vector<std::pair<std::string, std::shared_ptr<const std::string>>> cache;
    for (auto& sc : proj_["scenes"].items()) {
        std::string id = sc.getStr("id");
        std::shared_ptr<const std::string> part;
        bool dirty = allDirty || std::find(strokeScenes_.begin(), strokeScenes_.end(), id) != strokeScenes_.end();
        if (!dirty)
            for (auto& kv : sceneCache_) if (kv.first == id) part = kv.second;
        if (!part) part = std::make_shared<const std::string>(sc.dump());
        cache.emplace_back(id, part);
        sn.scenes.push_back(part);
    }
    sceneCache_ = std::move(cache);
    sn.rest = restCache_;
    size_t pos = 0;
    for (auto& m : proj_.members()) { if (m.first == "scenes") break; ++pos; }
    sn.scenesPos = pos;
    cleanChanges_ = changes_;
    strokeScenes_.clear();
    return sn;
}

void Editor::pushUndo(Snapshot snapshot) {
    if (snapshot.empty()) return;
    undo_.push_back(std::move(snapshot));
    if (undo_.size() > kMaxUndo) undo_.erase(undo_.begin());
    redo_.clear();
}

void Editor::restore(const Snapshot& snapshot) {
    if (snapshot.empty()) return;
    std::string err;
    Json rest = Json::parse(*snapshot.rest, &err);
    if (!err.empty() || !rest.isObject()) return;
    Json scenes = Json::array();
    for (auto& part : snapshot.scenes) {
        Json sc = Json::parse(*part, &err);
        if (!err.empty()) return;
        scenes.push(std::move(sc));
    }
    // Remonta na ordem original das chaves (a chave "scenes" volta para a mesma posição).
    Json p = Json::object();
    size_t i = 0;
    for (auto& m : rest.members()) {
        if (i++ == snapshot.scenesPos) p["scenes"] = std::move(scenes);
        p[m.first] = std::move(m.second);
    }
    if (!p.has("scenes")) p["scenes"] = std::move(scenes);
    proj_ = std::move(p);
    texturesDirty_ = true;
    markChanged();
    validateSelection();
    // O projeto agora é exatamente este passo: os pedaços dele valem como cache.
    restCache_ = snapshot.rest;
    sceneCache_.clear();
    for (size_t i = 0; i < snapshot.scenes.size() && i < proj_["scenes"].size(); ++i)
        sceneCache_.emplace_back(proj_["scenes"][i].getStr("id"), snapshot.scenes[i]);
    cleanChanges_ = changes_;
    strokeScenes_.clear();
}

void Editor::validateSelection() {
    if (!sceneJson()) {
        sceneId_ = proj_["scenes"].size() ? proj_["scenes"][0].getStr("id") : "";
        viewInit_ = false;
    }
    Json* s = sceneJson();
    int nl = s ? (int)s->get("layers").size() : 0;
    if (layer_ >= nl) layer_ = std::max(0, nl - 1);
    if (selected_ >= 0 && !instanceJson(selected_)) selected_ = -1;
    bool placeOk = placeType_.compare(0, 7, "prefab:") == 0 ? findById(proj_["prefabs"], placeType_.substr(7)) != nullptr
                                                               : findById(proj_["objectTypes"], placeType_) != nullptr;
    if (!placeOk) placeType_ = proj_["objectTypes"].size() ? proj_["objectTypes"][0].getStr("id") : "";
}

World& Editor::preview() {
    if (previewDirty_) {
        std::string err;
        preview_.init(proj_, dir_, false, err);
        preview_.loadScene(sceneId_, err);
        previewDirty_ = false;
        syncProjection();
    }
    return preview_;
}

void Editor::syncProjection() {
    Json* s = sceneJson();
    iso_ = s && s->getStr("projection", "ortho") == "iso";
    isoWorld_.iso = iso_;
    isoWorld_.cols = s ? s->getInt("cols") : 0;
    isoWorld_.rows = s ? s->getInt("rows") : 0;
    isoWorld_.tileSize = s ? s->getInt("tileSize", 32) : 32;
}

void Editor::setViewport(int w, int h, float density) {
    vw_ = std::max(1, w);
    vh_ = std::max(1, h);
    density_ = density > 0 ? density : 1;
    if (play_) play_->setViewport(vw_, vh_);
}

void Editor::centerView() {
    Json* s = sceneJson();
    if (!s) return;
    syncProjection();
    Rect db = isoWorld_.drawBounds();
    float mw = db.w, mh = db.h;
    cam_.scale = clampf(std::min(vw_ / mw, vh_ / mh) * 0.95f, 0.05f, 16.f);
    // Em mapas compridos, prefere caber a altura e mostrar o começo.
    float byHeight = vh_ / mh * 0.95f;
    if (mw * byHeight > vw_) {
        cam_.scale = clampf(byHeight, 0.05f, 16.f);
        cam_.x = -16 / cam_.scale;
    } else {
        cam_.x = (mw - vw_ / cam_.scale) * 0.5f;
    }
    cam_.y = (mh - vh_ / cam_.scale) * 0.5f;
    viewInit_ = true;
}

int Editor::objectLayerIndex() {
    Json* s = sceneJson();
    if (!s) return -1;
    Json& ls = (*s)["layers"];
    if (layer_ >= 0 && layer_ < (int)ls.size() && ls[(size_t)layer_].getStr("kind") == "objects") return layer_;
    for (size_t i = 0; i < ls.size(); ++i)
        if (ls[i].getStr("kind") == "objects") return (int)i;
    return -1;
}

// Instância mais à frente sob o ponto (considera a caixa de colisão e o sprite).
int Editor::hitInstance(float wx, float wy) {
    if (edit3d_) return hitInstance3D(tapSX_, tapSY_);
    World& w = preview();
    float tol = 6 * density_ / cam_.scale;
    for (int li = (int)w.layers.size() - 1; li >= 0; --li) {
        for (int i = (int)w.instances.size() - 1; i >= 0; --i) {
            const Instance& in = w.instances[(size_t)i];
            if (in.layer != li || !w.layers[(size_t)li].visible) continue;
            const TypeRT& t = w.types[(size_t)in.type];
            Rect b = in.box(t);
            float sw = t.w, sh = t.h;
            if (t.sheet >= 0) {
                sw = w.sheets[(size_t)t.sheet].frameW * t.scale;
                sh = w.sheets[(size_t)t.sheet].frameH * t.scale;
            }
            Vec2 feet = w.project(in.x, in.y), pt = w.project(wx, wy);
            Rect spr(feet.x - sw * 0.5f, feet.y - in.z - sh, sw, sh);
            Rect hb(b.x - tol, b.y - tol, b.w + 2 * tol, b.h + 2 * tol);
            if (hb.contains(wx, wy) || spr.contains(pt.x, pt.y)) return prefabParent(in.uid);   // peça → composto
        }
    }
    return -1;
}

// ------------------------------------------------------------ terrenos automáticos (auto-tile)
// A folha do tileset guarda "autotiles": [{id, name, kind: "3x3" | "16", tiles: [...]}]. Uma célula é do
// terreno quando o tile dela está na lista; o tile certo sai dos 4 vizinhos (cima, direita, baixo, esquerda).

int autoTilePick(const std::string& kind, const Json& tiles, int mask) {
    if (kind == "16") return tiles[(size_t)(mask & 15)].integer(-1);
    // 3x3: linha pelo vizinho de cima/baixo, coluna pelo da esquerda/direita.
    bool n = mask & 1, e = mask & 2, s = mask & 4, w = mask & 8;
    int row = !n ? 0 : !s ? 2 : 1;
    int col = !w ? 0 : !e ? 2 : 1;
    return tiles[(size_t)(row * 3 + col)].integer(-1);
}

const Json* Editor::terrainDef() {
    if (terrain_.empty()) return nullptr;
    Json* l = layerJson();
    if (!l || l->getStr("kind") != "tiles") return nullptr;
    const Json* sh = findById(proj_.get("sheets"), l->getStr("tileset"));
    return sh ? findById(sh->get("autotiles"), terrain_) : nullptr;
}

bool Editor::terrainMember(const Json& def, int tile) const {
    if (tile < 0) return false;
    for (auto& t : def.get("tiles").items()) if (t.integer(-1) == tile) return true;
    return false;
}

// Escolhe o tile da célula pelos vizinhos do mesmo terreno (só se a célula for do terreno).
void Editor::retile(int c, int r, const Json& def) {
    Json* s = sceneJson();
    Json* l = layerJson();
    int cols = s->getInt("cols"), rows = s->getInt("rows");
    if (c < 0 || r < 0 || c >= cols || r >= rows) return;
    Json& tiles = (*l)["tiles"];
    auto member = [&](int cc, int rr) {
        if (cc < 0 || rr < 0 || cc >= cols || rr >= rows) return def.getBool("edgesConnect", true);   // borda do mapa
        return terrainMember(def, tiles[(size_t)(rr * cols + cc)].integer(-1));
    };
    if (!member(c, r)) return;
    int mask = (member(c, r - 1) ? 1 : 0) | (member(c + 1, r) ? 2 : 0) | (member(c, r + 1) ? 4 : 0) | (member(c - 1, r) ? 8 : 0);
    int v = autoTilePick(def.getStr("kind", "3x3"), def.get("tiles"), mask);
    if (v < 0) return;
    Json& t = tiles[(size_t)(r * cols + c)];
    if (t.integer(-1) == v) return;
    t = v;
    if (!previewDirty_ && layer_ < (int)preview_.layers.size()) preview_.layers[(size_t)layer_].tiles[(size_t)(r * cols + c)] = v;
    ++changes_;
}

bool Editor::paintAt(float wx, float wy, int value) {
    Json* s = sceneJson();
    Json* l = layerJson();
    if (!s || !l || l->getStr("kind") != "tiles") return false;
    int ts = s->getInt("tileSize", 32), cols = s->getInt("cols"), rows = s->getInt("rows");
    int c = (int)std::floor(wx / ts), r = (int)std::floor(wy / ts);
    if (c < 0 || r < 0 || c >= cols || r >= rows) return false;
    if (const Json* def = terrainDef()) {
        // Terreno: pinta (ou apaga) a célula e acerta ela e os 4 vizinhos.
        Json& t = (*l)["tiles"][(size_t)(r * cols + c)];
        bool was = terrainMember(*def, t.integer(-1));
        if (value >= 0 && was) return false;
        if (value < 0 && t.integer(-1) < 0) return false;
        int first = def->get("tiles")[(size_t)0].integer(-1);
        t = value >= 0 ? first : -1;
        if (!previewDirty_ && layer_ < (int)preview_.layers.size())
            preview_.layers[(size_t)layer_].tiles[(size_t)(r * cols + c)] = t.integer(-1);
        ++changes_;
        const int nb[5][2] = {{0, 0}, {0, -1}, {1, 0}, {0, 1}, {-1, 0}};
        for (auto& d : nb) retile(c + d[0], r + d[1], *def);
        return true;
    }
    Json& t = (*l)["tiles"][(size_t)(r * cols + c)];
    if (t.integer(-1) == value) return false;
    t = value;
    // Atualização rápida da pré-visualização (sem recompilar a cena).
    if (!previewDirty_ && layer_ < (int)preview_.layers.size())
        preview_.layers[(size_t)layer_].tiles[(size_t)(r * cols + c)] = value;
    ++changes_;
    return true;
}

bool Editor::cellAt(float wx, float wy, int& c, int& r) {
    Json* s = sceneJson();
    if (!s) return false;
    int ts = s->getInt("tileSize", 32);
    c = (int)std::floor(wx / ts);
    r = (int)std::floor(wy / ts);
    return c >= 0 && r >= 0 && c < s->getInt("cols") && r < s->getInt("rows");
}

int Editor::tileAt(int c, int r) {
    Json* s = sceneJson();
    Json* l = layerJson();
    if (!s || !l || l->getStr("kind") != "tiles") return -1;
    return l->get("tiles")[(size_t)(r * s->getInt("cols") + c)].integer(-1);
}

// Pincel quadrado de brush_ × brush_ tiles centrado no dedo.
bool Editor::paintBrush(float wx, float wy, int value) {
    Json* s = sceneJson();
    if (!s) return false;
    float ts = (float)s->getInt("tileSize", 32);
    int lo = -(brush_ - 1) / 2, hi = brush_ / 2;
    bool any = false;
    for (int dy = lo; dy <= hi; ++dy)
        for (int dx = lo; dx <= hi; ++dx)
            if (paintAt(wx + dx * ts, wy + dy * ts, value)) any = true;
    return any;
}

// Balde: preenche a região contínua (4 vizinhos) que tem o mesmo tile do ponto tocado.
bool Editor::fillAt(float wx, float wy) {
    Json* s = sceneJson();
    Json* l = layerJson();
    int c0, r0;
    if (!s || !l || l->getStr("kind") != "tiles" || !cellAt(wx, wy, c0, r0)) return false;
    int cols = s->getInt("cols"), rows = s->getInt("rows");
    Json& tiles = (*l)["tiles"];
    int from = tiles[(size_t)(r0 * cols + c0)].integer(-1);
    if (from == tile_) return false;
    std::vector<int> stack{r0 * cols + c0};
    std::vector<char> seen((size_t)(cols * rows), 0);
    int changed = 0;
    while (!stack.empty()) {
        int i = stack.back();
        stack.pop_back();
        if (seen[(size_t)i] || tiles[(size_t)i].integer(-1) != from) continue;
        seen[(size_t)i] = 1;
        tiles[(size_t)i] = tile_;
        ++changed;
        int c = i % cols, r = i / cols;
        if (c > 0) stack.push_back(i - 1);
        if (c < cols - 1) stack.push_back(i + 1);
        if (r > 0) stack.push_back(i - cols);
        if (r < rows - 1) stack.push_back(i + cols);
    }
    // Terreno: acerta as bordas da região preenchida (e o contorno em volta).
    if (const Json* def = changed ? terrainDef() : nullptr) {
        for (size_t i = 0; i < seen.size(); ++i) {
            if (!seen[i]) continue;
            int c = (int)i % cols, r = (int)i / cols;
            const int nb[5][2] = {{0, 0}, {0, -1}, {1, 0}, {0, 1}, {-1, 0}};
            for (auto& d : nb) retile(c + d[0], r + d[1], *def);
        }
    }
    if (changed) markChanged();
    return changed > 0;
}

void Editor::paintLine(float x0, float y0, float x1, float y1, int value) {
    Json* s = sceneJson();
    if (!s) return;
    float ts = (float)s->getInt("tileSize", 32);
    float dist = std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
    int n = std::max(1, (int)std::ceil(dist / (ts * 0.5f)));
    for (int i = 1; i <= n; ++i) {
        float t = (float)i / n;
        if (paintBrush(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, value)) strokeModified_ = true;
    }
}

bool Editor::eraseAt(float wx, float wy) {
    Json* l = layerJson();
    if (l && l->getStr("kind") == "tiles") return paintBrush(wx, wy, -1);
    int uid = hitInstance(wx, wy);
    if (uid < 0) return false;
    Json* s = sceneJson();
    Json& list = (*s)["instances"];
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].getInt("uid") == uid) { list.erase(i); break; }
    }
    if (selected_ == uid) selected_ = -1;
    markChanged();
    return true;
}

int Editor::placeAt(float wx, float wy) {
    Json* s = sceneJson();
    int li = objectLayerIndex();
    const bool prefab = placeType_.compare(0, 7, "prefab:") == 0;
    if (!s || li < 0) return -1;
    if (prefab ? !findById(proj_["prefabs"], placeType_.substr(7)) : !findById(proj_["objectTypes"], placeType_)) return -1;
    int uid = s->getInt("nextUid", 1);
    (*s)["nextUid"] = uid + 1;
    Json in = Json::object();
    in["uid"] = uid;
    if (prefab) in["prefab"] = placeType_.substr(7);
    else in["type"] = placeType_;
    in["layer"] = (*s)["layers"][(size_t)li].getStr("id");
    in["x"] = 0.0;
    in["y"] = 0.0;
    in["z"] = 0.0;
    in["flip"] = false;
    in["vars"] = Json::object();
    (*s)["instances"].push(in);
    selected_ = uid;
    markChanged();
    dragDX_ = 0;
    dragDY_ = 0;
    moveSelectedTo(wx, wy);
    return uid;
}

void Editor::moveSelectedTo(float wx, float wy) {
    Json* in = instanceJson(selected_);
    Json* s = sceneJson();
    if (!in || !s) return;
    float x = wx + dragDX_, y = wy + dragDY_;
    if (snap_) {
        float ts = (float)s->getInt("tileSize", 32);
        float half = ts * 0.5f;
        x = std::round(x / half) * half;   // meio tile na horizontal
        y = std::round(y / ts) * ts;       // base alinhada às linhas da grade
    }
    float mw = (float)(s->getInt("cols") * s->getInt("tileSize")), mh = (float)(s->getInt("rows") * s->getInt("tileSize"));
    x = clampf(x, 0, mw);
    y = clampf(y, 0, mh);
    if (in->getNum("x") == x && in->getNum("y") == y) return;
    (*in)["x"] = x;
    (*in)["y"] = y;
    if (!previewDirty_) {
        if (Instance* pi = preview_.findInstance(selected_)) { pi->x = x; pi->y = y; }
    }
    ++changes_;
    strokeModified_ = true;
}

// ------------------------------------------------------------------ gestos

// Relevo: muda as alturas dos cantos em volta do toque (queda suave até a borda do pincel).
void Editor::sculptAt(float wx, float wy) {
    Json* sc = sceneJson();
    if (!sc) return;
    int cols = sc->getInt("cols"), rows = sc->getInt("rows");
    float ts = (float)sc->getInt("tileSize", 32);
    size_t n = (size_t)((cols + 1) * (rows + 1));
    Json& terr = (*sc)["terrain"];
    if (!terr.isObject()) terr = Json::object();
    Json& hs = terr["heights"];
    if (!hs.isArray() || hs.size() != n) {
        hs = Json::array();
        for (size_t i = 0; i < n; ++i) hs.push(0.0);
    }
    float R = sculptRadius_;
    float cx = wx / ts, cy = wy / ts;
    auto H = [&](int c, int r) { c = std::max(0, std::min(cols, c)); r = std::max(0, std::min(rows, r)); return (float)hs[(size_t)(r * (cols + 1) + c)].num(); };
    std::vector<std::pair<size_t, float>> changes;
    for (int r = std::max(0, (int)std::floor(cy - R)); r <= std::min(rows, (int)std::ceil(cy + R)); ++r)
        for (int c = std::max(0, (int)std::floor(cx - R)); c <= std::min(cols, (int)std::ceil(cx + R)); ++c) {
            float d = std::sqrt((c - cx) * (c - cx) + (r - cy) * (r - cy));
            if (d > R) continue;
            float f = (1 - d / R) * (1 - d / R);
            float h = H(c, r), nh = h;
            switch (sculptMode_) {
                case 0: nh = h + sculptStrength_ * f; break;
                case 1: nh = h - sculptStrength_ * f; break;
                case 2: nh = h + ((H(c - 1, r) + H(c + 1, r) + H(c, r - 1) + H(c, r + 1)) * 0.25f - h) * 0.5f * f; break;
                default: nh = h + (flattenTo_ - h) * 0.5f * f; break;
            }
            changes.push_back({(size_t)(r * (cols + 1) + c), clampf(nh, -20.f, 50.f)});
        }
    for (auto& ch : changes) hs[ch.first] = (double)ch.second;
    if (!changes.empty()) {
        strokeModified_ = true;
        previewDirty_ = true;
    }
}

Json* Editor::pathJson() {
    if (pathId_.empty()) return nullptr;
    Json* pa = findById(proj_["paths"], pathId_);
    return pa;
}

// Ponto do caminho ativo perto do toque (2D: no mapa; vista 3D: na tela), ou -1.
int Editor::pathPointNear(float sx, float sy, Vec2 world) {
    Json* pa = pathJson();
    if (!pa) return -1;
    const Json& pts = pa->get("points");
    int best = -1;
    float bestD = 1e30f;
    View3D v;
    if (edit3d_) v = editView3D();
    for (size_t i = 0; i < pts.size(); ++i) {
        float px = (float)pts[i][0].num(), py = (float)pts[i][1].num(), d;
        if (edit3d_) {
            float qx, qy, dd;
            if (!v.toScreen(World::to3D(px, py, preview().cellTopAt(px, py)), qx, qy, dd)) continue;
            d = std::sqrt((qx - sx) * (qx - sx) + (qy - sy) * (qy - sy)) / (24 * density_);
        } else {
            Vec2 a = iso_ ? isoWorld_.project(px, py) : Vec2{px, py};
            Vec2 b = iso_ ? isoWorld_.project(world.x, world.y) : world;
            d = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)) / (16 * density_ / cam_.scale);
        }
        if (d < 1 && d < bestD) { bestD = d; best = (int)i; }
    }
    return best;
}

void Editor::beginStroke(float x, float y) {
    stroke_ = true;
    strokeModified_ = false;
    panning_ = false;
    strokeStart_ = std::chrono::steady_clock::now();
    strokeSnapshot_ = snapshot();   // barato: só refaz o que mudou desde o último passo
    preview();
    Vec2 w = screenToWorld(x, y);
    lastX_ = w.x;
    lastY_ = w.y;
    Vec2 pl = screenToPlane(x, y);
    lastPX_ = pl.x;
    lastPY_ = pl.y;
    lastSX_ = x;
    lastSY_ = y;
    switch (tool_) {
        case Tool::Pan: panning_ = true; break;
        case Tool::Paint:
            if (paintBrush(w.x, w.y, tile_)) strokeModified_ = true;
            break;
        case Tool::Fill:
            if (fillAt(w.x, w.y)) strokeModified_ = true;
            break;
        case Tool::Rect: {
            int c, r;
            Json* l = layerJson();
            if (l && l->getStr("kind") == "tiles" && cellAt(w.x, w.y, c, r)) {
                rectActive_ = true;
                rectC0_ = rectC1_ = c;
                rectR0_ = rectR1_ = r;
            }
            break;
        }
        case Tool::Pick: {
            int c, r;
            if (cellAt(w.x, w.y, c, r)) {
                int v = tileAt(c, r);
                if (v >= 0) {
                    tile_ = v;
                    tool_ = Tool::Paint;   // conta-gotas volta para o pincel
                }
            }
            ++changes_;
            break;
        }
        case Tool::Erase:
            if (eraseAt(w.x, w.y)) strokeModified_ = true;
            break;
        case Tool::Sculpt: {
            // Nivelar: usa a altura do primeiro toque como alvo de todo o traço.
            Json* sc = sceneJson();
            float ts = (float)sc->getInt("tileSize", 32);
            World& pw = preview();
            float th = 0;
            flattenTo_ = pw.terrainAt(w.x, w.y, th) ? th / ts : 0.f;
            sculptAt(w.x, w.y);
            break;
        }
        case Tool::Path: {
            // Caminho: tocar perto de um ponto o arrasta; longe, adiciona um ponto novo no fim.
            Json* pa = pathJson();
            if (!pa) break;
            dragPoint_ = pathPointNear(x, y, w);
            if (dragPoint_ < 0) {
                float ts = (float)sceneJson()->getInt("tileSize", 32);
                float px = snap_ ? (std::floor(w.x / ts) + 0.5f) * ts : w.x, py = snap_ ? (std::floor(w.y / ts) + 0.5f) * ts : w.y;
                Json pt = Json::array();
                pt.push((double)px);
                pt.push((double)py);
                (*pa)["points"].push(pt);
                dragPoint_ = (int)(*pa)["points"].size() - 1;
                strokeModified_ = true;
                previewDirty_ = true;
            }
            break;
        }
        case Tool::Place:
            if (placeAt(w.x, w.y) >= 0) strokeModified_ = true;
            break;
        case Tool::Select: {
            int uid = hitInstance(w.x, w.y);
            selected_ = uid;
            if (uid >= 0) {
                Json* in = instanceJson(uid);
                dragDX_ = (float)in->getNum("x") - w.x;
                dragDY_ = (float)in->getNum("y") - w.y;
            } else {
                panning_ = true;   // arrastar no vazio move a visão
            }
            ++changes_;            // seleção mudou: a interface atualiza o painel
            break;
        }
    }
}

void Editor::continueStroke(float x, float y) {
    Vec2 w = screenToWorld(x, y);
    if (panning_ && edit3d_) {
        // Vista 3D: arrastar com a ferramenta Mover (ou no vazio com Selecionar) gira a órbita.
        orbit3D(x - lastSX_, y - lastSY_);
        lastSX_ = x;
        lastSY_ = y;
        return;
    }
    if (panning_) {
        Vec2 pl = screenToPlane(x, y);
        cam_.x -= pl.x - lastPX_;
        cam_.y -= pl.y - lastPY_;
        // Depois de mover a câmera, o mesmo ponto da tela corresponde ao ponto anterior do mundo.
        return;
    }
    if (tool_ == Tool::Sculpt) {
        sculptAt(w.x, w.y);
        return;
    }
    if (tool_ == Tool::Path && dragPoint_ >= 0) {
        Json* pa = pathJson();
        if (pa && dragPoint_ < (int)(*pa)["points"].size()) {
            float ts = (float)sceneJson()->getInt("tileSize", 32);
            float px = snap_ ? (std::floor(w.x / ts) + 0.5f) * ts : w.x, py = snap_ ? (std::floor(w.y / ts) + 0.5f) * ts : w.y;
            Json& pt = (*pa)["points"][(size_t)dragPoint_];
            if (pt[0].num() != px || pt[1].num() != py) {
                pt[0] = (double)px;
                pt[1] = (double)py;
                strokeModified_ = true;
                previewDirty_ = true;
            }
        }
        return;
    }
    switch (tool_) {
        case Tool::Paint: paintLine(lastX_, lastY_, w.x, w.y, tile_); break;
        case Tool::Erase: {
            Json* l = layerJson();
            if (l && l->getStr("kind") == "tiles") paintLine(lastX_, lastY_, w.x, w.y, -1);
            else if (eraseAt(w.x, w.y)) strokeModified_ = true;
            break;
        }
        case Tool::Place:
        case Tool::Select:
            if (selected_ >= 0) moveSelectedTo(w.x, w.y);
            break;
        case Tool::Rect:
            if (rectActive_) {
                int c, r;
                Json* s = sceneJson();
                c = (int)std::floor(w.x / s->getInt("tileSize", 32));
                r = (int)std::floor(w.y / s->getInt("tileSize", 32));
                rectC1_ = std::max(0, std::min(s->getInt("cols") - 1, c));
                rectR1_ = std::max(0, std::min(s->getInt("rows") - 1, r));
            }
            break;
        default: break;
    }
    lastX_ = w.x;
    lastY_ = w.y;
}

void Editor::endStroke() {
    dragPoint_ = -1;
    if (rectActive_) {
        rectActive_ = false;
        Json* s = sceneJson();
        float ts = (float)s->getInt("tileSize", 32);
        for (int r = std::min(rectR0_, rectR1_); r <= std::max(rectR0_, rectR1_); ++r)
            for (int c = std::min(rectC0_, rectC1_); c <= std::max(rectC0_, rectC1_); ++c)
                if (paintAt((c + 0.5f) * ts, (r + 0.5f) * ts, tile_)) strokeModified_ = true;
    }
    if (stroke_ && strokeModified_) {
        // O snapshot do começo do traço deixou o cache em dia; o traço só mexeu nesta fase (menos o Caminho, que
        // fica no projeto): os outros pedaços continuam valendo.
        bool sceneOnly = cleanChanges_ >= 0 && tool_ != Tool::Path;
        pushUndo(std::move(strokeSnapshot_));
        markChanged();
        if (sceneOnly) {
            if (std::find(strokeScenes_.begin(), strokeScenes_.end(), sceneId_) == strokeScenes_.end())
                strokeScenes_.push_back(sceneId_);
            cleanChanges_ = changes_;
        }
    }
    stroke_ = false;
    strokeModified_ = false;
    panning_ = false;
    strokeSnapshot_ = Snapshot();
}

void Editor::touch(int action, int id, float x, float y) {
    if (play_) return;
    edit3d_ = view3d_ && wants3D();
    tapSX_ = x;
    tapSY_ = y;
    auto find = [&](int pid) -> Pointer* {
        for (auto& p : ptrs_) if (p.id == pid) return &p;
        return nullptr;
    };
    if (action == Touch_Down) {
        if (!find(id)) ptrs_.push_back({id, x, y});
        if (ptrs_.size() == 1 && !blocked_) {
            beginStroke(x, y);
        } else if (ptrs_.size() == 2) {
            // Segundo dedo: vira pinça (zoom + pan).
            rectActive_ = false;
            if (stroke_) {
                auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - strokeStart_).count();
                if (strokeModified_ && ms < kCancelStrokeMs) {
                    Snapshot snap = std::move(strokeSnapshot_);
                    restore(snap);       // desfaz o toque acidental do primeiro dedo
                    strokeModified_ = false;
                }
                endStroke();
            }
            pinch_ = true;
            float dx = ptrs_[1].x - ptrs_[0].x, dy = ptrs_[1].y - ptrs_[0].y;
            pinchDist0_ = std::max(1.f, std::sqrt(dx * dx + dy * dy));
            pinchScale0_ = edit3d_ ? orbitDist_ : cam_.scale;
            pinchMidX_ = (ptrs_[0].x + ptrs_[1].x) * 0.5f;
            pinchMidY_ = (ptrs_[0].y + ptrs_[1].y) * 0.5f;
            if (edit3d_) return;
            pinchWorld_ = screenToPlane((ptrs_[0].x + ptrs_[1].x) * 0.5f, (ptrs_[0].y + ptrs_[1].y) * 0.5f);
        }
        return;
    }
    Pointer* p = find(id);
    if (!p) return;
    if (action == Touch_Move) {
        p->x = x;
        p->y = y;
        if (pinch_ && ptrs_.size() >= 2 && edit3d_) {
            // 3D: pinça aproxima/afasta; arrastar os dois dedos gira e inclina a órbita.
            float dx = ptrs_[1].x - ptrs_[0].x, dy = ptrs_[1].y - ptrs_[0].y;
            float d = std::max(1.f, std::sqrt(dx * dx + dy * dy));
            orbitDist_ = clampf(pinchScale0_ * pinchDist0_ / d, 32.f, 20000.f);
            float mx = (ptrs_[0].x + ptrs_[1].x) * 0.5f, my = (ptrs_[0].y + ptrs_[1].y) * 0.5f;
            orbit3D(mx - pinchMidX_, my - pinchMidY_);
            pinchMidX_ = mx;
            pinchMidY_ = my;
        } else if (pinch_ && ptrs_.size() >= 2) {
            float dx = ptrs_[1].x - ptrs_[0].x, dy = ptrs_[1].y - ptrs_[0].y;
            float d = std::max(1.f, std::sqrt(dx * dx + dy * dy));
            cam_.scale = clampf(pinchScale0_ * d / pinchDist0_, 0.05f, 16.f);
            float mx = (ptrs_[0].x + ptrs_[1].x) * 0.5f, my = (ptrs_[0].y + ptrs_[1].y) * 0.5f;
            // Mantém o ponto do mundo que estava entre os dedos embaixo dos dedos.
            cam_.x = pinchWorld_.x - mx / cam_.scale;
            cam_.y = pinchWorld_.y - my / cam_.scale;
        } else if (stroke_ && ptrs_.size() == 1) {
            continueStroke(x, y);
        }
        return;
    }
    // Up / Cancel
    if (action == Touch_Cancel) rectActive_ = false;
    if (action == Touch_Cancel && stroke_ && strokeModified_) {
        Snapshot snap = std::move(strokeSnapshot_);
        restore(snap);
        strokeModified_ = false;
    }
    ptrs_.erase(std::remove_if(ptrs_.begin(), ptrs_.end(), [&](const Pointer& q) { return q.id == id; }), ptrs_.end());
    if (pinch_) {
        if (ptrs_.size() < 2) {
            pinch_ = false;
            blocked_ = !ptrs_.empty();  // dedo que sobrou não pinta até soltar
        }
    } else if (ptrs_.empty()) {
        endStroke();
    }
    if (ptrs_.empty()) blocked_ = false;
    if (action == Touch_Cancel) ptrs_.clear();
}

// Gira (arrasto horizontal) e inclina (vertical) a órbita da vista 3D do editor.
void Editor::orbit3D(float dx, float dy) {
    float k = 180.f / std::max(1.f, (float)std::min(vw_, vh_));
    orbitYaw_ = std::fmod(orbitYaw_ - dx * k + 360.f, 360.f);
    orbitPitch_ = clampf(orbitPitch_ + dy * k * 0.6f, 10.f, 89.f);
}

View3D Editor::editView3D() {
    World& w = preview();
    if (orbitDist_ <= 0) {
        orbitYaw_ = w.cam3d.yaw;
        orbitPitch_ = w.cam3d.pitch;
        orbitDist_ = std::max(w.cam3d.distance, (float)std::max(w.cols, w.rows) * w.tileSize * 0.9f);
    }
    Vec3 center = World::to3D(w.cols * w.tileSize * 0.5f, w.rows * w.tileSize * 0.5f, 0);
    return makeView3D(center, orbitYaw_, orbitPitch_, orbitDist_, w.cam3d.fov, vw_, vh_);
}

Vec2 Editor::pick3D(float sx, float sy) {
    World& w = preview();
    View3D v = editView3D();
    Vec3 o = v.eye, d = v.rayDir(sx, sy);
    float ts = (float)w.tileSize;
    // Superfície que o toque atinge: camada de tiles ativa = base da camada ou topo dos seus blocos;
    // camada de objetos = topo do que há na célula (chão, caixas, muros).
    const LayerRT* tl = nullptr;
    if (layer_ >= 0 && layer_ < (int)w.layers.size() && w.layers[(size_t)layer_].kind == LayerKind::Tiles)
        tl = &w.layers[(size_t)layer_];
    auto surface = [&](float gx, float gy) -> float {
        int c = (int)std::floor(gx / ts), r = (int)std::floor(gy / ts);
        bool inside = c >= 0 && r >= 0 && c < w.cols && r < w.rows;
        if (tl && tl->terrain) {   // relevo: a superfície é o terreno
            float th;
            return w.terrainAt(gx, gy, th) ? th + tl->elevation3d : tl->elevation3d;
        }
        if (tl) {
            if (inside && tl->height3d > 0 && tl->tiles[(size_t)(r * w.cols + c)] >= 0) return tl->elevation3d + tl->height3d;
            return tl->elevation3d;
        }
        return inside ? w.cellTopAt(gx, gy) : 0.f;
    };
    // Plano de referência (sem blocos): onde o raio cruza a altura base.
    float base = tl ? tl->elevation3d : 0.f;
    auto planeHit = [&](float z) -> Vec2 {
        if (d.z > -1e-4f) return Vec2{-1e9f, -1e9f};   // olhando para cima: fora do mapa
        float t = (z - o.z) / d.z;
        Vec3 p = o + d * t;
        return Vec2{p.x, -p.y};
    };
    if (d.z > -1e-4f) return planeHit(base);
    // Marcha ao longo do raio até ficar abaixo da superfície; depois refina por bisseção.
    float lowest = std::min(0.f, base);
    if (w.hasTerrain) for (float hh : w.terrainH) lowest = std::min(lowest, hh);   // vales do relevo
    float maxT = (o.z - lowest + 1.f) / -d.z;   // chega à altura mais baixa
    float step = ts * 0.25f, prev = 0;
    for (float t = step; t <= maxT + step; t += step) {
        float tt = std::min(t, maxT);
        Vec3 p = o + d * tt;
        if (p.z <= surface(p.x, -p.y)) {
            float lo = prev, hi = tt;
            for (int i = 0; i < 12; ++i) {
                float mid = (lo + hi) * 0.5f;
                Vec3 q = o + d * mid;
                if (q.z <= surface(q.x, -q.y)) hi = mid; else lo = mid;
            }
            Vec3 q = o + d * hi;
            // Encosta na lateral de um bloco: usa a célula logo antes do bloco? Não: tocar o bloco o seleciona.
            return Vec2{q.x, -q.y};
        }
        prev = tt;
        if (tt >= maxT) break;
    }
    return planeHit(base);
}

// Toque num objeto na vista 3D: projeta a caixa em pé (ou o modelo) na tela; vence o mais perto da câmera.
int Editor::hitInstance3D(float sx, float sy) {
    World& w = preview();
    View3D v = editView3D();
    float tol = 8 * density_;
    int best = -1;
    float bestDepth = 1e30f;
    for (const Instance& in : w.instances) {
        if (in.layer < 0 || in.layer >= (int)w.layers.size() || !w.layers[(size_t)in.layer].visible) continue;
        const TypeRT& t = w.types[(size_t)in.type];
        float sw = t.w, sh = t.h;
        if (!t.modelPath.empty()) {
            sw = t.w * std::max(0.3f, t.modelScale);
            sh = t.h * std::max(0.3f, t.modelScale);
        } else if (t.sheet >= 0) {
            sw = w.sheets[(size_t)t.sheet].frameW * t.scale;
            sh = w.sheets[(size_t)t.sheet].frameH * t.scale;
        }
        float baseZ = t.moves() ? in.z : w.cellTopAt(in.x, in.y) + in.z;
        Vec3 b = World::to3D(in.x, in.y, baseZ), top = World::to3D(in.x, in.y, baseZ + sh);
        float bx, by, bd, tx, ty, td, rx, ry, rd;
        if (!v.toScreen(b, bx, by, bd) || !v.toScreen(top, tx, ty, td) || !v.toScreen(b + v.right * (sw * 0.5f), rx, ry, rd))
            continue;
        float half = std::max(std::fabs(rx - bx), 4.f) + tol;
        float y0 = std::min(by, ty) - tol, y1 = std::max(by, ty) + tol;
        float x0 = std::min(bx, tx) - half, x1 = std::max(bx, tx) + half;
        if (sx >= x0 && sx <= x1 && sy >= y0 && sy <= y1 && bd < bestDepth) {
            bestDepth = bd;
            best = prefabParent(in.uid);
        }
    }
    return best;
}

bool Editor::wants3D() {
    if (play_) return play_->is3d;
    if (!view3d_ || !hasProject()) return false;
    Json* s = sceneJson();
    return s && s->getStr("projection") == "3d";
}

void Editor::buildDrawList3D(DrawList3D& out) {
    if (play_) {
        World& w = *play_;
        View3D v = makeView3D(w.cam3d.target + w.cam3d.shake, w.cam3d.yaw, w.cam3d.pitch, w.cam3d.distance, w.cam3d.fov, vw_, vh_);
        buildScene3D(w, v, out);
        return;
    }
    World& w = preview();
    w.time = std::chrono::duration<float>(std::chrono::steady_clock::now() - t0_).count();
    w.previewClock = true;
    View3D v = editView3D();
    buildScene3D(w, v, out);
    out.post = PostFx();   // no editor, sem efeitos de tela (a fase aparece clara para editar)
    if (navmesh_) {
        // Malha de navegação: um quadradinho em cada superfície onde dá para andar (verde no chão, azul no alto).
        float ts = (float)w.tileSize, e = ts * 0.12f;
        for (int r = 0; r < w.rows; ++r)
            for (int c = 0; c < w.cols; ++c)
                for (float z : w.navLevels(r * w.cols + c)) {
                    Color col = z < 1 ? Color(0.3f, 1, 0.5f, 0.75f) : Color(0.35f, 0.8f, 1, 0.8f);
                    float x0 = c * ts + e, x1 = (c + 1) * ts - e, y0 = r * ts + e, y1 = (r + 1) * ts - e, zz = z + 1.5f;
                    out.quad(-1, true, World::to3D(x0, y1, zz), World::to3D(x1, y1, zz), World::to3D(x1, y0, zz),
                             World::to3D(x0, y0, zz), 0, 0, 1, 1, col, Vec3(0, 0, 1), false);
                }
    }
    // Neblina: a da fase é pensada para a câmera do jogo, perto do herói. A do editor fica bem mais longe (enquadra o
    // mapa inteiro) e, sem isto, o mapa todo ficava dentro da neblina total, pintado com a cor do céu ("Ver em 3D"
    // mostrava só o fundo). A neblina passa a contar a partir da distância que a câmera do jogo teria.
    {
        Lighting3D& lt = out.lighting;
        float extra = std::max(0.f, (v.eye - v.target).length() - w.cam3d.distance);
        if (lt.fogEnd > lt.fogStart) {
            lt.fogStart += extra;
            lt.fogEnd += extra;
        }
    }
    // Caminhos: pontos (quadrados) e trilha pontilhada no chão; o ativo em amarelo.
    for (const PathRT& pa : w.paths) {
        Color pc = pa.id == pathId_ ? Color(1, 0.85f, 0.1f, 0.95f) : Color(0.3f, 0.85f, 1, 0.75f);
        auto mark = [&](float x, float y, float r) {
            float z = w.cellTopAt(x, y) + 2;
            out.quad(-1, true, World::to3D(x - r, y + r, z), World::to3D(x + r, y + r, z), World::to3D(x + r, y - r, z),
                     World::to3D(x - r, y - r, z), 0, 0, 1, 1, pc, Vec3(0, 0, 1), false);
        };
        for (size_t i = 0; i < pa.ctrl.size(); ++i) mark(pa.ctrl[i].x, pa.ctrl[i].y, i == 0 ? 7.f : 5.f);
        size_t n = pa.points.size();
        for (size_t i = 0; i < n; ++i) {
            if (i + 1 < n || (pa.loop && n > 2 && !pa.curve)) {
                Vec2 a = pa.points[i], b = pa.points[(i + 1) % n];
                float len = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
                for (float s = 8; s < len - 4; s += 10) mark(a.x + (b.x - a.x) * s / len, a.y + (b.y - a.y) * s / len, 1.6f);
            }
        }
    }
    // Objeto selecionado: moldura amarela no chão, embaixo dele.
    for (const Instance& in : w.instances) {
        if (prefabParent(in.uid) != selected_) continue;
        const TypeRT& t = w.types[(size_t)in.type];
        Rect b = in.box(t);
        float z = (t.moves() ? in.z : w.cellTopAt(in.x, in.y) + in.z) + 1.5f, e = 3;
        Color c(1, 0.85f, 0.1f, 0.85f);
        auto bar = [&](float x0, float y0, float x1, float y1) {
            out.quad(-1, true, World::to3D(x0, y1, z), World::to3D(x1, y1, z), World::to3D(x1, y0, z), World::to3D(x0, y0, z),
                     0, 0, 1, 1, c, Vec3(0, 0, 1), false);
        };
        bar(b.x - e, b.y - e, b.right() + e, b.y);
        bar(b.x - e, b.bottom(), b.right() + e, b.bottom() + e);
        bar(b.x - e, b.y, b.x, b.bottom());
        bar(b.right(), b.y, b.right() + e, b.bottom());
    }
}

// ------------------------------------------------------------------ comandos

static const char* toolName(Tool t) {
    switch (t) {
        case Tool::Select: return "select";
        case Tool::Paint: return "paint";
        case Tool::Erase: return "erase";
        case Tool::Place: return "place";
        case Tool::Pan: return "pan";
        case Tool::Fill: return "fill";
        case Tool::Rect: return "rect";
        case Tool::Pick: return "pick";
        case Tool::Path: return "path";
        case Tool::Sculpt: return "sculpt";
    }
    return "select";
}

Json Editor::state() const {
    Editor* self = const_cast<Editor*>(this);
    Json s = Json::object();
    s["tool"] = toolName(tool_);
    s["scene"] = sceneId_;
    // Nome do projeto e da fase (a barra do app usa isto em vez de pedir o projeto inteiro).
    s["projectName"] = proj_.getStr("name");
    {
        const Json* sc = findById(proj_.get("scenes"), sceneId_);
        s["sceneName"] = sc ? sc->getStr("name") : std::string();
    }
    s["layer"] = layer_;
    Json* l = self->layerJson();
    s["layerKind"] = l ? l->getStr("kind") : "";
    s["tile"] = tile_;
    s["terrain"] = terrain_;
    s["placeType"] = placeType_;
    s["canUndo"] = !undo_.empty();
    s["canRedo"] = !redo_.empty();
    s["changes"] = changes_;
    s["unsaved"] = changes_ != savedChanges_;
    s["zoom"] = cam_.scale;
    s["grid"] = grid_;
    s["snap"] = snap_;
    s["hitboxes"] = hitboxes_;
    s["dim"] = dim_;
    s["brush"] = brush_;
    s["path"] = pathId_;
    s["sculptMode"] = sculptMode_;
    s["sculptRadius"] = sculptRadius_;
    s["sculptStrength"] = sculptStrength_;
    s["view3d"] = view3d_;
    s["navmesh"] = navmesh_;
    Json* sj = self->sceneJson();
    s["is3dScene"] = sj && sj->getStr("projection") == "3d";
    s["hasClipboard"] = clipboard_.isObject();
    s["playing"] = (bool)play_;
    Json* in = self->instanceJson(selected_);
    if (in) {
        Json sel = *in;
        const Json* t = findById(proj_.get("objectTypes"), in->getStr("type"));
        sel["typeName"] = t ? t->getStr("name") : "?";
        if (in->has("prefab")) {
            const Json* pf = findById(proj_.get("prefabs"), in->getStr("prefab"));
            sel["typeName"] = "Composto: " + (pf ? pf->getStr("name") : std::string("?"));
        }
        s["selected"] = sel;
    } else {
        s["selected"] = Json();
    }
    return s;
}

Json Editor::command(const Json& c) {
    const std::string cmd = c.getStr("cmd");
    Json r = Json::object();
    r["ok"] = true;
    if (cmd == "setTool") {
        std::string t = c.getStr("tool");
        tool_ = t == "paint" ? Tool::Paint : t == "erase" ? Tool::Erase : t == "place" ? Tool::Place
              : t == "pan" ? Tool::Pan : t == "fill" ? Tool::Fill : t == "rect" ? Tool::Rect
              : t == "pick" ? Tool::Pick : t == "path" ? Tool::Path : t == "sculpt" ? Tool::Sculpt : Tool::Select;
    } else if (cmd == "setScene") {
        if (findById(proj_["scenes"], c.getStr("scene"))) {
            sceneId_ = c.getStr("scene");
            selected_ = -1;
            layer_ = 0;
            previewDirty_ = true;
            viewInit_ = false;
            ++changes_;
        } else {
            r["ok"] = false;
        }
    } else if (cmd == "setLayer") {
        layer_ = c.getInt("layer");
        validateSelection();
        ++changes_;
    } else if (cmd == "analyzeSheet") {
        // Corte automático: {file} (relativo ao projeto) -> frameW, frameH, cols, rows, rows[[frames]].
        Image img;
        std::string f = c.getStr("file");
        bool loaded = loadImage(f.empty() || f[0] == '/' ? f : joinPath(dir_, f), img);
        SheetGuess sg = loaded ? guessSheetGrid(img) : SheetGuess();
        r["ok"] = loaded && sg.ok;
        r["frameW"] = sg.frameW; r["frameH"] = sg.frameH; r["cols"] = sg.cols; r["rows"] = sg.rows;
        r["fromGaps"] = sg.fromGaps;
        Json rows = Json::array();
        for (auto& rf : sg.rowFrames) {
            Json a = Json::array();
            for (int i : rf) a.push(i);
            rows.push(a);
        }
        r["frames"] = rows;
    } else if (cmd == "setSculpt") {
        sculptMode_ = std::max(0, std::min(3, c.getInt("mode", sculptMode_)));
        sculptRadius_ = clampf((float)c.getNum("radius", sculptRadius_), 0.5f, 12.f);
        sculptStrength_ = clampf((float)c.getNum("strength", sculptStrength_), 0.01f, 2.f);
        ++changes_;
    } else if (cmd == "resetTerrain") {
        if (Json* sc = sceneJson()) {
            pushUndo(snapshot());
            (*sc)["terrain"] = Json::object();
            markChanged();
        }
    } else if (cmd == "setPath") {
        pathId_ = c.getStr("path");
        ++changes_;
    } else if (cmd == "scriptCheck") {
        // Só compila (botão Verificar): "" = sem erro; senão "nome:linha: mensagem".
        std::string e = scriptSyntaxCheck(c.getStr("code"), c.getStr("name", "script"));
        r["ok"] = e.empty();
        r["error"] = e;
    } else if (cmd == "sfxPreset") {
        // Parâmetros de um modelo (com variação sorteada pela semente).
        r["params"] = sfxToJson(sfxPreset(c.getStr("preset", "coin"), (uint32_t)std::max(0, c.getInt("seed", 0)),
                                          (float)c.getNum("variation", 0)));
    } else if (cmd == "sfxRender") {
        // Gera o WAV: "file" relativo ao projeto (ex.: sounds/snd3.wav) ou "path" absoluto (prévia).
        SfxParams sp = sfxFromJson(c.get("params"));
        std::string path = c.getStr("path");
        if (path.empty()) {
            std::string rel = c.getStr("file");
            if (dir_.empty() || rel.empty() || rel.find("..") != std::string::npos) { r["ok"] = false; return r; }
            makeDirs(joinPath(dir_, "sounds"));
            path = joinPath(dir_, rel);
        }
        std::vector<int16_t> smp = sfxSynth(sp, 22050);
        r["ok"] = writeWav(path, smp, 22050);
        r["path"] = path;
        r["seconds"] = (double)smp.size() / 22050.0;
    } else if (cmd == "setTile") {
        tile_ = c.getInt("tile");
        terrain_.clear();
    } else if (cmd == "setTerrain") {
        terrain_ = c.getStr("terrain");
        if (const Json* def = terrainDef()) tile_ = def->get("tiles")[(size_t)0].integer(0);
    } else if (cmd == "retileTerrain") {
        // Refaz a camada inteira com o terreno (depois de mudar os tiles do terreno).
        std::string old = terrain_;
        if (c.has("terrain")) terrain_ = c.getStr("terrain");
        const Json* def = terrainDef();
        Json* s = sceneJson();
        if (def && s) {
            pushUndo(snapshot());
            for (int r = 0; r < s->getInt("rows"); ++r)
                for (int cc = 0; cc < s->getInt("cols"); ++cc) retile(cc, r, *def);
            markChanged();
        }
        terrain_ = old;
    } else if (cmd == "setPlaceType") {
        placeType_ = c.getStr("type");
    } else if (cmd == "undo") {
        if (!undo_.empty()) {
            redo_.push_back(snapshot());
            Snapshot s = std::move(undo_.back());
            undo_.pop_back();
            restore(s);
        } else r["ok"] = false;
    } else if (cmd == "redo") {
        if (!redo_.empty()) {
            undo_.push_back(snapshot());
            Snapshot s = std::move(redo_.back());
            redo_.pop_back();
            restore(s);
        } else r["ok"] = false;
    } else if (cmd == "deleteSelected") {
        Json* s = sceneJson();
        if (s && instanceJson(selected_)) {
            pushUndo(snapshot());
            Json& list = (*s)["instances"];
            for (size_t i = 0; i < list.size(); ++i)
                if (list[i].getInt("uid") == selected_) { list.erase(i); break; }
            selected_ = -1;
            markChanged();
        } else r["ok"] = false;
    } else if (cmd == "duplicateSelected") {
        Json* s = sceneJson();
        Json* in = instanceJson(selected_);
        if (s && in) {
            pushUndo(snapshot());
            Json copy = *in;
            int uid = s->getInt("nextUid", 1);
            (*s)["nextUid"] = uid + 1;
            copy["uid"] = uid;
            copy["x"] = copy.getNum("x") + s->getInt("tileSize", 32);
            (*s)["instances"].push(copy);
            selected_ = uid;
            markChanged();
        } else r["ok"] = false;
    } else if (cmd == "updateSelected") {
        Json* in = instanceJson(selected_);
        if (in) {
            pushUndo(snapshot());
            const char* keys[] = {"x", "y", "z", "flip", "vars", "layer", "type", "rot", "joint", "parent"};
            for (auto k : keys) {
                if (!c.has(k)) continue;
                if (c.get(k).isNull()) in->remove(k);   // null = tira (ex.: junta)
                else (*in)[k] = c.get(k);
            }
            markChanged();
        } else r["ok"] = false;
    } else if (cmd == "exportPack") {
        // Pacote com os tipos escolhidos, o que eles usam e as regras deles (pasta "out"; o app faz o .zip).
        std::vector<std::string> ids;
        for (const Json& t : c.get("types").items()) ids.push_back(t.str(""));
        r = exportPack(proj_, dir_, ids, c.getStr("name"), c.getStr("out"));
    } else if (cmd == "importPack") {
        pushUndo(snapshot());
        r = importPack(proj_, dir_, c.getStr("dir"));
        if (r.getBool("ok")) markChanged();
    } else if (cmd == "makePrefab") {
        // Junta o objeto selecionado e os que estão perto dele (raio em px) num composto novo, que fica no lugar deles.
        Json* s = sceneJson();
        Json* sel = instanceJson(selected_);
        if (!s || !sel || sel->has("prefab")) { r["ok"] = false; r["error"] = "Selecione um objeto (que não seja composto)."; return r; }
        pushUndo(snapshot());
        float cx = (float)sel->getNum("x"), cy = (float)sel->getNum("y"), rad = (float)c.getNum("radius", 96);
        Json& list = (*s)["instances"];
        std::vector<int> uids;
        for (auto& in : list.items()) {
            if (in.has("prefab")) continue;
            float dx = (float)in.getNum("x") - cx, dy = (float)in.getNum("y") - cy;
            if (dx * dx + dy * dy <= rad * rad && (int)uids.size() < kPrefabMaxParts) uids.push_back(in.getInt("uid"));
        }
        Json pf = Json::object();
        pf["id"] = makeId(proj_, "prefab");
        pf["name"] = c.getStr("name", "Composto");
        pf["parts"] = Json::array();
        for (int u : uids) {
            Json part = *instanceJson(u);
            part.remove("uid");
            part.remove("layer");
            part["dx"] = part.getNum("x") - cx;
            part["dy"] = part.getNum("y") - cy;
            part.remove("x");
            part.remove("y");
            if (part.get("joint").isObject()) {
                int to = part["joint"].getInt("to", 0);
                auto it = std::find(uids.begin(), uids.end(), to);
                part["joint"].remove("to");
                if (it != uids.end()) part["joint"]["toPart"] = (int)(it - uids.begin());
            }
            pf["parts"].push(part);
        }
        std::string layer = sel->getStr("layer");
        for (size_t i = list.size(); i-- > 0;)
            if (std::find(uids.begin(), uids.end(), list[i].getInt("uid")) != uids.end()) list.erase(i);
        proj_["prefabs"].push(pf);
        int uid = s->getInt("nextUid", 1);
        (*s)["nextUid"] = uid + 1;
        Json in = Json::object();
        in["uid"] = uid; in["prefab"] = pf.getStr("id"); in["layer"] = layer;
        in["x"] = cx; in["y"] = cy; in["z"] = 0.0; in["flip"] = false; in["vars"] = Json::object();
        list.push(in);
        selected_ = uid;
        r["prefab"] = pf.getStr("id");
        r["parts"] = (int)uids.size();
        markChanged();
    } else if (cmd == "explodePrefab") {
        // Desmonta o composto selecionado: as peças voltam a ser objetos soltos (só nesta cópia).
        Json* s = sceneJson();
        Json* sel = instanceJson(selected_);
        const Json* pf = sel ? findById(proj_.get("prefabs"), sel->getStr("prefab")) : nullptr;
        if (!s || !pf) { r["ok"] = false; return r; }
        pushUndo(snapshot());
        Json placed = *sel;
        const Json& parts = pf->get("parts");
        Json& list = (*s)["instances"];
        for (size_t i = list.size(); i-- > 0;) if (list[i].getInt("uid") == selected_) list.erase(i);
        int base = s->getInt("nextUid", 1);
        for (size_t k = 0; k < parts.size(); ++k) {
            Json in = parts[k];
            float dx = (float)in.getNum("dx"), dy = (float)in.getNum("dy");
            in.remove("dx"); in.remove("dy");
            in["uid"] = base + (int)k;
            in["layer"] = placed.getStr("layer");
            in["x"] = placed.getNum("x") + (placed.getBool("flip", false) ? -dx : dx);
            in["y"] = placed.getNum("y") + dy;
            if (in.get("joint").isObject() && in.get("joint").has("toPart")) {
                in["joint"]["to"] = base + in.get("joint").getInt("toPart");
                in["joint"].remove("toPart");
            }
            list.push(in);
        }
        (*s)["nextUid"] = base + (int)parts.size();
        selected_ = -1;
        markChanged();
    } else if (cmd == "copySelected") {
        Json* in = instanceJson(selected_);
        if (in) clipboard_ = *in;
        else r["ok"] = false;
    } else if (cmd == "paste") {
        // Cola o objeto copiado no centro da visão (ou em x,y se informados).
        Json* s = sceneJson();
        if (s && clipboard_.isObject() && findById(proj_["objectTypes"], clipboard_.getStr("type"))) {
            pushUndo(snapshot());
            Json copy = clipboard_;
            int uid = s->getInt("nextUid", 1);
            (*s)["nextUid"] = uid + 1;
            copy["uid"] = uid;
            int li = objectLayerIndex();
            Json& ls = (*s)["layers"];
            if (indexById(ls, copy.getStr("layer")) < 0 && li >= 0) copy["layer"] = ls[(size_t)li].getStr("id");
            Vec2 mid = screenToWorld(vw_ * 0.5f, vh_ * 0.5f);
            float x = c.has("x") ? (float)c.getNum("x") : mid.x, y = c.has("y") ? (float)c.getNum("y") : mid.y;
            if (snap_) {
                float ts = (float)s->getInt("tileSize", 32);
                x = std::round(x / (ts * 0.5f)) * ts * 0.5f;
                y = std::round(y / ts) * ts;
            }
            copy["x"] = x;
            copy["y"] = y;
            (*s)["instances"].push(copy);
            selected_ = uid;
            markChanged();
        } else r["ok"] = false;
    } else if (cmd == "modelInfo") {
        // Informações de um modelo importado (para o painel Modelos 3D).
        std::shared_ptr<const Model3D> m = loadModel(joinPath(dir_, c.getStr("file")));
        r["ok"] = m->ok();
        r["error"] = m->error;
        r["triangles"] = (int)m->triangles();
        r["parts"] = (int)m->parts.size();
        Json size = Json::array();
        size.push(m->max.x - m->min.x); size.push(m->max.y - m->min.y); size.push(m->max.z - m->min.z);
        r["size"] = size;
        int textured = 0;
        for (auto& p : m->parts) textured += !p.texture.empty();
        r["texturedParts"] = textured;
        Json anims = Json::array();
        for (auto& a : m->animations) {
            Json aj = Json::object();
            aj["name"] = a.name;
            aj["duration"] = a.duration;
            anims.push(aj);
        }
        r["animations"] = anims;
        r["skinned"] = !m->skins.empty();
        Json morphs = Json::array();
        for (auto& n : m->morphTargetNames()) morphs.push(n);
        r["morphs"] = morphs;
        int nrm = 0, mr = 0, em = 0, metal = 0;
        for (auto& pt : m->parts) {
            nrm += !pt.mat.normalTexture.empty();
            mr += !pt.mat.mrTexture.empty();
            em += !pt.mat.emissiveTexture.empty() || pt.mat.emissive.r + pt.mat.emissive.g + pt.mat.emissive.b > 0;
            metal += pt.mat.pbr && pt.mat.metallic > 0.5f && pt.mat.mrTexture.empty();
        }
        r["normalMaps"] = nrm; r["mrMaps"] = mr; r["emissive"] = em; r["metalParts"] = metal;
    } else if (cmd == "selectUid") {
        selected_ = instanceJson(c.getInt("uid")) ? c.getInt("uid") : -1;
        ++changes_;
    } else if (cmd == "setOption") {
        if (c.has("grid")) grid_ = c.getBool("grid");
        if (c.has("snap")) snap_ = c.getBool("snap");
        if (c.has("hitboxes")) hitboxes_ = c.getBool("hitboxes");
        if (c.has("dim")) dim_ = c.getBool("dim");
        if (c.has("brush")) brush_ = std::max(1, std::min(5, c.getInt("brush")));
        if (c.has("navmesh")) navmesh_ = c.getBool("navmesh");
        if (c.has("view3d")) {
            view3d_ = c.getBool("view3d");
            orbitDist_ = 0;   // reenquadra a fase inteira
            ptrs_.clear();
            stroke_ = pinch_ = false;
        }
    } else if (cmd == "centerView") {
        centerView();
    } else if (cmd == "zoomBy") {
        float f = (float)c.getNum("factor", 1.25);
        Vec2 mid = screenToPlane(vw_ * 0.5f, vh_ * 0.5f);
        cam_.scale = clampf(cam_.scale * f, 0.05f, 16.f);
        cam_.x = mid.x - vw_ * 0.5f / cam_.scale;
        cam_.y = mid.y - vh_ * 0.5f / cam_.scale;
    } else if (cmd == "state") {
        // apenas retorna o estado
    } else {
        r["ok"] = false;
        r["error"] = "comando desconhecido: " + cmd;
    }
    r["state"] = state();
    return r;
}

// ------------------------------------------------------------------ desenho / jogar

void Editor::buildDrawList(DrawList& out) {
    if (play_) {
        RenderOptions opt;
        opt.debugBoxes = play_->debugBoxes;
        opt.pixel = density_;
        buildSceneDrawList(*play_, play_->camera, vw_, vh_, opt, out);
        return;
    }
    if (!hasProject()) {
        out.clearAll();
        out.clear = Color(0.12f, 0.12f, 0.14f);
        return;
    }
    if (!viewInit_) centerView();
    World& w = preview();
    // Relógio do editor: tiles animados se mexem também na edição.
    w.time = std::chrono::duration<float>(std::chrono::steady_clock::now() - t0_).count();
    RenderOptions opt;
    opt.editor = true;
    opt.showGrid = grid_;
    opt.showHitboxes = hitboxes_;
    opt.selectedUid = selected_;
    opt.activeLayer = layer_;
    opt.dimOtherLayers = dim_;
    opt.pixel = std::max(1.f, density_);
    opt.activePath = pathId_;
    opt.showPaths = true;
    buildSceneDrawList(w, cam_, vw_, vh_, opt, out);
    if (tool_ == Tool::Sculpt && !w.iso && !w.terrainH.empty()) {
        // Alturas do relevo na vista de cima: azul = vale, verde = plano, vermelho = morro.
        float s = cam_.scale, ts = (float)w.tileSize, r = std::max(2.f, 3 * density_);
        for (int rr = 0; rr <= w.rows; ++rr)
            for (int cc = 0; cc <= w.cols; ++cc) {
                float h = w.terrainCorner(cc, rr) / ts;
                if (std::fabs(h) < 0.02f) continue;
                float k = clampf(h / 3.f, -1.f, 1.f);
                Color col = k >= 0 ? Color(0.3f + 0.7f * k, 0.8f - 0.6f * k, 0.2f, 0.85f) : Color(0.2f, 0.6f + 0.2f * k, 1, 0.85f);
                float x = (cc * ts - cam_.x) * s, y = (rr * ts - cam_.y) * s;
                out.rect(x - r, y - r, 2 * r, 2 * r, col);
            }
    }
    if (rectActive_ && w.iso) {
        int d = out.texture("builtin:diamondfill");
        int n = 0;
        for (int r = std::min(rectR0_, rectR1_); r <= std::max(rectR0_, rectR1_) && n < 4000; ++r)
            for (int c = std::min(rectC0_, rectC1_); c <= std::max(rectC0_, rectC1_) && n < 4000; ++c, ++n) {
                Vec2 top = w.project((float)(c * w.tileSize), (float)(r * w.tileSize));
                float x0 = (top.x - w.tileSize - cam_.x) * cam_.scale, y0 = (top.y - cam_.y) * cam_.scale;
                out.quads.push_back(Quad{d, x0, y0, x0 + 2 * w.tileSize * cam_.scale, y0 + w.tileSize * cam_.scale,
                                         0, 0, 1, 1, Color(0.3f, 0.6f, 1, 0.35f)});
            }
    } else if (rectActive_) {
        float ts = (float)w.tileSize * cam_.scale;
        float x = (std::min(rectC0_, rectC1_) * w.tileSize - cam_.x) * cam_.scale;
        float y = (std::min(rectR0_, rectR1_) * w.tileSize - cam_.y) * cam_.scale;
        float wpx = (std::abs(rectC1_ - rectC0_) + 1) * ts, hpx = (std::abs(rectR1_ - rectR0_) + 1) * ts;
        out.rect(x, y, wpx, hpx, Color(0.3f, 0.6f, 1, 0.25f));
        out.outline(x, y, wpx, hpx, opt.pixel * 2, Color(0.3f, 0.6f, 1, 1));
    }
}

bool Editor::startPlay(const std::string& sceneId, std::string& err) {
    if (!hasProject()) { err = "Nenhum projeto aberto"; return false; }
    auto w = std::make_unique<World>();
    if (!w->init(proj_, dir_, true, err)) return false;
    w->setViewport(vw_, vh_);
    if (!w->loadScene(sceneId.empty() ? sceneId_ : sceneId, err)) return false;
    play_ = std::move(w);
    ptrs_.clear();
    stroke_ = pinch_ = false;
    return true;
}

void Editor::stopPlay() { play_.reset(); }

} // namespace mg
