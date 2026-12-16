#include "Project.h"
#include "../audio/Sfx.h"

#include <cmath>

#include <sys/stat.h>
#include <algorithm>
#include <cerrno>
#include <cstdlib>

#include "Catalog.h"

namespace mg {

std::string joinPath(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    if (a.back() == '/') return a + b;
    return a + "/" + b;
}

bool makeDirs(const std::string& dir) {
    std::string cur;
    for (size_t i = 0; i <= dir.size(); ++i) {
        if (i == dir.size() || dir[i] == '/') {
            if (!cur.empty()) {
                if (mkdir(cur.c_str(), 0775) != 0 && errno != EEXIST) return false;
            }
        }
        if (i < dir.size()) cur += dir[i];
    }
    return true;
}

std::string makeId(Json& project, const std::string& prefix) {
    int n = project.getInt("nextId", 1);
    project["nextId"] = n + 1;
    return prefix + "_" + std::to_string(n);
}

Json* findById(Json& list, const std::string& id) {
    for (auto& e : list.items())
        if (e.getStr("id") == id) return &e;
    return nullptr;
}
const Json* findById(const Json& list, const std::string& id) {
    for (auto& e : list.items())
        if (e.getStr("id") == id) return &e;
    return nullptr;
}
int indexById(const Json& list, const std::string& id) {
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].getStr("id") == id) return (int)i;
    return -1;
}

static void setDefault(Json& o, const char* key, Json v) {
    if (!o.has(key)) o[key] = std::move(v);
}

Json newLayer(Json& project, const std::string& kind, const std::string& name) {
    Json l = Json::object();
    l["id"] = makeId(project, "layer");
    l["name"] = name;
    l["kind"] = kind;
    return l;
}

static void normalizeLayer(Json& l, int cols, int rows) {
    setDefault(l, "name", "Camada");
    setDefault(l, "kind", "tiles");
    setDefault(l, "visible", true);
    setDefault(l, "parallaxX", 1.0);
    setDefault(l, "parallaxY", 1.0);
    setDefault(l, "opacity", 1.0);
    const std::string kind = l.getStr("kind");
    if (kind == "tiles") {
        setDefault(l, "tileset", "");
        setDefault(l, "solid", false);
        setDefault(l, "oneWay", false);
        // Fases 3D: altura dos blocos e elevação da base, em tiles (sólido = bloco de 1 tile).
        setDefault(l, "height3d", l.getBool("solid", false) ? 1.0 : 0.0);
        setDefault(l, "elevation3d", 0.0);
        setDefault(l, "water", false);
        setDefault(l, "terrain", false);
        setDefault(l, "waterDepth", 1.5);
        setDefault(l, "waterColor", "#10384f");
        setDefault(l, "caustics", true);
        Json& t = l["tiles"];
        if (!t.isArray()) t = Json::array();
        size_t need = (size_t)cols * (size_t)rows;
        while (t.size() < need) t.push(-1);
        while (t.size() > need) t.erase(t.size() - 1);
    } else if (kind == "objects") {
        setDefault(l, "ySort", false);
    } else if (kind == "image") {
        setDefault(l, "sheet", "");
        setDefault(l, "repeatX", true);
        setDefault(l, "repeatY", false);
        setDefault(l, "offsetX", 0.0);
        setDefault(l, "offsetY", 0.0);
        setDefault(l, "scale", 1.0);
    }
}

Json newScene(Json& project, const std::string& name, int cols, int rows, int tileSize) {
    Json s = Json::object();
    s["id"] = makeId(project, "scene");
    s["name"] = name;
    s["cols"] = cols;
    s["rows"] = rows;
    s["tileSize"] = tileSize;
    s["bgColor"] = "#6ec6ff";
    s["viewHeight"] = tileSize * 9;
    s["music"] = "";
    s["nextUid"] = 1;
    Json layers = Json::array();
    layers.push(newLayer(project, "image", "Fundo"));
    Json ground = newLayer(project, "tiles", "Chão");
    ground["solid"] = true;
    layers.push(ground);
    layers.push(newLayer(project, "objects", "Objetos"));
    s["layers"] = layers;
    s["instances"] = Json::array();
    normalizeLayer(s["layers"][0], cols, rows);
    normalizeLayer(s["layers"][1], cols, rows);
    normalizeLayer(s["layers"][2], cols, rows);
    return s;
}

static Json touchButton(const char* label, const char* action, double x, double y, double r) {
    Json b = Json::object();
    b["label"] = label; b["action"] = action; b["x"] = x; b["y"] = y; b["r"] = r;
    return b;
}

Json defaultTouchControls() {
    Json c = Json::array();
    c.push(touchButton("◀", "left", 0.08, 0.82, 0.085));
    c.push(touchButton("▶", "right", 0.22, 0.82, 0.085));
    c.push(touchButton("A", "jump", 0.90, 0.78, 0.09));
    c.push(touchButton("B", "attack", 0.77, 0.86, 0.075));
    return c;
}

Json newProject(const std::string& name) {
    Json p = Json::object();
    p["format"] = kProjectFormat;
    p["name"] = name;
    p["nextId"] = 1;
    p["sheets"] = Json::array();
    p["animations"] = Json::array();
    p["sounds"] = Json::array();
    p["objectTypes"] = Json::array();
    p["items"] = Json::array();
    p["quests"] = Json::array();
    p["events"] = Json::array();
    p["touchControls"] = defaultTouchControls();
    Json scenes = Json::array();
    scenes.push(newScene(p, "Fase 1", 40, 12, 32));
    p["scenes"] = scenes;
    p["settings"]["startScene"] = p["scenes"][0].getStr("id");
    normalizeProject(p);
    return p;
}

void normalizeProject(Json& p) {
    if (!p.isObject()) p = Json::object();
    setDefault(p, "format", kProjectFormat);
    setDefault(p, "name", "Projeto");
    setDefault(p, "nextId", 1);
    const char* lists[] = {"skills", "scripts", "sheets", "animations", "sounds", "objectTypes", "items", "quests", "events", "scenes", "dialogs",
                           "models", "paths", "cutscenes", "prefabs", "shaders", "fonts", "uiScreens", "videos", "timelines", "skeletons"};
    for (auto l : lists) if (!p.get(l).isArray()) p[l] = Json::array();
    if (!p.get("touchControls").isArray()) p["touchControls"] = defaultTouchControls();
    if (!p.get("settings").isObject()) p["settings"] = Json::object();

    for (auto& s : p["sheets"].items()) {
        setDefault(s, "name", s.getStr("id"));
        setDefault(s, "file", "");
        setDefault(s, "imgW", 0);
        setDefault(s, "imgH", 0);
        setDefault(s, "frameW", s.getInt("imgW", 32) > 0 ? s.getInt("imgW") : 32);
        setDefault(s, "frameH", s.getInt("imgH", 32) > 0 ? s.getInt("imgH") : 32);
        // Por tile: "solid" | "oneWay" | "none" (sem entrada = segue a camada).
        if (!s.get("tileCollision").isObject()) s["tileCollision"] = Json::object();
        // Tiles animados: {"<tile>": {"frames":[...], "fps":n}}
        if (!s.get("tileAnims").isObject()) s["tileAnims"] = Json::object();
        if (!s.get("autotiles").isArray()) s["autotiles"] = Json::array();   // terrenos automáticos
    }
    for (auto& a : p["animations"].items()) {
        setDefault(a, "name", a.getStr("id"));
        setDefault(a, "sheet", "");
        if (!a.get("frames").isArray()) a["frames"] = Json::array();
        setDefault(a, "fps", 8);
        setDefault(a, "loop", true);
    }
    for (auto& s : p["sounds"].items()) {
        setDefault(s, "name", s.getStr("id"));
        setDefault(s, "file", "");
    }
    for (auto& t : p["objectTypes"].items()) {
        setDefault(t, "name", t.getStr("id"));
        setDefault(t, "sheet", "");
        setDefault(t, "frame", 0);
        setDefault(t, "w", 24);
        setDefault(t, "h", 24);
        setDefault(t, "scale", 1.0);
        setDefault(t, "shadow", false);
        setDefault(t, "invisible", false);
        setDefault(t, "model", "");          // modelo 3D usado em fases 3D
        setDefault(t, "modelScale", 1.0);
        setDefault(t, "modelYaw", 0.0);
        setDefault(t, "modelBlend", 0.18);   // transição suave entre animações do modelo (s)
        setDefault(t, "wind", 0.0);          // 3D: balanço ao vento (grama, árvores, capas)
        setDefault(t, "detail", false);      // 3D: enfeite que a qualidade gráfica pode tirar
        if (!t.get("modelAnims").isObject()) t["modelAnims"] = Json::object();   // estado -> animação do modelo
        setDefault(t, "shadowScale", 1.0);
        if (!t.get("anims").isObject()) t["anims"] = Json::object();
        if (!t.get("behaviors").isArray()) t["behaviors"] = Json::array();
        if (!t.get("vars").isObject()) t["vars"] = Json::object();
        for (auto& b : t["behaviors"].items()) applyCatalogDefaults("behaviors", b);
    }
    for (auto& it : p["items"].items()) {
        setDefault(it, "name", it.getStr("id"));
        setDefault(it, "sheet", "");
        setDefault(it, "frame", 0);
        setDefault(it, "slot", "");
        setDefault(it, "damage", 0);
        setDefault(it, "maxHp", 0);
        setDefault(it, "usable", false);   // aparece "Usar" no inventário
        setDefault(it, "heal", 0);         // cura ao usar
        setDefault(it, "consume", true);   // gasta 1 ao usar
        setDefault(it, "def", 0);          // RPG: defesa, MP e crítico do equipamento
        setDefault(it, "mp", 0);
        setDefault(it, "crit", 0);
    }
    // Cutscenes: {id, name, skippable, steps: [passos e ações]}.
    for (auto& cs : p["cutscenes"].items()) {
        setDefault(cs, "name", cs.getStr("id"));
        setDefault(cs, "skippable", true);
        if (!cs.get("steps").isArray()) cs["steps"] = Json::array();
    }
    // Caminhos de patrulha: {id, name, scene, points: [[x, y], ...], loop}.
    for (auto& pa : p["paths"].items()) {
        setDefault(pa, "name", pa.getStr("id"));
        setDefault(pa, "scene", "");
        setDefault(pa, "loop", false);
        if (!pa.get("points").isArray()) pa["points"] = Json::array();
    }
    for (auto& md : p["models"].items()) {
        setDefault(md, "name", md.getStr("id"));
        setDefault(md, "file", "");
    }
    for (auto& d : p["dialogs"].items()) {
        setDefault(d, "name", d.getStr("id"));
        if (!d.get("lines").isArray()) d["lines"] = Json::array();
        if (!d.get("choices").isArray()) d["choices"] = Json::array();
        for (auto& l : d["lines"].items()) { setDefault(l, "speaker", ""); setDefault(l, "text", ""); }
    }
    for (auto& q : p["quests"].items()) {
        setDefault(q, "name", q.getStr("id"));
        setDefault(q, "description", "");
        // Objetivos [{text, var, target}] ("item:moeda", "quest:x" ou variável global) e recompensas (ações).
        if (!q.get("objectives").isArray()) q["objectives"] = Json::array();
        if (!q.get("rewards").isArray()) q["rewards"] = Json::array();
        setDefault(q, "autoComplete", true);
    }
    for (auto& e : p["events"].items()) {
        setDefault(e, "name", "Regra");
        setDefault(e, "enabled", true);
        setDefault(e, "scene", "");
        if (!e.get("trigger").isObject()) { e["trigger"] = Json::object(); e["trigger"]["type"] = "start"; }
        if (!e.get("conditions").isArray()) e["conditions"] = Json::array();
        if (!e.get("actions").isArray()) e["actions"] = Json::array();
        applyCatalogDefaults("triggers", e["trigger"]);
        for (auto& c : e["conditions"].items()) { applyCatalogDefaults("conditions", c); setDefault(c, "negate", false); }
        for (auto& a : e["actions"].items()) applyCatalogDefaults("actions", a);
    }
    for (auto& t : p["objectTypes"].items()) setDefault(t, "minimap", "auto");   // marca no minimapa
    // RPG (desligado por padrão): classes, curva de EXP, fórmula de dano e força dos inimigos por nível.
    if (!p.get("rpg").isObject()) p["rpg"] = Json::object();
    {
        Json& r = p["rpg"];
        setDefault(r, "enabled", false);
        if (!r.get("classes").isArray() || r["classes"].size() == 0) {
            r["classes"] = Json::parse(R"([{"id":"aventureiro","name":"Aventureiro","hp":100,"mp":40,"atk":10,"def":3,"crit":0.05,
                "hpLv":11,"mpLv":4,"atkLv":1.5,"defLv":0.5}])");
        }
        setDefault(r, "startClass", r["classes"][0].getStr("id"));
        setDefault(r, "expBase", 34);
        setDefault(r, "expPow", 1.27);
        setDefault(r, "maxLevel", 99);
        setDefault(r, "defWeight", 0.9);
        setDefault(r, "critMul", 2);
        setDefault(r, "enemyPerLevel", 0.105);
        setDefault(r, "enemyHpPow", 1.42);
        setDefault(r, "enemyAtkPow", 1.32);
        setDefault(r, "enemyExpPow", 1.15);
        setDefault(r, "enemyGoldPow", 1);
        setDefault(r, "goldItem", "ouro");
        setDefault(r, "mpRegen", 0.02);
    }
    for (auto& b : p["touchControls"].items()) {
        setDefault(b, "kind", "button");   // "button" ou "stick" (joystick analógico)
        setDefault(b, "label", "?");
        setDefault(b, "action", "action1");
        setDefault(b, "x", 0.5);
        setDefault(b, "y", 0.8);
        setDefault(b, "r", 0.08);
    }
    for (auto& s : p["scenes"].items()) {
        setDefault(s, "name", s.getStr("id"));
        setDefault(s, "cols", 40);
        setDefault(s, "rows", 12);
        setDefault(s, "tileSize", 32);
        setDefault(s, "bgColor", "#6ec6ff");
        setDefault(s, "viewHeight", s.getInt("tileSize", 32) * 9);
        setDefault(s, "music", "");
        setDefault(s, "projection", "ortho");
        setDefault(s, "level", 1);   // RPG: nível dos monstros da fase   // "ortho", "iso" (isométrica) ou "3d"
        if (!s.get("lighting").isObject()) {
            // Fases 3D: sol (direção em graus), ambiente, sombras reais, céu e neblina (em tiles; 0 = sem).
            Json l = Json::object();
            l["sunYaw"] = 135.0; l["sunPitch"] = 50.0; l["sunIntensity"] = 0.65; l["ambient"] = 0.5;
            l["sunColor"] = "#fff5e0"; l["ambientColor"] = "#f2f7ff"; l["shadows"] = true; l["pointShadows"] = true; l["reflections"] = true; l["ao"] = 0.6;
            l["sky"] = true; l["skyTop"] = "#5a9af2"; l["skyHorizon"] = "#c0def9"; l["fogStart"] = 0.0; l["fogEnd"] = 0.0;
            s["lighting"] = l;
        }
        if (!s.get("camera3d").isObject()) {
            Json c = Json::object();
            c["yaw"] = 0.0; c["pitch"] = 50.0; c["distance"] = 7.0; c["fov"] = 60.0;
            s["camera3d"] = c;
        }
        if (!s.get("layers").isArray()) s["layers"] = Json::array();
        if (!s.get("instances").isArray()) s["instances"] = Json::array();
        int cols = std::max(1, s.getInt("cols")), rows = std::max(1, s.getInt("rows"));
        for (auto& l : s["layers"].items()) {
            if (!l.has("id")) l["id"] = makeId(p, "layer");
            normalizeLayer(l, cols, rows);
        }
        int maxUid = 0;
        for (auto& in : s["instances"].items()) maxUid = std::max(maxUid, in.getInt("uid"));
        if (s.getInt("nextUid") <= maxUid) s["nextUid"] = maxUid + 1;
        for (auto& in : s["instances"].items()) {
            setDefault(in, "z", 0.0);
            setDefault(in, "flip", false);
            if (!in.get("vars").isObject()) in["vars"] = Json::object();
        }
    }
    Json& st = p["settings"];
    if (!st.get("transition").isObject()) st["transition"] = Json::object();
    setDefault(st["transition"], "type", "none");     // "none", "fade", "wipe" ou "circle"
    setDefault(st["transition"], "seconds", 0.8);
    setDefault(st["transition"], "color", "#000000");
    if (indexById(p["scenes"], st.getStr("startScene")) < 0)
        st["startScene"] = p["scenes"].size() ? p["scenes"][0].getStr("id") : "";
}

bool loadProject(const std::string& dir, Json& out, std::string& err) {
    std::string text;
    if (!readTextFile(joinPath(dir, kProjectFile), text)) {
        err = "Não foi possível ler " + joinPath(dir, kProjectFile);
        return false;
    }
    std::string perr;
    Json j = Json::parse(text, &perr);
    if (!perr.empty() || !j.isObject()) {
        err = "project.json inválido: " + perr;
        return false;
    }
    if (j.getInt("format", 1) > kProjectFormat) {
        err = "Projeto criado por uma versão mais nova do editor.";
        return false;
    }
    normalizeProject(j);
    out = std::move(j);
    return true;
}

bool saveProject(const std::string& dir, const Json& project, std::string& err) {
    if (!makeDirs(dir)) { err = "Não foi possível criar a pasta " + dir; return false; }
    if (!writeTextFile(joinPath(dir, kProjectFile), project.dump(1))) {
        err = "Falha ao gravar project.json";
        return false;
    }
    return true;
}

static Json behavior(const char* type) {
    Json b = Json::object();
    b["type"] = type;
    applyCatalogDefaults("behaviors", b);
    return b;
}

std::string addPresetType(Json& project, const std::string& preset, const std::string& name,
                          const std::string& sheetId, int frame) {
    Json t = Json::object();
    std::string id = makeId(project, "type");
    t["id"] = id;
    t["name"] = name;
    t["sheet"] = sheetId;
    t["frame"] = frame;
    t["scale"] = 1.0;
    t["anims"] = Json::object();
    t["vars"] = Json::object();
    Json bs = Json::array();
    if (preset == "platformPlayer") {
        t["w"] = 18; t["h"] = 28;
        bs.push(behavior("platformer"));
        bs.push(behavior("health"));
        bs.push(behavior("meleeAttack"));
        bs.push(behavior("cameraFollow"));
    } else if (preset == "topdownPlayer") {
        t["w"] = 18; t["h"] = 14;
        bs.push(behavior("topdown"));
        bs.push(behavior("health"));
        bs.push(behavior("meleeAttack"));
        bs.push(behavior("cameraFollow"));
    } else if (preset == "enemy") {
        t["w"] = 24; t["h"] = 18;
        bs.push(behavior("enemyAI"));
        Json h = behavior("health");
        h["team"] = "enemy";
        h["max"] = 2;
        h["invulnTime"] = 0.3;
        bs.push(h);
    } else if (preset == "collectible") {
        t["w"] = 14; t["h"] = 14;
    } else if (preset == "solidBlock") {
        t["w"] = 32; t["h"] = 32;
        bs.push(behavior("solid"));
    } else { // decoration
        t["w"] = 16; t["h"] = 16;
    }
    t["behaviors"] = bs;
    project["objectTypes"].push(t);
    return id;
}

// ---------------------------------------------------------------- projeto de exemplo

static Json sheet(Json& p, const char* name, const char* file, int iw, int ih, int fw, int fh) {
    Json s = Json::object();
    s["id"] = makeId(p, "sheet");
    s["name"] = name; s["file"] = file;
    s["imgW"] = iw; s["imgH"] = ih; s["frameW"] = fw; s["frameH"] = fh;
    p["sheets"].push(s);
    return s;
}
static std::string anim(Json& p, const std::string& sheetId, const char* name, std::initializer_list<int> frames,
                        double fps, bool loop) {
    Json a = Json::object();
    std::string id = makeId(p, "anim");
    a["id"] = id; a["name"] = name; a["sheet"] = sheetId; a["fps"] = fps; a["loop"] = loop;
    Json f = Json::array();
    for (int i : frames) f.push(i);
    a["frames"] = f;
    p["animations"].push(a);
    return id;
}
static Json block(const char* type, std::initializer_list<std::pair<const char*, Json>> kv) {
    Json b = Json::object();
    b["type"] = type;
    for (auto& e : kv) b[e.first] = e.second;
    return b;
}
static Json rule(Json& p, const char* name, Json trigger, std::initializer_list<Json> conds,
                 std::initializer_list<Json> acts, const std::string& scene = "") {
    Json r = Json::object();
    r["id"] = makeId(p, "ev");
    r["name"] = name;
    r["enabled"] = true;
    r["scene"] = scene;
    r["trigger"] = trigger;
    Json c = Json::array(), a = Json::array();
    for (auto& x : conds) c.push(x);
    for (auto& x : acts) a.push(x);
    r["conditions"] = c;
    r["actions"] = a;
    return r;
}
static void addInstance(Json& scene, const std::string& type, const std::string& layer, double x, double y) {
    Json in = Json::object();
    int uid = scene.getInt("nextUid", 1);
    scene["nextUid"] = uid + 1;
    in["uid"] = uid; in["type"] = type; in["layer"] = layer; in["x"] = x; in["y"] = y;
    in["z"] = 0.0; in["flip"] = false; in["vars"] = Json::object();
    scene["instances"].push(in);
}

static std::string typeIndexByName(Json& p, const char* name) {
    for (auto& t : p["objectTypes"].items()) if (t.getStr("name") == name) return t.getStr("id");
    return "";
}

// Remove de qualquer lista (fora "scenes") os elementos que apontam para uma fase removida ("scene": id).
static void dropSceneRefs(Json& j, const std::vector<std::string>& gone) {
    if (j.isArray()) {
        for (size_t i = j.size(); i-- > 0;) {
            Json& e = j[i];
            if (e.isObject() && e.has("scene")) {
                std::string sc = e.getStr("scene");
                if (!sc.empty() && std::find(gone.begin(), gone.end(), sc) != gone.end()) { j.erase(i); continue; }
            }
            dropSceneRefs(e, gone);
        }
    } else if (j.isObject()) {
        for (auto& m : j.members())
            if (m.first != "scenes") dropSceneRefs(m.second, gone);
    }
}

// Modelo "Tiro em primeira pessoa": as fases 3D do exemplo com a câmera nos olhos do herói, que atira
// bolas de energia para onde olha (o botão de ataque). Os inimigos já perseguem; o giro de câmera por botão sai.
static void makeFirstPerson(Json& p) {
    for (auto& sc : p["scenes"].items()) {
        Json c3 = sc.get("camera3d").isObject() ? sc.get("camera3d") : Json::object();
        c3["mode"] = "firstPerson";
        c3["fov"] = 75.0;
        c3["eyeHeight"] = 0.6;
        c3["sensitivity"] = 1.0;
        sc["camera3d"] = c3;
    }
    // Sem o "girar câmera" por botão (quem gira é o dedo arrastando na tela).
    Json evs = Json::array();
    for (auto& e : p["events"].items()) if (e.getStr("name") != "Girar câmera (3D)") evs.push(e);
    p["events"] = evs;
    Json tc = Json::array();
    for (auto& b : p["touchControls"].items()) if (b.getStr("label") != "⟳") tc.push(b);
    p["touchControls"] = tc;
    // O tiro: bola de energia pequena e rápida, com luz.
    std::string coinSheet;
    for (auto& sh : p["sheets"].items()) if (sh.getStr("name") == "Moeda") coinSheet = sh.getStr("id");
    std::string shot = addPresetType(p, "decoration", "Bola de energia", coinSheet, 0);
    std::string hero = typeIndexByName(p, "Herói (visto de cima)");
    for (auto& t : p["objectTypes"].items()) {
        if (t.getStr("id") == shot) {
            t["w"] = 8; t["h"] = 8; t["scale"] = 0.6;
            Json pr = behavior("projectile");
            pr["speed"] = 520; pr["lifetime"] = 1.4; pr["damage"] = 1;
            Json li = behavior("light");
            li["color"] = "#80b0ff"; li["radius"] = 2.0;
            Json bs = Json::array(); bs.push(pr); bs.push(li);
            t["behaviors"] = bs;
        }
        if (t.getStr("id") == hero) {
            t["name"] = "Herói (primeira pessoa)";
            Json bs = Json::array();
            for (auto& b : t["behaviors"].items()) if (b.getStr("type") != "meleeAttack") bs.push(b);
            // Duas armas: a pistola (pente de 12) e a rajada (pente de 30, tiro rápido). 🔄 recarrega, 🔁 troca.
            Json sh = behavior("shooter");
            sh["weapon"] = "Pistola de energia";
            sh["projectile"] = shot; sh["input"] = "attack"; sh["cooldown"] = 0.25;
            sh["magazine"] = 12; sh["reserve"] = 48; sh["reloadTime"] = 1.0;
            sh["reloadInput"] = "action1"; sh["switchInput"] = "skill6";
            bs.push(sh);
            Json sh2 = sh;
            sh2["weapon"] = "Rajada";
            sh2["cooldown"] = 0.09; sh2["automatic"] = true; sh2["magazine"] = 30; sh2["reserve"] = 60; sh2["reloadTime"] = 1.6;
            bs.push(sh2);
            for (auto& b : bs.items())   // correr segurando 🏃
                if (b.getStr("type") == "topdown") { b["runSpeed"] = 1.7; b["runInput"] = "action2"; }
            t["behaviors"] = bs;
        }
    }
    bool runBtn = false;
    for (auto& b : p["touchControls"].items()) {
        if (b.getStr("action") == "attack") b["label"] = "🔫";
        if (b.getStr("action") == "action2") { b["label"] = "🏃"; runBtn = true; }
    }
    if (!runBtn) p["touchControls"].push(touchButton("🏃", "action2", 0.77, 0.62, 0.07));
    p["touchControls"].push(touchButton("🔄", "action1", 0.64, 0.86, 0.06));
    p["touchControls"].push(touchButton("🔁", "skill6", 0.90, 0.58, 0.06));
    // Caixas de munição: uma ao lado de cada moeda flutuante (pegar soma 24 balas na arma da mão).
    std::string box = addPresetType(p, "collectible", "Caixa de munição", coinSheet, 0);
    for (auto& t : p["objectTypes"].items())
        if (t.getStr("id") == box) { t["w"] = 14; t["h"] = 14; t["effect"] = "hologram"; }
    std::string gem;
    for (auto& t : p["objectTypes"].items())
        if (t.getStr("name") == "Moeda flutuante") gem = t.getStr("id");
    for (auto& sc : p["scenes"].items()) {
        std::vector<std::pair<std::string, std::pair<double, double>>> at;
        for (auto& in : sc["instances"].items())
            if (!gem.empty() && in.getStr("type") == gem) at.push_back({in.getStr("layer"), {in.getNum("x"), in.getNum("y")}});
        for (auto& a : at) addInstance(sc, box, a.first, a.second.first, a.second.second + 20);
    }
    Json r = rule(p, "Pegar munição", block("collision", {{"a", hero}, {"b", box}}), {},
                  {block("addAmmo", {{"target", "player"}, {"weapon", ""}, {"amount", 24}}),
                   block("destroy", {{"target", "other"}})});
    p["events"].push(r);
}

bool createTemplateProject(const std::string& dir, const std::string& kind, const std::string& name, std::string& err) {
    if (!createDemoProject(dir, err)) return false;
    Json p;
    if (!loadProject(dir, p, err)) return false;
    if (kind != "platform" && kind != "topdown" && kind != "3d" && kind != "fps") { err = "Modelo desconhecido: " + kind; return false; }
    const bool fps = kind == "fps";
    Json& scenes = p["scenes"];
    // Quais fases do exemplo ficam (pela projeção) e o nome que ganham.
    std::vector<std::string> gone;
    Json keep = Json::array();
    int n = 0;
    for (size_t i = 0; i < scenes.size(); ++i) {
        Json& sc = scenes[i];
        std::string proj = sc.getStr("projection", "ortho");
        bool k = (kind == "3d" || fps) ? proj == "3d" : kind == "topdown" ? proj == "iso" : (proj != "3d" && proj != "iso");
        if (!k) { gone.push_back(sc.getStr("id")); continue; }
        sc["name"] = "Fase " + std::to_string(++n);
        keep.push(sc);
    }
    if (keep.size() == 0) { err = "Modelo desconhecido: " + kind; return false; }
    p["scenes"] = keep;
    p["settings"]["startScene"] = keep[0].getStr("id");
    dropSceneRefs(p, gone);
    if (fps) makeFirstPerson(p);
    p["name"] = name.empty() ? std::string("Meu jogo") : name;
    normalizeProject(p);
    return saveProject(dir, p, err);
}

bool createDemoProject(const std::string& dir, std::string& err) {
    Json p = newProject("Exemplo de plataforma");
    p["scenes"] = Json::array();

    Json shPlayer = sheet(p, "Herói", "images/player.png", 256, 32, 32, 32);
    Json shSlime = sheet(p, "Slime", "images/slime.png", 128, 32, 32, 32);
    Json shCoin = sheet(p, "Moeda", "images/coin.png", 64, 16, 16, 16);
    Json shTiles = sheet(p, "Tiles", "images/tiles.png", 128, 64, 32, 32);
    {   // Terreno automático "Chão": grama em cima, terra no resto (pintar o chão já sai com a grama certa).
        Json at = Json::object();
        at["id"] = "terreno_chao"; at["name"] = "Chão (grama e terra)"; at["kind"] = "3x3";
        at["tiles"] = Json::parse("[0,0,0,1,1,1,1,1,1]");
        at["edgesConnect"] = true;
        Json* sh = findById(p["sheets"], shTiles.getStr("id"));
        if (sh) { (*sh)["autotiles"] = Json::array(); (*sh)["autotiles"].push(at); }
    }
    Json shBg = sheet(p, "Céu", "images/background.png", 384, 216, 384, 216);
    Json shHills = sheet(p, "Colinas", "images/hills.png", 384, 216, 384, 216);

    std::string pIdle = anim(p, shPlayer.getStr("id"), "herói parado", {0, 1}, 3, true);
    std::string pWalk = anim(p, shPlayer.getStr("id"), "herói andando", {2, 3, 4, 5}, 10, true);
    std::string pJump = anim(p, shPlayer.getStr("id"), "herói pulando", {6}, 1, false);
    std::string pAtk = anim(p, shPlayer.getStr("id"), "herói atacando", {7}, 1, false);
    std::string sWalk = anim(p, shSlime.getStr("id"), "slime andando", {0, 1}, 4, true);
    std::string sHurt = anim(p, shSlime.getStr("id"), "slime ferido", {2}, 1, false);
    std::string sAtk = anim(p, shSlime.getStr("id"), "slime atacando", {3}, 1, false);
    std::string cSpin = anim(p, shCoin.getStr("id"), "moeda girando", {0, 1, 2, 3}, 8, true);

    Json snd = Json::array();
    const char* sounds[][2] = {{"moeda", "sounds/coin.wav"}, {"pulo", "sounds/jump.wav"}, {"dano", "sounds/hit.wav"}};
    std::string sndIds[3];
    for (int i = 0; i < 3; ++i) {
        Json s = Json::object();
        sndIds[i] = makeId(p, "snd");
        s["id"] = sndIds[i]; s["name"] = sounds[i][0]; s["file"] = sounds[i][1];
        snd.push(s);
    }
    {   // Som de fogo gerado pelo editor de efeitos sonoros (ruído grave em loop) para a fogueira da Fase 4.
        Json s = Json::object();
        s["id"] = "snd_fogo"; s["name"] = "fogo (gerado)"; s["file"] = "sounds/fogo.wav";
        SfxParams fp = sfxPreset("explosion");
        fp.freq = 260; fp.freqEnd = 180; fp.attack = 0.03f; fp.sustain = 1.9f; fp.decay = 0.03f; fp.punch = 0; fp.volume = 0.35f;
        fp.vibratoDepth = 0.3f; fp.vibratoSpeed = 7;
        s["sfx"] = sfxToJson(fp);
        snd.push(s);
    }
    p["sounds"] = snd;

    std::string tPlayer = addPresetType(p, "platformPlayer", "Herói", shPlayer.getStr("id"), 0);
    std::string tSlime = addPresetType(p, "enemy", "Slime", shSlime.getStr("id"), 0);
    std::string tCoin = addPresetType(p, "collectible", "Moeda", shCoin.getStr("id"), 0);
    std::string tFlag = addPresetType(p, "decoration", "Bandeira", shTiles.getStr("id"), 7);
    {
        Json& types = p["objectTypes"];
        Json& pl = *findById(types, tPlayer);
        pl["anims"]["idle"] = pIdle; pl["anims"]["walk"] = pWalk; pl["anims"]["jump"] = pJump;
        pl["anims"]["fall"] = pJump; pl["anims"]["attack"] = pAtk;
        // Poeira ao pular e ao aterrissar.
        for (const char* mode : {"onJump", "onLand"}) {
            Json d = behavior("particles");
            d["preset"] = "dust";
            d["mode"] = mode;
            pl["behaviors"].push(d);
        }
        Json& sl = *findById(types, tSlime);
        sl["anims"]["idle"] = sWalk; sl["anims"]["walk"] = sWalk; sl["anims"]["hurt"] = sHurt;
        sl["anims"]["attack"] = sAtk;
        // O slime também ataca de perto.
        Json melee = Json::object();
        melee["type"] = "meleeAttack";
        applyCatalogDefaults("behaviors", melee);
        melee["range"] = 14; melee["cooldown"] = 1.2;
        sl["behaviors"].push(melee);
        Json& co = *findById(types, tCoin);
        co["anims"]["idle"] = cSpin;
        Json& fl = *findById(types, tFlag);
        fl["w"] = 20; fl["h"] = 32;
    }
    // Etapa 4: guia que conversa (com escolhas) e elevador (plataforma móvel).
    std::string tGuide = addPresetType(p, "decoration", "Guia", shPlayer.getStr("id"), 1);
    {
        Json& g = *findById(p["objectTypes"], tGuide);
        g["w"] = 40; g["h"] = 30;
    }
    std::string tLift = addPresetType(p, "decoration", "Elevador", shTiles.getStr("id"), 4);
    {
        Json& l = *findById(p["objectTypes"], tLift);
        l["w"] = 32; l["h"] = 32;   // a tábua fica no topo do quadro
        Json b = Json::object();
        b["type"] = "movingPlatform";
        applyCatalogDefaults("behaviors", b);
        b["dx"] = 0; b["dy"] = -128; b["speed"] = 40;
        l["behaviors"].push(b);
    }
    Json dlg = Json::object();
    dlg["id"] = "dlg_guia"; dlg["name"] = "Guia";
    dlg["lines"] = Json::array();
    const char* falas[] = {"Olá! Bem-vindo à fase de exemplo.", "Pegue as moedas e cuidado com os slimes.",
                           "Quer uma dica?"};
    for (auto f : falas) {
        Json l = Json::object();
        l["speaker"] = "Guia";
        l["text"] = f;
        dlg["lines"].push(l);
    }
    // Diálogo com ramos: a última fala tem escolhas que levam a falas diferentes; quem já pegou moedas
    // ouve outra coisa; o texto mostra a quantidade ({item:moeda}).
    dlg["lines"][(size_t)2]["choices"] = Json::parse(R"([
        {"text":"Sim, por favor","goto":"dica","set":[{"var":"ouviu_dica","op":"set","value":1}]},
        {"text":"Já sei de tudo","goto":"sabe","if":{"var":"item:moeda","op":">=","value":1}},
        {"text":"Não, obrigado","goto":"tchau"}])");
    dlg["lines"].push(Json::parse(R"({"id":"dica","speaker":"Guia","text":"Use o elevador no fim da fase para alcançar as moedas altas!","goto":"fim_dica"})"));
    dlg["lines"].push(Json::parse(R"({"id":"sabe","speaker":"Guia","text":"Já tem {item:moeda} moeda(s)? Então siga em frente!","end":true})"));
    dlg["lines"].push(Json::parse(R"({"id":"tchau","speaker":"Guia","text":"Tudo bem. Boa sorte!","end":true})"));
    dlg["lines"].push(Json::parse(R"({"id":"fim_dica","speaker":"Guia","text":"E cuidado: slimes vermelhos machucam mais.","end":true})"));
    dlg["choices"] = Json::array();
    p["dialogs"].push(dlg);
    // Tela de título no jogo exportado.
    p["settings"]["title"]["enabled"] = true;
    p["settings"]["title"]["title"] = "Exemplo de plataforma";
    p["settings"]["title"]["subtitle"] = "Feito no Motor Gráfico";

    Json item = Json::object();
    item["id"] = "moeda"; item["name"] = "Moedas"; item["sheet"] = shCoin.getStr("id"); item["frame"] = 0;
    p["items"].push(item);
    Json sword = Json::object();
    sword["id"] = "espada"; sword["name"] = "Espada"; sword["slot"] = "arma"; sword["damage"] = 1;
    p["items"].push(sword);
    Json potion = Json::object();
    potion["id"] = "pocao"; potion["name"] = "Poção de vida"; potion["usable"] = true; potion["heal"] = 2;
    p["items"].push(potion);
    Json quest = Json::object();
    quest["id"] = "q_moedas"; quest["name"] = "Colete todas as moedas";
    quest["description"] = "Pegue todas as moedas da Fase 1.";
    quest["objectives"] = Json::parse(R"([{"text":"Moedas","var":"item:moeda","target":10}])");
    p["quests"].push(quest);

    // ---- Fase 1
    const int cols = 48, rows = 12, ts = 32;
    Json s1 = newScene(p, "Fase 1", cols, rows, ts);
    Json& layers = s1["layers"];
    layers[0]["name"] = "Céu";
    layers[0]["sheet"] = shBg.getStr("id");
    layers[0]["parallaxX"] = 0.1; layers[0]["parallaxY"] = 0.0;
    layers[0]["scale"] = 288.0 / 216.0;   // a imagem de 216 px preenche a altura visível (viewHeight 288)
    Json hills = newLayer(p, "image", "Colinas");
    normalizeLayer(hills, cols, rows);
    hills["sheet"] = shHills.getStr("id");
    hills["parallaxX"] = 0.4; hills["parallaxY"] = 0.0;
    hills["scale"] = 288.0 / 216.0;
    layers.insert(1, hills);
    Json deco = newLayer(p, "tiles", "Decoração");
    normalizeLayer(deco, cols, rows);
    deco["tileset"] = shTiles.getStr("id");
    layers.insert(2, deco);
    Json& ground = layers[3];
    ground["tileset"] = shTiles.getStr("id");
    Json plat = newLayer(p, "tiles", "Plataformas");
    normalizeLayer(plat, cols, rows);
    plat["tileset"] = shTiles.getStr("id");
    plat["solid"] = true; plat["oneWay"] = true;
    layers.insert(4, plat);
    std::string objLayer = layers[5].getStr("id");

    auto setTile = [&](Json& layer, int c, int r, int v) { layer["tiles"][(size_t)(r * cols + c)] = v; };
    Json& g = layers[3];
    for (int c = 0; c < cols; ++c) {
        if (c >= 15 && c <= 17) continue;          // buraco
        setTile(g, c, 10, 0);                       // grama
        setTile(g, c, 11, 1);                       // terra
    }
    for (int r = 0; r < 10; ++r) { setTile(g, 0, r, 2); setTile(g, cols - 1, r, 2); } // paredes de pedra
    for (int c = 24; c <= 26; ++c) setTile(g, c, 9, 3);                               // degrau de tijolo
    setTile(g, 25, 8, 3); setTile(g, 26, 8, 3);
    setTile(g, 26, 7, 3);
    Json& pl = layers[4];
    for (int c = 7; c <= 10; ++c) setTile(pl, c, 7, 4);
    for (int c = 14; c <= 18; ++c) setTile(pl, c, 6, 4);
    for (int c = 32; c <= 35; ++c) setTile(pl, c, 7, 4);
    Json& dc = layers[2];
    setTile(dc, 3, 9, 5); setTile(dc, 12, 9, 6); setTile(dc, 21, 9, 5); setTile(dc, 30, 9, 6); setTile(dc, 40, 9, 5);

    addInstance(s1, tPlayer, objLayer, 3 * ts, 10 * ts);
    addInstance(s1, tSlime, objLayer, 11 * ts, 10 * ts);
    addInstance(s1, tSlime, objLayer, 30 * ts, 10 * ts);
    const int coinCells[][2] = {{6, 9}, {8, 6}, {9, 6}, {15, 5}, {16, 5}, {17, 5}, {21, 9}, {33, 6}, {34, 6}, {38, 9}};
    for (auto& cc : coinCells) addInstance(s1, tCoin, objLayer, cc[0] * ts + ts / 2, cc[1] * ts + ts * 3 / 4);
    addInstance(s1, tFlag, objLayer, 45 * ts, 10 * ts);
    addInstance(s1, tGuide, objLayer, 7 * ts + 16, 10 * ts);
    s1["instances"][s1["instances"].size() - 1]["flip"] = true;   // olhando para o herói
    addInstance(s1, tLift, objLayer, 41 * ts + 16, 9 * ts + 32);
    p["scenes"].push(s1);

    // ---- Fase 2 (pequena, para demonstrar a troca de fase)
    Json s2 = newScene(p, "Fase 2", 24, 12, ts);
    s2["bgColor"] = "#2b2350";
    Json& l2 = s2["layers"];
    l2[0]["sheet"] = shBg.getStr("id");
    l2[0]["parallaxX"] = 0.1; l2[0]["parallaxY"] = 0.0;
    l2[0]["scale"] = 288.0 / 216.0;
    l2[0]["opacity"] = 0.5;
    l2[1]["tileset"] = shTiles.getStr("id");
    for (int c = 0; c < 24; ++c) { l2[1]["tiles"][(size_t)(10 * 24 + c)] = 2; l2[1]["tiles"][(size_t)(11 * 24 + c)] = 2; }
    for (int r = 0; r < 10; ++r) { l2[1]["tiles"][(size_t)(r * 24)] = 2; l2[1]["tiles"][(size_t)(r * 24 + 23)] = 2; }
    std::string obj2 = l2[2].getStr("id");
    addInstance(s2, tPlayer, obj2, 3 * ts, 10 * ts);
    addInstance(s2, tSlime, obj2, 14 * ts, 10 * ts);
    addInstance(s2, tFlag, obj2, 21 * ts, 10 * ts);
    p["scenes"].push(s2);

    // ---- Fase 3: isométrica (etapa 5). Não faz parte do caminho principal: abra pelo menu Fase.
    {
        Json shIso = sheet(p, "Isométrico", "images/iso.png", 384, 64, 64, 64);
        std::string tWalker = addPresetType(p, "topdownPlayer", "Herói (visto de cima)", shPlayer.getStr("id"), 0);
        Json& tw = *findById(p["objectTypes"], tWalker);
        tw["shadow"] = true;
        tw["anims"]["idle"] = pIdle; tw["anims"]["walk"] = pWalk; tw["anims"]["attack"] = pAtk;
        std::string tGhost = addPresetType(p, "enemy", "Slime perseguidor", shSlime.getStr("id"), 0);
        Json& tg = *findById(p["objectTypes"], tGhost);
        tg["shadow"] = true;
        tg["anims"]["idle"] = sWalk; tg["anims"]["walk"] = sWalk; tg["anims"]["hurt"] = sHurt;
        tg["behaviors"][0]["gravity"] = 0; tg["behaviors"][0]["mode"] = "chase";
        tg["behaviors"][0]["chaseRange"] = 200; tg["behaviors"][0]["chaseSpeed"] = 55;
        tg["behaviors"][0]["pathfinding"] = true;
        // Máquina de estados: vaga pela sala, persegue quando vê, volta para casa quando perde de vista e foge
        // com pouca vida.
        tg["behaviors"][0]["mode"] = "states";
        tg["behaviors"][0]["states"] = Json::parse(R"([
          {"id":"vagar","name":"Vagar","act":"wander","speed":35,"onEnter":[],
           "transitions":[{"to":"perseguir","when":"sees","value":5}]},
          {"id":"perseguir","name":"Perseguir","act":"chase","speed":60,
           "onEnter":[{"type":"emitParticles","target":"self","preset":"sparks","count":8}],
           "transitions":[{"to":"fugir","when":"hpBelow","value":34},{"to":"voltar","when":"notSees","value":8}]},
          {"id":"voltar","name":"Voltar para casa","act":"home","speed":45,"onEnter":[],
           "transitions":[{"to":"perseguir","when":"sees","value":4},{"to":"vagar","when":"atHome","value":0}]},
          {"id":"fugir","name":"Fugir","act":"flee","speed":75,"onEnter":[],
           "transitions":[{"to":"voltar","when":"time","value":3}]}
        ])");
        std::string tGem = addPresetType(p, "collectible", "Moeda flutuante", shCoin.getStr("id"), 0);
        Json& tc = *findById(p["objectTypes"], tGem);
        tc["shadow"] = true; tc["shadowScale"] = 0.8; tc["anims"]["idle"] = cSpin;

        const int n = 16;
        Json s3 = newScene(p, "Fase 3 (isométrica)", n, n, 32);
        s3["projection"] = "iso";
        s3["bgColor"] = "#24324a";
        s3["viewHeight"] = 320;
        Json& l3 = s3["layers"];
        l3[1]["name"] = "Chão";
        l3[1]["tileset"] = shIso.getStr("id");
        l3[1]["solid"] = false;
        Json walls = newLayer(p, "tiles", "Blocos");
        normalizeLayer(walls, n, n);
        walls["tileset"] = shIso.getStr("id");
        walls["solid"] = true;
        l3.insert(2, walls);
        l3[3]["ySort"] = true;
        auto T = [&](Json& layer, int c, int r, int v) { layer["tiles"][(size_t)(r * n + c)] = v; };
        for (int r = 0; r < n; ++r)
            for (int c = 0; c < n; ++c) T(l3[1], c, r, (c == 7 || r == 8) ? 1 : ((c * 7 + r * 3) % 11 == 0 ? 5 : 0));
        for (int r = 11; r < 14; ++r) for (int c = 11; c < 14; ++c) T(l3[1], c, r, 2);   // lago
        Json& wl = l3[2];
        for (int i = 0; i < n; ++i) { T(wl, i, 0, 3); T(wl, 0, i, 3); T(wl, i, n - 1, 3); T(wl, n - 1, i, 3); }
        for (int r = 3; r <= 6; ++r) T(wl, 4, r, 3);                                       // muro no meio
        T(wl, 10, 3, 4); T(wl, 12, 5, 4); T(wl, 3, 11, 4);                                  // árvores
        for (int r = 11; r < 14; ++r) for (int c = 11; c < 14; ++c) wl["tiles"][(size_t)(r * n + c)] = -1;
        std::string ol = l3[3].getStr("id");
        addInstance(s3, tWalker, ol, 2.5 * 32, 2.5 * 32);
        addInstance(s3, tGhost, ol, 12.5 * 32, 9.5 * 32);
        const int gems[][2] = {{6, 4}, {9, 9}, {3, 13}, {13, 3}};
        for (auto& g : gems) {
            addInstance(s3, tGem, ol, (g[0] + 0.5) * 32, (g[1] + 0.5) * 32);
            s3["instances"][s3["instances"].size() - 1]["z"] = 10;   // flutuando acima da sombra
        }
        p["scenes"].push(s3);
        std::string s3id = p["scenes"][2].getStr("id");
        Json r = Json::object();
        r["id"] = makeId(p, "ev"); r["name"] = "Pegar moeda (isométrica)"; r["enabled"] = true; r["scene"] = s3id;
        r["trigger"] = block("collision", {{"a", tWalker}, {"b", tGem}});
        r["conditions"] = Json::array();
        r["actions"] = Json::array();
        r["actions"].push(block("addItem", {{"item", "moeda"}, {"amount", 1}}));
        r["actions"].push(block("destroy", {{"target", "other"}}));
        p["events"].push(r);
        // Botões Cima/Baixo para o modo visto de cima (e escadas).
        Json up = Json::object(); up["label"] = "▲"; up["action"] = "up"; up["x"] = 0.15; up["y"] = 0.64; up["r"] = 0.075;
        Json dn = Json::object(); dn["label"] = "▼"; dn["action"] = "down"; dn["x"] = 0.15; dn["y"] = 0.95; dn["r"] = 0.065;
        p["touchControls"].push(up);
        p["touchControls"].push(dn);
    }

    // ---- Fase 4: 3D de blocos (etapa 6). Abra pelo menu Fase.
    {
        Json shB = sheet(p, "Blocos 3D", "images/blocos3d.png", 160, 32, 32, 32);
        std::string tWalker = typeIndexByName(p, "Herói (visto de cima)");
        std::string tGhost = typeIndexByName(p, "Slime perseguidor");
        std::string tGem = typeIndexByName(p, "Moeda flutuante");
        const int n = 20;
        Json s4 = newScene(p, "Fase 4 (3D)", n, n, 32);
        s4["projection"] = "3d";
        s4["bgColor"] = "#8ec9f0";
        s4["camera3d"] = Json::object();
        s4["camera3d"]["yaw"] = 0.0; s4["camera3d"]["pitch"] = 55.0; s4["camera3d"]["distance"] = 7.0; s4["camera3d"]["fov"] = 60.0;
        Json& l4 = s4["layers"];
        l4[1]["name"] = "Chão";
        l4[1]["tileset"] = shB.getStr("id");
        l4[1]["solid"] = false;
        l4[1]["height3d"] = 0.0;
        Json walls = newLayer(p, "tiles", "Muros");
        normalizeLayer(walls, n, n);
        walls["tileset"] = shB.getStr("id");
        walls["solid"] = true;
        walls["height3d"] = 1.5;
        l4.insert(2, walls);
        Json crates = newLayer(p, "tiles", "Caixas");
        normalizeLayer(crates, n, n);
        crates["tileset"] = shB.getStr("id");
        crates["solid"] = true;
        crates["height3d"] = 1.0;
        l4.insert(3, crates);
        auto T = [&](Json& layer, int c, int r, int v) { layer["tiles"][(size_t)(r * n + c)] = v; };
        for (int r = 0; r < n; ++r) for (int c = 0; c < n; ++c) T(l4[1], c, r, (c == 9 || r == 10) ? 4 : 0);
        // Lago: fundo de pedras e, por cima, uma camada de água (transparente, reflete e ondula).
        for (int r = 14; r < 17; ++r) for (int c = 3; c < 6; ++c) T(l4[1], c, r, 4);
        Json& wl = l4[2];
        for (int i = 0; i < n; ++i) { T(wl, i, 0, 1); T(wl, 0, i, 1); T(wl, i, n - 1, 1); T(wl, n - 1, i, 1); }
        for (int c = 3; c <= 7; ++c) T(wl, c, 5, 1);                                     // muro interno
        for (int r = 12; r <= 16; ++r) T(wl, 13, r, 1);
        Json& cr = l4[3];
        T(cr, 12, 4, 2); T(cr, 13, 4, 2); T(cr, 12, 5, 2); T(cr, 6, 12, 2); T(cr, 15, 9, 2);
        std::string ol = l4[4].getStr("id");
        {
            Json water = newLayer(p, "tiles", "Água");
            normalizeLayer(water, n, n);
            water["tileset"] = shB.getStr("id");
            water["water"] = true;
            water["opacity"] = 0.7;
            water["elevation3d"] = 0.06;
            for (int r = 14; r < 17; ++r) for (int c = 3; c < 6; ++c) T(water, c, r, 3);
            l4.push(water);   // depois da camada de objetos: não muda os índices das outras
        }
        // Modelos 3D importados (gerados por tools/gen_demo_models.py): .glb com cores, .glb com
        // textura embutida e .obj + .mtl. Em fases 2D esses objetos usam o sprite indicado.
        const char* models[][3] = {{"Árvore", "models/arvore.glb", "5"}, {"Baú", "models/bau.glb", "6"},
                                   {"Pedra", "models/pedra.obj", "2"}};
        std::string modelType[3];
        for (int i = 0; i < 3; ++i) {
            Json md = Json::object();
            md["id"] = makeId(p, "model"); md["name"] = models[i][0]; md["file"] = models[i][1];
            p["models"].push(md);
            modelType[i] = addPresetType(p, i == 1 ? "decoration" : "solidBlock", (std::string(models[i][0]) + " 3D").c_str(),
                                         shTiles.getStr("id"), std::atoi(models[i][2]));
            Json& t = *findById(p["objectTypes"], modelType[i]);
            t["model"] = md.getStr("id");
            t["w"] = i == 0 ? 24 : 26; t["h"] = i == 0 ? 56 : 20;
            t["shadow"] = true;
            t["shadowScale"] = i == 0 ? 1.6 : 1.0;
        }
        // Modelos animados: o herói vira o boneco com esqueleto (Idle/Walk/Attack) e as moedas giram.
        const char* animated[][2] = {{"Boneco", "models/boneco.glb"}, {"Moeda 3D", "models/moeda3d.glb"}};
        std::string animatedId[2];
        for (int i = 0; i < 2; ++i) {
            Json md = Json::object();
            md["id"] = animatedId[i] = makeId(p, "model"); md["name"] = animated[i][0]; md["file"] = animated[i][1];
            p["models"].push(md);
        }
        (*findById(p["objectTypes"], tWalker))["model"] = animatedId[0];
        (*findById(p["objectTypes"], tWalker))["modelScale"] = 2.2;
        (*findById(p["objectTypes"], tGem))["model"] = animatedId[1];
        const int treesAt[][2] = {{3, 8}, {15, 13}, {17, 7}, {6, 17}};
        for (auto& tr : treesAt) addInstance(s4, modelType[0], ol, (tr[0] + 0.5) * 32, (tr[1] + 1) * 32);
        addInstance(s4, modelType[1], ol, 11.5 * 32, 12 * 32);
        addInstance(s4, modelType[2], ol, 7.5 * 32, 8 * 32);
        addInstance(s4, modelType[2], ol, 16.5 * 32, 17 * 32);
        addInstance(s4, tWalker, ol, 9.5 * 32, 14.5 * 32);
        addInstance(s4, tGhost, ol, 15.5 * 32, 3.5 * 32);
        // (12,4) fica em cima de uma caixa: só dá para pegar pulando (botão A).
        const int gems[][2] = {{4, 3}, {16, 15}, {2, 10}, {11, 8}, {17, 2}, {12, 4}};
        for (auto& g : gems) {
            addInstance(s4, tGem, ol, (g[0] + 0.5) * 32, (g[1] + 0.5) * 32);
            s4["instances"][s4["instances"].size() - 1]["z"] = 10;
        }
        // Guarda: patrulha um caminho retangular e só persegue o herói se o enxergar.
        {
            Json pa = Json::object();
            pa["id"] = makeId(p, "path");
            pa["name"] = "Ronda do guarda";
            pa["scene"] = s4.getStr("id");
            pa["loop"] = true;
            Json pts = Json::array();
            const double corners[][2] = {{14.5, 1.5}, {17.5, 1.5}, {17.5, 6.5}, {14.5, 6.5}};
            for (auto& c : corners) {
                Json pt = Json::array();
                pt.push(c[0] * 32);
                pt.push(c[1] * 32);
                pts.push(pt);
            }
            pa["points"] = pts;
            p["paths"].push(pa);
            std::string tGuard = addPresetType(p, "enemy", "Guarda", shSlime.getStr("id"), 0);
            Json& gt = *findById(p["objectTypes"], tGuard);
            gt["shadow"] = true;
            gt["anims"]["idle"] = sWalk; gt["anims"]["walk"] = sWalk; gt["anims"]["hurt"] = sHurt;
            gt["behaviors"][0]["gravity"] = 0; gt["behaviors"][0]["mode"] = "patrolChase";
            gt["behaviors"][0]["chaseRange"] = 160; gt["behaviors"][0]["chaseSpeed"] = 70;
            gt["behaviors"][0]["needSight"] = true;
            Json fp = behavior("followPath");
            fp["path"] = pa.getStr("id");
            fp["speed"] = 50;
            fp["wait"] = 0.5;
            gt["behaviors"].push(fp);
            addInstance(s4, tGuard, ol, 14.5 * 32, 1.5 * 32);
        }
        // Fogueira: pedras com fogo e fumaça (dois comportamentos Partículas).
        {
            std::string tFire = addPresetType(p, "decoration", "Fogueira", "", 0);
            Json& ft = *findById(p["objectTypes"], tFire);
            ft["ambientSound"] = "snd_fogo";   // crepita mais alto ao chegar perto
            ft["ambientRange"] = 7;
            ft["model"] = p["models"][2].getStr("id");
            ft["modelScale"] = 0.6;
            ft["w"] = 20; ft["h"] = 14;
            for (const char* pr : {"fire", "smoke"}) {
                Json b = behavior("particles");
                b["preset"] = pr;
                ft["behaviors"].push(b);
            }
            addInstance(s4, tFire, ol, 8.5 * 32, 7.5 * 32);
            // Cutscene curta ao encostar na fogueira: câmera aproxima, texto, câmera volta.
            Json cs = Json::object();
            cs["id"] = makeId(p, "cutscene");
            cs["name"] = "Descanso na fogueira";
            cs["skippable"] = true;
            Json steps = Json::array();
            steps.push(block("csCamera", {{"target", "object"}, {"object", tFire}, {"zoom", 1.6}, {"seconds", 1.0}, {"wait", true}}));
            steps.push(block("csText", {{"text", "Que fogueira quentinha... hora de descansar."}, {"seconds", 2.0}}));
            steps.push(block("heal", {{"target", "self"}, {"amount", 10}}));
            steps.push(block("csCamera", {{"target", "back"}, {"zoom", 1.0}, {"seconds", 0.8}, {"wait", true}}));
            cs["steps"] = steps;
            p["cutscenes"].push(cs);
            Json r2 = rule(p, "Fogueira: cutscene", block("collision", {{"a", tWalker}, {"b", tFire}}), {},
                           {block("playCutscene", {{"cutscene", cs.getStr("id")}})}, s4.getStr("id"));
            p["events"].push(r2);
        }
        p["scenes"].push(s4);
        std::string s4id = p["scenes"][3].getStr("id");
        Json r = Json::object();
        r["id"] = makeId(p, "ev"); r["name"] = "Pegar moeda (3D)"; r["enabled"] = true; r["scene"] = s4id;
        r["trigger"] = block("collision", {{"a", tWalker}, {"b", tGem}});
        r["conditions"] = Json::array();
        r["actions"] = Json::array();
        r["actions"].push(block("addItem", {{"item", "moeda"}, {"amount", 1}}));
        r["actions"].push(block("destroy", {{"target", "other"}}));
        p["events"].push(r);
        Json rot = Json::object();
        rot["id"] = makeId(p, "ev"); rot["name"] = "Girar câmera (3D)"; rot["enabled"] = true; rot["scene"] = s4id;
        rot["trigger"] = block("button", {{"input", "action1"}});
        rot["conditions"] = Json::array();
        rot["actions"] = Json::array();
        rot["actions"].push(block("camera3d", {{"turn", 90}}));
        p["events"].push(rot);
        Json rb = Json::object(); rb["label"] = "⟳"; rb["action"] = "action1"; rb["x"] = 0.93; rb["y"] = 0.12; rb["r"] = 0.06;
        p["touchControls"].push(rb);

        // Fase 5 (relevo): morros e um vale com lago, árvores nos morros, o herói andando pelo terreno.
        {
            const int m = 24;
            Json s5 = newScene(p, "Fase 5 (relevo)", m, m, 32);
            s5["projection"] = "3d";
            s5["bgColor"] = "#8ec9f0";
            s5["camera3d"] = Json::object();
            s5["camera3d"]["yaw"] = 0.0; s5["camera3d"]["pitch"] = 50.0; s5["camera3d"]["distance"] = 8.0; s5["camera3d"]["fov"] = 60.0;
            Json& l5 = s5["layers"];
            l5[1]["name"] = "Chão (relevo)";
            l5[1]["tileset"] = shB.getStr("id");
            l5[1]["solid"] = false;
            l5[1]["height3d"] = 0.0;
            l5[1]["terrain"] = true;
            auto hAt = [](int c, int r) {
                auto bump = [&](double cx, double cy, double h, double s) {
                    double d2 = (c - cx) * (c - cx) + (r - cy) * (r - cy);
                    return h * std::exp(-d2 / s);
                };
                return bump(6, 7, 2.8, 18) + bump(18, 16, 2.0, 14) - bump(15, 6, 1.6, 10) + 0.35 * std::sin(c * 0.5) * std::cos(r * 0.4);
            };
            Json hs = Json::array();
            for (int r = 0; r <= m; ++r) for (int c = 0; c <= m; ++c) hs.push(std::round(hAt(c, r) * 100) / 100);
            s5["terrain"] = Json::object();
            s5["terrain"]["heights"] = hs;
            for (int r = 0; r < m; ++r)
                for (int c = 0; c < m; ++c) {
                    double hc = (hAt(c, r) + hAt(c + 1, r) + hAt(c, r + 1) + hAt(c + 1, r + 1)) / 4;
                    l5[1]["tiles"][(size_t)(r * m + c)] = hc < -0.4 ? 4 : 0;   // fundo do vale: pedras
                }
            Json lake = newLayer(p, "tiles", "Lago");
            normalizeLayer(lake, m, m);
            lake["tileset"] = shB.getStr("id");
            lake["water"] = true;
            lake["opacity"] = 0.7;
            lake["elevation3d"] = -0.6;
            lake["waterDepth"] = 1.2;
            for (int r = 0; r < m; ++r)
                for (int c = 0; c < m; ++c) {
                    double lo = std::min(std::min(hAt(c, r), hAt(c + 1, r)), std::min(hAt(c, r + 1), hAt(c + 1, r + 1)));
                    if (lo < -0.6) lake["tiles"][(size_t)(r * m + c)] = 3;
                }
            l5.insert(2, lake);
            std::string ol5 = l5[3].getStr("id");
            addInstance(s5, tWalker, ol5, 3.5 * 32, 19.5 * 32);
            const int trees5[][2] = {{5, 6}, {7, 8}, {19, 15}, {17, 17}, {3, 3}, {21, 5}};
            for (auto& tr : trees5) addInstance(s5, modelType[0], ol5, (tr[0] + 0.5) * 32, (tr[1] + 1) * 32);
            p["scenes"].push(s5);
        }
    }

    std::string s1id = p["scenes"][0].getStr("id"), s2id = p["scenes"][1].getStr("id");
    p["settings"]["startScene"] = s1id;
    // Minimapa no HUD (canto de baixo à direita), com moedas, bandeira e guia marcados.
    (*findById(p["objectTypes"], tCoin))["minimap"] = "item";
    (*findById(p["objectTypes"], tFlag))["minimap"] = "goal";
    (*findById(p["objectTypes"], tGuide))["minimap"] = "npc";
    p["hud"] = Json::parse(R"J({"elements":[
      {"kind":"health","x":0.02,"y":0.03,"size":1.2,"color":"#ff5a6e"},
      {"kind":"items","x":0.02,"y":0.11,"size":1.0,"color":"#ffffff"},
      {"kind":"quests","x":0.62,"y":0.03,"size":0.9,"color":"#ffffff"},
      {"kind":"minimap","x":0.80,"y":0.12,"size":1.0,"color":"#ffffff","explore":false,"reveal":6}]})J");
    p["settings"]["transition"]["type"] = "circle";   // fecha num círculo no herói ao trocar de fase
    p["settings"]["transition"]["seconds"] = 0.8;

    // ---- Regras (eventos)
    Json& ev = p["events"];
    ev.push(rule(p, "Início da fase 1", block("start", {}), {},
                 {block("startQuest", {{"quest", "q_moedas"}}),
                  block("message", {{"text", "Colete as moedas e chegue à bandeira!"}, {"seconds", 3}})},
                 s1id));
    ev.push(rule(p, "Pegar moeda", block("collision", {{"a", tPlayer}, {"b", tCoin}}), {},
                 {block("addItem", {{"item", "moeda"}, {"amount", 1}}), block("playSound", {{"sound", sndIds[0]}}),
                  block("emitParticles", {{"target", "other"}, {"preset", "sparks"}, {"count", 16}}),
                  block("destroy", {{"target", "other"}})}));
    ev.push(rule(p, "Todas as moedas", block("everyFrame", {}),
                 {block("count", {{"object", tCoin}, {"op", "=="}, {"value", 0}}),
                  block("questState", {{"quest", "q_moedas"}, {"state", "active"}})},
                 {block("completeQuest", {{"quest", "q_moedas"}}),
                  block("addItem", {{"item", "espada"}, {"amount", 1}}), block("equip", {{"item", "espada"}}),
                  block("addItem", {{"item", "pocao"}, {"amount", 2}}),
                  block("message", {{"text", "Missão concluída! Você ganhou uma espada."}, {"seconds", 3}})},
                 s1id));
    ev.push(rule(p, "Herói levou dano", block("collision", {{"a", tSlime}, {"b", tPlayer}}), {},
                 {block("playSound", {{"sound", sndIds[2]}})}));
    ev.push(rule(p, "Herói morreu", block("death", {{"object", tPlayer}}), {},
                 {block("message", {{"text", "Você perdeu! Tente de novo."}, {"seconds", 2}}), block("restartScene", {})}));
    ev.push(rule(p, "Chegou na bandeira (fase 1)", block("collision", {{"a", tPlayer}, {"b", tFlag}}), {},
                 {block("message", {{"text", "Fase 1 concluída!"}, {"seconds", 2}}),
                  block("goToScene", {{"scene", s2id}})},
                 s1id));
    ev.push(rule(p, "Chegou na bandeira (fase 2)", block("collision", {{"a", tPlayer}, {"b", tFlag}}), {},
                 {block("endGame", {{"text", "Fim do exemplo. Parabéns!"}})}, s2id));
    // Salva ao começar a fase 2 (a troca de fase só acontece no fim do passo; salvar junto
    // com "ir para a fase" gravaria a fase antiga).
    ev.push(rule(p, "Salvar ao chegar na fase 2", block("start", {}), {}, {block("saveGame", {})}, s2id));
    ev.push(rule(p, "Conversar com o guia", block("enterArea", {{"area", tGuide}}), {},
                 {block("showDialog", {{"dialog", "dlg_guia"}})}, s1id));
    ev.push(rule(p, "Pulo com som", block("button", {{"input", "jump"}}),
                 {block("onGround", {{"target", "player"}})}, {block("playSound", {{"sound", sndIds[1]}})}));

    normalizeProject(p);
    // Grava os sons gerados (efeitos sonoros do editor) que ainda não existem na pasta.
    for (auto& s : p["sounds"].items()) {
        if (!s.get("sfx").isObject() || s.getStr("file").empty()) continue;
        std::string path = joinPath(dir, s.getStr("file")), tmp;
        if (readTextFile(path, tmp)) continue;
        makeDirs(joinPath(dir, "sounds"));
        writeWav(path, sfxSynth(sfxFromJson(s.get("sfx")), 22050), 22050);
    }
    return saveProject(dir, p, err);
}

} // namespace mg
