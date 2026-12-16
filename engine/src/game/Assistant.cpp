// Assistant.cpp - assistente de criação por texto (ver Assistant.h).
#include "Assistant.h"
#include "Blueprint.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "Catalog.h"
#include "Project.h"

namespace mg {

// ---------------------------------------------------------------- leitura da frase

// Minúsculas e sem acento (UTF-8 do português), para comparar palavras-chave.
static std::string fold(const std::string& s) {
    static const struct { const char* from; char to; } kAcc[] = {
        {"á", 'a'}, {"à", 'a'}, {"â", 'a'}, {"ã", 'a'}, {"ä", 'a'}, {"Á", 'a'}, {"À", 'a'}, {"Â", 'a'}, {"Ã", 'a'},
        {"é", 'e'}, {"ê", 'e'}, {"è", 'e'}, {"É", 'e'}, {"Ê", 'e'}, {"í", 'i'}, {"Í", 'i'}, {"ó", 'o'}, {"ô", 'o'},
        {"õ", 'o'}, {"Ó", 'o'}, {"Ô", 'o'}, {"Õ", 'o'}, {"ú", 'u'}, {"ü", 'u'}, {"Ú", 'u'}, {"ç", 'c'}, {"Ç", 'c'}};
    std::string out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x80) { out += (char)std::tolower(c); ++i; continue; }
        bool done = false;
        for (auto& a : kAcc) {
            size_t n = std::char_traits<char>::length(a.from);
            if (s.compare(i, n, a.from) == 0) { out += a.to; i += n; done = true; break; }
        }
        if (!done) { out += s[i]; ++i; }
    }
    return " " + out + " ";
}

// Posição da primeira palavra-chave encontrada (npos = nenhuma).
static size_t findAny(const std::string& t, std::initializer_list<const char*> keys) {
    size_t best = std::string::npos;
    for (auto k : keys) {
        size_t p = t.find(k);
        if (p != std::string::npos && p < best) best = p;
    }
    return best;
}
static bool hasAny(const std::string& t, std::initializer_list<const char*> keys) { return findAny(t, keys) != std::string::npos; }

// Número escrito antes da palavra (algarismos ou "um" a "vinte").
static int numberBefore(const std::string& t, size_t pos) {
    if (pos == std::string::npos || pos == 0) return -1;
    size_t e = pos;
    while (e > 0 && t[e - 1] == ' ') --e;
    size_t b = e;
    while (b > 0 && t[b - 1] != ' ') --b;
    std::string w = t.substr(b, e - b);
    if (w.empty()) return -1;
    if (std::all_of(w.begin(), w.end(), [](char c) { return c >= '0' && c <= '9'; })) return std::atoi(w.c_str());
    static const char* kWords[] = {"zero", "um", "dois", "tres", "quatro", "cinco", "seis", "sete", "oito", "nove", "dez",
                                   "onze", "doze", "treze", "quatorze", "quinze", "dezesseis", "dezessete", "dezoito",
                                   "dezenove", "vinte"};
    for (int i = 0; i <= 20; ++i) if (w == kWords[i]) return i;
    if (w == "uma" || w == "duas") return w == "uma" ? 1 : 2;
    return -1;
}

struct EnemyInfo {
    const char* id;       // id na biblioteca (arquivo imagens/<id>.png)
    const char* name;     // nome do tipo de objeto
    const char* plural;   // para o resumo
    std::initializer_list<const char*> keys;
};
static const EnemyInfo kEnemies[] = {
    {"zumbi", "Zumbi", "zumbis", {"zumbi", "zombie", "morto-vivo", "mortos-vivos", "morto vivo", "mortos vivos"}},
    {"esqueleto", "Esqueleto", "esqueletos", {"esquelet", "caveira", "skeleton"}},
    {"fantasma", "Fantasma", "fantasmas", {"fantasm", "espirito", "assombracao", "ghost"}},
    {"morcego", "Morcego", "morcegos", {"morceg", "vampir", " bat "}},
    {"slime_lava", "Slime de lava", "slimes de lava", {"slime de lava", "slimes de lava", "lava", "fogo"}},
    {"slime_verde", "Slime", "slimes", {"slime", "gosma", "geleca", "meleca"}},
};

struct ThemeInfo {
    const char* id;
    const char* name;            // "na floresta"
    std::initializer_list<const char*> keys;
    const char* defaultEnemy;
    bool dark;                   // escuro por padrão (caverna, cemitério)
};
static const ThemeInfo kThemes[] = {
    {"floresta", "floresta", {"floresta", "mata", "bosque", "selva", "arvore", "jardim", "campo"}, "slime_verde", false},
    {"caverna", "caverna", {"caverna", "mina", "gruta", "subterran", "tunel"}, "morcego", true},
    {"castelo", "castelo", {"castelo", "masmorra", "dungeon", "fortaleza", "calabouco", "ruina", "templo"}, "esqueleto", false},
    {"neve", "neve", {"neve", "gelo", "inverno", "congelad", "artic", "polo norte", "nevasca"}, "fantasma", false},
    {"deserto", "deserto", {"deserto", "areia", "piramide", "egito", "duna", "oasis"}, "esqueleto", false},
    {"cemiterio", "cemitério", {"cemiterio", "tumulo", "lapide", "assombrad", "terror", "halloween", "tumba"}, "zumbi", true},
};

Json assistantPlan(const std::string& text, const std::string& defaultStyle) {
    const std::string t = fold(text);
    Json plan = Json::object();
    plan["text"] = text;

    // Estilo (modalidade).
    std::string style;
    if (hasAny(t, {"primeira pessoa", "1a pessoa", "1 pessoa", "fps", "tiro", "atirador", "shooter", "first person",
                   "pelos olhos"}))
        style = "fps";
    else if (hasAny(t, {"2.5d", "2,5d", "2 5d", "isometric", "vista de cima", "visto de cima", "top down", "topdown",
                        "de cima"}))
        style = "topdown";
    else if (hasAny(t, {" 3d", "3d ", "terceira pessoa", "tres dimens"}))
        style = "3d";
    else if (hasAny(t, {" 2d", "2d ", "plataforma", "de lado", "side scroll", "mario"}))
        style = "platform";
    else
        style = (defaultStyle == "platform" || defaultStyle == "topdown" || defaultStyle == "fps") ? defaultStyle : "3d";
    plan["style"] = style;

    // Cenário: o que aparece primeiro na frase.
    const ThemeInfo* theme = &kThemes[0];
    size_t bestPos = std::string::npos;
    for (auto& th : kThemes) {
        size_t p = findAny(t, th.keys);
        if (p < bestPos) { bestPos = p; theme = &th; }
    }
    plan["theme"] = theme->id;
    plan["themeKnown"] = bestPos != std::string::npos;

    // Hora do dia e clima.
    std::string time = "day";
    if (hasAny(t, {"noite", "noturn", "escur", "madrugada", "luar", "lua cheia", "meia-noite", "meia noite"})) time = "night";
    else if (hasAny(t, {"por do sol", "entardecer", "anoitecer", "crepusculo", "fim de tarde", "a tarde", "amanhecer"}))
        time = "sunset";
    else if (hasAny(t, {" dia ", "de dia", "ensolarad", "manha", "sol "})) time = "day";
    else if (theme->dark) time = "night";
    plan["time"] = time;
    plan["fog"] = hasAny(t, {"neblina", "nevoa", "bruma", "nebulos", "fumaca"}) ||
                  (std::string(theme->id) == "cemiterio" && !hasAny(t, {"sem neblina"}));
    plan["water"] = hasAny(t, {"lago", " rio", "agua", " mar ", "lagoa", "pantano", "praia", "riacho"});
    plan["chest"] = hasAny(t, {" bau", "baus", "tesouro"});
    plan["coins"] = !hasAny(t, {"sem moeda", "nenhuma moeda"});
    plan["hills"] = hasAny(t, {"morro", "montanha", "colina", "relevo", "vale", "duna"}) ||
                    ((std::string(theme->id) == "floresta" || std::string(theme->id) == "neve" ||
                      std::string(theme->id) == "deserto") && !hasAny(t, {"plano", "reto"}));
    std::string size = "medium";
    if (hasAny(t, {"pequen", "curta", "rapida"})) size = "small";
    else if (hasAny(t, {"grande", "enorme", "gigante", "longa", "imensa"})) size = "large";
    plan["size"] = size;
    std::string diff = "normal";
    if (hasAny(t, {"facil", "crianca", "tranquil"})) diff = "easy";
    else if (hasAny(t, {"dificil", "desafi", "hardcore", "impossivel"})) diff = "hard";
    plan["difficulty"] = diff;

    // Inimigos: os citados (com quantidade, se houver) ou o do cenário.
    Json enemies = Json::array();
    bool none = hasAny(t, {"sem inimigo", "sem monstro", "pacific", "nenhum inimigo"});
    int defaultCount = diff == "easy" ? 3 : diff == "hard" ? 9 : (style == "fps" ? 6 : 5);
    if (size == "large") defaultCount += 3;
    if (size == "small") defaultCount = std::max(2, defaultCount - 2);
    if (hasAny(t, {"muitos", "muitas", "horda", "varios", "varias", "um monte", "cheio de", "cheia de"})) defaultCount += 5;
    if (hasAny(t, {"poucos", "poucas", "alguns", "algumas"})) defaultCount = std::max(2, defaultCount - 2);
    if (!none) {
        bool lavaTaken = false;
        for (auto& e : kEnemies) {
            size_t p = findAny(t, e.keys);
            if (p == std::string::npos) continue;
            if (std::string(e.id) == "slime_verde" && lavaTaken) {
                // "slime" que só aparece como "slime(s) de lava" não é slime verde.
                bool plain = false;
                for (size_t q = t.find("slime"); q != std::string::npos; q = t.find("slime", q + 1))
                    if (t.compare(q, 13, "slime de lava") != 0 && t.compare(q, 14, "slimes de lava") != 0) plain = true;
                if (!plain) continue;
            }
            if (std::string(e.id) == "slime_lava") {
                // "lava"/"fogo" só contam como inimigo se falar de slime/monstro de lava.
                if (!hasAny(t, {"slime de lava", "slimes de lava", "monstro de lava", "monstros de lava", "monstro de fogo"}))
                    continue;
                lavaTaken = true;
            }
            int n = numberBefore(t, p);
            Json en = Json::object();
            en["id"] = e.id;
            en["count"] = n > 0 ? std::min(n, 30) : -1;
            enemies.push(en);
        }
        if (enemies.size() == 0) {
            Json en = Json::object();
            en["id"] = theme->defaultEnemy;
            en["count"] = -1;
            enemies.push(en);
        }
        // Quem não disse quantos divide o padrão.
        int unspecified = 0;
        for (auto& en : enemies.items()) if (en.getInt("count") < 0) ++unspecified;
        for (auto& en : enemies.items())
            if (en.getInt("count") < 0) en["count"] = std::max(1, (defaultCount + unspecified - 1) / std::max(1, unspecified));
    }
    plan["enemies"] = enemies;

    // Resumo legível.
    static const char* kStyleName[][2] = {{"platform", "2D de plataforma"}, {"topdown", "2,5D vista de cima"},
                                          {"3d", "3D"}, {"fps", "3D em primeira pessoa (tiro)"}};
    std::string sum = "Fase ";
    for (auto& s : kStyleName) if (style == s[0]) sum += s[1];
    std::string tn = theme->name;
    sum += (tn == "neve" ? " na " : (tn == "castelo" || tn == "deserto" || tn == "cemitério") ? " no " : " na ") + tn;
    sum += (time == "night" && tn == "caverna") ? ", no escuro" : time == "night" ? ", à noite" : time == "sunset" ? ", no pôr do sol" : ", de dia";
    if (plan.getBool("fog")) sum += ", com neblina";
    if (plan.getBool("hills") && style != "platform" && style != "topdown") sum += ", com morros";
    if (plan.getBool("water")) sum += ", com água";
    if (enemies.size() == 0) sum += ", sem inimigos";
    for (size_t i = 0; i < enemies.size(); ++i) {
        const Json& en = enemies[i];
        for (auto& e : kEnemies)
            if (en.getStr("id") == e.id) {
                int n = en.getInt("count");
                sum += (i == 0 ? ", " : (i + 1 == enemies.size() ? " e " : ", ")) + std::to_string(n) + " " +
                       (n == 1 ? std::string(e.name) : std::string(e.plural));
            }
    }
    if (plan.getBool("coins")) sum += ", moedas para pegar";
    if (plan.getBool("chest")) sum += ", um baú de tesouro";
    sum += ".";
    plan["summary"] = sum;
    return plan;
}

// ---------------------------------------------------------------- arquivos da biblioteca

struct Sprite {
    const char* id;
    int frames, fw, fh, w, h;
    bool flying;
};
static const Sprite kSprites[] = {
    {"zumbi", 8, 32, 32, 14, 28, false},     {"esqueleto", 4, 32, 32, 14, 28, false},
    {"fantasma", 4, 32, 32, 16, 22, true},   {"morcego", 4, 32, 32, 18, 12, true},
    {"slime_verde", 4, 32, 32, 22, 14, false}, {"slime_lava", 4, 32, 32, 22, 14, false},
    {"arvore", 1, 64, 64, 16, 56, false},    {"pinheiro_neve", 1, 64, 64, 16, 58, false},
    {"cacto", 1, 64, 64, 14, 50, false},     {"lapide", 1, 64, 64, 22, 30, false},
};
static const Sprite* sprite(const std::string& id) {
    for (auto& s : kSprites) if (id == s.id) return &s;
    return nullptr;
}

// Enfeite principal de cada cenário (sprite da biblioteca; vazio = usa o modelo 3D "Árvore 3D" do exemplo).
static std::string sceneryFor(const std::string& theme, bool is3d) {
    if (theme == "floresta") return is3d ? "" : "arvore";
    if (theme == "neve") return "pinheiro_neve";
    if (theme == "deserto") return "cacto";
    if (theme == "cemiterio") return "lapide";
    return "";
}
static std::string background(const Json& plan) {
    std::string th = plan.getStr("theme"), time = plan.getStr("time");
    if (th == "caverna") return "fundo_caverna";
    if (time == "night") return "fundo_noite";
    if (time == "sunset") return "fundo_por_do_sol";
    return "fundo_dia";
}
static std::string tileset2d(const std::string& theme) {
    return "blocos_" + std::string(theme == "cemiterio" ? "floresta" : theme);
}

Json assistantFiles(const Json& plan) {
    std::vector<std::string> imgs;
    std::string style = plan.getStr("style"), theme = plan.getStr("theme");
    bool is3d = style == "3d" || style == "fps";
    for (auto& en : plan.get("enemies").items()) imgs.push_back(en.getStr("id"));
    std::string sc = sceneryFor(theme, is3d);
    if (!sc.empty()) imgs.push_back(sc);
    if (theme == "cemiterio" && !is3d) imgs.push_back("arvore");
    if (is3d) imgs.push_back("blocos3d_" + theme);
    else if (style == "platform") { imgs.push_back(tileset2d(theme)); imgs.push_back(background(plan)); }
    else imgs.push_back(background(plan));
    Json files = Json::array();
    std::vector<std::string> seen;
    for (auto& i : imgs) {
        if (std::find(seen.begin(), seen.end(), i) != seen.end()) continue;
        seen.push_back(i);
        Json f = Json::object();
        f["from"] = "imagens/" + i + ".png";
        f["to"] = "images/" + i + ".png";
        files.push(f);
    }
    return files;
}

// ---------------------------------------------------------------- montagem

namespace {

// Gerador fixo (mesma frase, mesma fase).
struct Rng {
    uint32_t s;
    explicit Rng(const std::string& seed) : s(2166136261u) {
        for (unsigned char c : seed) { s ^= c; s *= 16777619u; }
        if (!s) s = 1;
    }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    int range(int a, int b) { return b <= a ? a : a + (int)(next() % (uint32_t)(b - a)); }   // [a, b)
    double unit() { return (next() & 0xFFFFFF) / double(0x1000000); }
};

Json beh(const char* type) {
    Json b = Json::object();
    b["type"] = type;
    applyCatalogDefaults("behaviors", b);
    return b;
}

std::string addSheet(Json& p, const std::string& name, const std::string& file, int iw, int ih, int fw, int fh) {
    for (auto& s : p["sheets"].items()) if (s.getStr("file") == file) return s.getStr("id");
    Json s = Json::object();
    std::string id = makeId(p, "sheet");
    s["id"] = id; s["name"] = name; s["file"] = file;
    s["imgW"] = iw; s["imgH"] = ih; s["frameW"] = fw; s["frameH"] = fh;
    p["sheets"].push(s);
    return id;
}

std::string addAnim(Json& p, const std::string& sheet, const std::string& name, std::initializer_list<int> frames,
                    double fps, bool loop = true) {
    Json a = Json::object();
    std::string id = makeId(p, "anim");
    a["id"] = id; a["name"] = name; a["sheet"] = sheet; a["fps"] = fps; a["loop"] = loop;
    Json f = Json::array();
    for (int i : frames) f.push(i);
    a["frames"] = f;
    p["animations"].push(a);
    return id;
}

std::string typeByName(Json& p, const std::string& name) {
    for (auto& t : p["objectTypes"].items()) if (t.getStr("name") == name) return t.getStr("id");
    return "";
}
Json* typeById(Json& p, const std::string& id) { return findById(p["objectTypes"], id); }

void place(Json& sc, const std::string& type, const std::string& layer, double x, double y, double z = 0) {
    if (type.empty()) return;
    Json in = Json::object();
    int uid = sc.getInt("nextUid", 1);
    sc["nextUid"] = uid + 1;
    in["uid"] = uid; in["type"] = type; in["layer"] = layer; in["x"] = x; in["y"] = y;
    in["z"] = z; in["flip"] = false; in["vars"] = Json::object();
    sc["instances"].push(in);
}

Json obj(std::initializer_list<std::pair<const char*, Json>> kv) {
    Json o = Json::object();
    for (auto& e : kv) o[e.first] = e.second;
    return o;
}

Json block(const char* type, std::initializer_list<std::pair<const char*, Json>> kv) {
    Json b = Json::object();
    b["type"] = type;
    for (auto& e : kv) b[e.first] = e.second;
    return b;
}

void addRule(Json& p, const std::string& name, Json trigger, std::vector<Json> conds, std::vector<Json> acts,
             const std::string& scene) {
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
    p["events"].push(r);
}

Json tilesLayer(Json& p, const std::string& name, int cols, int rows) {
    Json l = newLayer(p, "tiles", name);
    Json t = Json::array();
    for (int i = 0; i < cols * rows; ++i) t.push(-1);
    l["tiles"] = t;
    return l;
}

// Remove de qualquer lista (fora "scenes") o que aponta para uma fase removida ("scene": id).
void dropSceneRefs(Json& j, const std::vector<std::string>& gone) {
    if (j.isArray()) {
        for (size_t i = j.size(); i-- > 0;) {
            Json& e = j[i];
            if (e.isObject() && e.has("scene") && e.get("scene").isString() &&
                std::find(gone.begin(), gone.end(), e.getStr("scene")) != gone.end())
                j.erase(i);
            else
                dropSceneRefs(e, gone);
        }
    } else if (j.isObject()) {
        for (auto& m : j.members()) {
            if (m.first == "scenes") continue;
            dropSceneRefs(j[m.first], gone);
        }
    }
}

struct Grid {
    int n, m;   // colunas, linhas
    std::vector<uint8_t> busy;
    Grid(int c, int r) : n(c), m(r), busy((size_t)(c * r), 0) {}
    bool free(int c, int r) const { return c >= 0 && r >= 0 && c < n && r < m && !busy[(size_t)(r * n + c)]; }
    void take(int c, int r) { if (c >= 0 && r >= 0 && c < n && r < m) busy[(size_t)(r * n + c)] = 1; }
};

// Procura uma casa livre longe do herói (minDist em tiles); marca como ocupada.
bool freeCell(Grid& g, Rng& rng, int hc, int hr, double minDist, int margin, int& oc, int& orow) {
    for (int tries = 0; tries < 400; ++tries) {
        int c = rng.range(margin, g.n - margin), r = rng.range(margin, g.m - margin);
        double d = std::hypot(c - hc, r - hr);
        if (!g.free(c, r) || d < minDist) continue;
        g.take(c, r);
        oc = c; orow = r;
        return true;
    }
    return false;
}

const EnemyInfo* enemyInfo(const std::string& id) {
    for (auto& e : kEnemies) if (id == e.id) return &e;
    return nullptr;
}

} // namespace

bool createAssistantProject(const std::string& dir, const Json& plan, const std::string& name, std::string& err) {
    const std::string style = plan.getStr("style", "3d"), theme = plan.getStr("theme", "floresta"),
                      time = plan.getStr("time", "day");
    const bool is3d = style == "3d" || style == "fps", platform = style == "platform", iso = style == "topdown";
    if (!createTemplateProject(dir, style, name, err)) return false;
    Json p;
    if (!loadProject(dir, p, err)) return false;
    Rng rng(plan.getStr("text") + "|" + style);
    const int ts = 32;
    const bool night = time == "night", sunset = time == "sunset";
    const std::string size = plan.getStr("size", "medium"), diff = plan.getStr("difficulty", "normal");

    // Fase antiga (do modelo) de onde vêm câmera e configurações; depois ela sai.
    Json old = p["scenes"][0];
    std::vector<std::string> gone;
    for (auto& s : p["scenes"].items()) gone.push_back(s.getStr("id"));

    // Tipos do modelo.
    std::string hero = typeByName(p, platform ? "Herói" : style == "fps" ? "Herói (primeira pessoa)" : "Herói (visto de cima)");
    std::string coin = typeByName(p, platform ? "Moeda" : "Moeda flutuante");
    if (hero.empty()) { err = "assistente: o modelo não tem herói"; return false; }

    // Inimigos: um tipo por espécie, com a arte da biblioteca.
    struct EnemyType { std::string type; int count; bool flying; };
    std::vector<EnemyType> foes;
    for (auto& en : plan.get("enemies").items()) {
        const Sprite* sp = sprite(en.getStr("id"));
        const EnemyInfo* info = enemyInfo(en.getStr("id"));
        if (!sp || !info) continue;
        std::string file = "images/" + std::string(sp->id) + ".png";
        std::string sh = addSheet(p, info->name, file, sp->fw * sp->frames, sp->fh, sp->fw, sp->fh);
        std::string t = addPresetType(p, "enemy", info->name, sh, 0);
        Json& ty = *typeById(p, t);
        ty["w"] = sp->w; ty["h"] = sp->h;
        ty["shadow"] = true;
        std::string id = sp->id;
        if (id == "zumbi") {
            ty["anims"]["idle"] = addAnim(p, sh, "zumbi parado", {0, 1}, 2);
            ty["anims"]["walk"] = addAnim(p, sh, "zumbi andando", {2, 3, 4, 5}, 6);
            ty["anims"]["attack"] = addAnim(p, sh, "zumbi atacando", {7}, 1, false);
        } else if (id == "esqueleto") {
            ty["anims"]["idle"] = addAnim(p, sh, "esqueleto parado", {1}, 1);
            ty["anims"]["walk"] = addAnim(p, sh, "esqueleto andando", {0, 1, 2, 3}, 8);
        } else {
            std::string a = addAnim(p, sh, std::string(info->name) + " mexendo", {0, 1, 2, 3}, id == "morcego" ? 10 : 6);
            ty["anims"]["idle"] = a;
            ty["anims"]["walk"] = a;
        }
        if (is3d) ty["scale"] = 1.4;   // um pouco maiores que o herói visto de perto
        Json& ai = ty["behaviors"][0];
        double speedK = diff == "easy" ? 0.75 : diff == "hard" ? 1.3 : 1.0;
        double chase = id == "zumbi" ? 45 : id == "esqueleto" ? 65 : id == "morcego" ? 85 : id == "fantasma" ? 55 : 60;
        ai["mode"] = "patrolChase";
        ai["speed"] = std::round(chase * 0.6 * speedK);
        ai["chaseSpeed"] = std::round(chase * speedK);
        ai["chaseRange"] = is3d ? 230 : 180;
        ai["gravity"] = (platform && !sp->flying) ? 1100 : 0;
        if (!platform) ai["pathfinding"] = true;
        Json& hp = ty["behaviors"][1];
        hp["max"] = diff == "hard" ? 3 : 2;
        if (!platform && style != "fps") {   // corpo a corpo de quem anda (vista de cima e 3D)
            Json m = beh("meleeAttack");
            m["range"] = 16; m["cooldown"] = 1.2;
            ty["behaviors"].push(m);
        }
        foes.push_back({t, std::max(0, en.getInt("count")), sp->flying});
    }

    // Enfeites do cenário.
    std::string scenery, scenery2, rockType = typeByName(p, "Pedra 3D"), treeModel = typeByName(p, "Árvore 3D");
    auto spriteType = [&](const std::string& id, const char* tname, bool solid) -> std::string {
        const Sprite* sp = sprite(id);
        if (!sp) return "";
        std::string sh = addSheet(p, tname, "images/" + id + ".png", sp->fw, sp->fh, sp->fw, sp->fh);
        std::string t = addPresetType(p, solid ? "solidBlock" : "decoration", tname, sh, 0);
        Json& ty = *typeById(p, t);
        ty["w"] = sp->w; ty["h"] = sp->h; ty["shadow"] = true;
        return t;
    };
    {
        std::string sc = sceneryFor(theme, is3d);
        const char* names[][2] = {{"arvore", "Árvore"}, {"pinheiro_neve", "Pinheiro com neve"}, {"cacto", "Cacto"},
                                  {"lapide", "Lápide"}};
        for (auto& n : names) if (sc == n[0]) scenery = spriteType(sc, n[1], !platform);
        if (sc.empty() && is3d && (theme == "floresta" || theme == "cemiterio")) scenery = treeModel;
        if (theme == "cemiterio") scenery2 = is3d ? treeModel : spriteType("arvore", "Árvore", !platform);
        if (scenery.empty() && is3d) scenery = rockType;   // caverna e castelo: pedras
    }

    // ---- a fase
    int cols, rows;
    if (platform) { cols = size == "small" ? 40 : size == "large" ? 90 : 64; rows = 14; }
    else if (iso) { cols = rows = size == "small" ? 14 : size == "large" ? 26 : 20; }
    else { cols = rows = size == "small" ? 18 : size == "large" ? 32 : 24; }
    const ThemeInfo* th = &kThemes[0];
    for (auto& t : kThemes) if (theme == t.id) th = &t;
    std::string title = std::string("Fase: ") + th->name;
    title[6] = (char)std::toupper((unsigned char)title[6]);
    Json sc = newScene(p, title, cols, rows, ts);
    sc["projection"] = is3d ? "3d" : iso ? "iso" : "ortho";
    for (auto& key : {"viewHeight", "camera3d", "level", "music"}) if (old.has(key)) sc[key] = old.get(key);
    if (old.has("lighting")) sc["lighting"] = old.get("lighting");
    Json& L = sc["layers"];
    Json& ground = L[1];
    std::string objLayer = L[2].getStr("id");
    Grid grid(cols, rows);
    auto T = [&](Json& layer, int c, int r, int v) {
        if (c >= 0 && r >= 0 && c < cols && r < rows) layer["tiles"][(size_t)(r * cols + c)] = v;
    };
    int hc = cols / 2, hr = rows - 3;   // onde o herói começa (3D e vista de cima)
    std::string bgSheet;
    if (!is3d) {
        std::string bg = background(plan);
        bgSheet = addSheet(p, "Fundo (" + bg + ")", "images/" + bg + ".png", 384, 216, 384, 216);
        L[0]["sheet"] = bgSheet;
        L[0]["repeatX"] = true;
        L[0]["parallaxX"] = 0.15; L[0]["parallaxY"] = 0;
        L[0]["scale"] = platform ? 1.4 : 1.0;
    }
    sc["bgColor"] = night ? "#0b1030" : sunset ? "#ff9a5a" : theme == "caverna" ? "#1a1622" : "#8ec9f0";

    int coinsPlaced = 0;
    std::string chestType;
    if (platform) {
        // ---- 2D de plataforma: chão com morros e buracos, plataformas, inimigos pelo caminho, bandeira no fim.
        std::string tsName = tileset2d(theme);
        std::string tsId = addSheet(p, "Blocos (" + std::string(th->name) + ")", "images/" + tsName + ".png", 256, 32, 32, 32);
        {
            Json* sh = findById(p["sheets"], tsId);
            Json tc = Json::object();
            tc["4"] = "oneWay"; tc["5"] = "none"; tc["6"] = "none";
            (*sh)["tileCollision"] = tc;
        }
        ground["tileset"] = tsId;
        ground["solid"] = true;
        Json plats = tilesLayer(p, "Plataformas", cols, rows);
        plats["tileset"] = tsId; plats["solid"] = true; plats["oneWay"] = true;
        Json deco = tilesLayer(p, "Decoração", cols, rows);
        deco["tileset"] = tsId; deco["solid"] = false;
        std::vector<int> top((size_t)cols, rows - 3);
        int h = rows - 3;
        for (int c = 0; c < cols; ++c) {
            if (c > 8 && c < cols - 8 && rng.range(0, 7) == 0) h += rng.range(0, 2) ? -1 : 1;
            h = std::max(rows - 6, std::min(rows - 2, h));
            top[(size_t)c] = h;
        }
        std::vector<bool> gap((size_t)cols, false);
        for (int c = 12; c < cols - 10; c += rng.range(9, 15)) {
            int w = rng.range(2, 4);
            for (int k = 0; k < w; ++k) gap[(size_t)(c + k)] = true;
            c += w;
        }
        for (int c = 0; c < cols; ++c) {
            if (gap[(size_t)c]) {
                if (plan.getBool("water")) for (int r = rows - 2; r < rows; ++r) T(deco, c, r, 6);
                continue;
            }
            for (int r = top[(size_t)c]; r < rows; ++r) T(ground, c, r, r == top[(size_t)c] ? 0 : 1);
            if (rng.range(0, 4) == 0) T(deco, c, top[(size_t)c] - 1, 5);   // tufos de grama
        }
        // Plataformas flutuantes com moedas em cima.
        for (int c = 10; c < cols - 8; c += rng.range(7, 12)) {
            int w = rng.range(3, 5), r = top[(size_t)c] - rng.range(3, 4);
            for (int k = 0; k < w; ++k) T(plats, c + k, r, 4);
            if (plan.getBool("coins"))
                for (int k = 0; k < w; k += 2) { place(sc, coin, objLayer, (c + k + 0.5) * ts, r * ts - 2); ++coinsPlaced; }
        }
        L.insert(1, deco);
        L.insert(3, plats);
        objLayer = L[4].getStr("id");
        // Herói no começo; bandeira no fim.
        place(sc, hero, objLayer, 3.5 * ts, top[3] * ts);
        std::string flag = typeByName(p, "Bandeira");
        place(sc, flag, objLayer, (cols - 3.5) * ts, top[(size_t)(cols - 4)] * ts);
        // Enfeites (atrás) e inimigos espalhados pelo caminho.
        if (!scenery.empty())
            for (int c = 6; c < cols - 6; c += rng.range(5, 9))
                if (!gap[(size_t)c]) place(sc, rng.range(0, 3) == 0 && !scenery2.empty() ? scenery2 : scenery, objLayer,
                                           (c + 0.5) * ts, top[(size_t)c] * ts);
        int total = 0;
        for (auto& f : foes) total += f.count;
        int k = 0;
        for (auto& f : foes)
            for (int i = 0; i < f.count; ++i, ++k) {
                int c = 12 + (int)((cols - 22) * (k + 0.5) / std::max(1, total));
                while (gap[(size_t)c] && c < cols - 6) ++c;
                double y = f.flying ? (top[(size_t)c] - 3) * ts : top[(size_t)c] * ts;
                place(sc, f.type, objLayer, (c + 0.5) * ts, y);
            }
        // Moedas no chão também.
        if (plan.getBool("coins"))
            for (int c = 8; c < cols - 6; c += rng.range(6, 10))
                if (!gap[(size_t)c]) { place(sc, coin, objLayer, (c + 0.5) * ts, (top[(size_t)c] - 1) * ts); ++coinsPlaced; }
        if (night) {   // noite: escurece e o herói leva uma luz
            Json l2 = Json::object();
            l2["enabled"] = true;
            l2["ambient"] = "#3a3a60";
            sc["lighting2d"] = l2;
            Json li = beh("light");
            li["radius"] = 5.0; li["color"] = "#ffe0a0";
            (*typeById(p, hero))["behaviors"].push(li);
        }
    } else if (iso) {
        // ---- 2,5D vista de cima (blocos isométricos do exemplo): muro em volta, caminho, árvores, lago.
        std::string isoSheet;
        for (auto& s : p["sheets"].items()) if (s.getStr("file") == "images/iso.png") isoSheet = s.getStr("id");
        ground["tileset"] = isoSheet; ground["solid"] = false; ground["height3d"] = 1;
        Json blocks = tilesLayer(p, "Blocos", cols, rows);
        blocks["tileset"] = isoSheet; blocks["solid"] = true;
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < cols; ++c) T(ground, c, r, rng.range(0, 9) == 0 ? 5 : 0);
        for (int r = 0; r < rows; ++r) T(ground, hc, r, 1);
        for (int c = 0; c < cols; ++c) T(ground, c, rows / 2, 1);
        for (int i = 0; i < cols; ++i) { T(blocks, i, 0, 3); T(blocks, i, rows - 1, 3); grid.take(i, 0); grid.take(i, rows - 1); }
        for (int i = 0; i < rows; ++i) { T(blocks, 0, i, 3); T(blocks, cols - 1, i, 3); grid.take(0, i); grid.take(cols - 1, i); }
        for (int r = 0; r < rows; ++r) grid.take(hc, r);
        for (int c = 0; c < cols; ++c) grid.take(c, rows / 2);
        for (int dr = -2; dr <= 2; ++dr) for (int dc = -2; dc <= 2; ++dc) grid.take(hc + dc, hr + dr);
        if (plan.getBool("water")) {
            int lc = rng.range(2, cols / 2 - 5), lr = rng.range(2, rows / 2 - 4);
            for (int r = lr; r < lr + 3; ++r) for (int c = lc; c < lc + 4; ++c) { T(ground, c, r, 2); grid.take(c, r); }
            for (int c = lc - 1; c <= lc + 4; ++c) { grid.take(c, lr - 1); grid.take(c, lr + 3); }
        }
        int nTrees = cols * rows / (theme == "floresta" ? 14 : 28);
        int tc, tr;
        for (int i = 0; i < nTrees; ++i)
            if (freeCell(grid, rng, hc, hr, 2, 1, tc, tr)) {
                if (theme == "floresta" || scenery.empty()) T(blocks, tc, tr, 4);
                else place(sc, rng.range(0, 3) == 0 && !scenery2.empty() ? scenery2 : scenery, objLayer, (tc + 0.5) * ts, (tr + 0.5) * ts);
            }
        L.insert(2, blocks);
        objLayer = L[3].getStr("id");
        place(sc, hero, objLayer, (hc + 0.5) * ts, (hr + 0.5) * ts);
        if (night || sunset) {   // noite/pôr do sol: luz 2D escurece o mapa e o herói leva uma luz
            Json l2 = Json::object();
            l2["enabled"] = true;
            l2["ambient"] = night ? "#3a3a60" : "#a07070";
            sc["lighting2d"] = l2;
            Json li = beh("light");
            li["radius"] = 5.0; li["color"] = "#ffe0a0";
            (*typeById(p, hero))["behaviors"].push(li);
        }
    } else {
        // ---- 3D (câmera de fora ou primeira pessoa): chão com relevo, muro em volta, caminho, lago, enfeites.
        const int n = cols;
        std::string bs = addSheet(p, "Blocos 3D (" + std::string(th->name) + ")", "images/blocos3d_" + theme + ".png", 160, 32, 32, 32);
        ground["name"] = "Chão";
        ground["tileset"] = bs; ground["solid"] = false; ground["height3d"] = 0.0;
        Json walls = tilesLayer(p, "Muros", n, n);
        walls["tileset"] = bs; walls["solid"] = true; walls["height3d"] = 1.5;
        Json crates = tilesLayer(p, "Caixas", n, n);
        crates["tileset"] = bs; crates["solid"] = true; crates["height3d"] = 1.0;
        Json water = tilesLayer(p, "Água", n, n);
        water["tileset"] = bs; water["water"] = true; water["opacity"] = 0.7;
        for (int r = 0; r < n; ++r) for (int c = 0; c < n; ++c) T(ground, c, r, 0);
        // Caminho em cruz (ajuda a se orientar).
        for (int r = 1; r < n - 1; ++r) T(ground, hc, r, 4);
        for (int c = 1; c < n - 1; ++c) T(ground, c, n / 2, 4);
        for (int i = 0; i < n; ++i) {
            T(walls, i, 0, 1); T(walls, 0, i, 1); T(walls, i, n - 1, 1); T(walls, n - 1, i, 1);
            grid.take(i, 0); grid.take(0, i); grid.take(i, n - 1); grid.take(n - 1, i);
        }
        for (int r = 0; r < n; ++r) grid.take(hc, r);
        for (int dr = -2; dr <= 2; ++dr) for (int dc = -2; dc <= 2; ++dc) grid.take(hc + dc, hr + dr);
        // Lago num canto.
        int lc = -1, lr = -1, lw = 4, lh = 3;
        if (plan.getBool("water")) {
            lc = rng.range(0, 2) ? 2 : n - 2 - lw - (n / 2 - hc);
            lc = std::max(2, std::min(n - lw - 2, lc));
            lr = rng.range(2, std::max(3, n / 2 - lh - 1));
            for (int r = lr; r < lr + lh; ++r)
                for (int c = lc; c < lc + lw; ++c) { T(ground, c, r, 4); T(water, c, r, 3); grid.take(c, r); }
            for (int c = lc - 1; c <= lc + lw; ++c) { grid.take(c, lr - 1); grid.take(c, lr + lh); }
        }
        // Relevo suave (morros), plano perto do herói, do caminho e do lago.
        bool hills = plan.getBool("hills") && theme != "caverna" && theme != "castelo";
        if (hills) {
            ground["terrain"] = true;
            double ph = rng.unit() * 6.28, pv = rng.unit() * 6.28;
            Json hs = Json::array();
            for (int r = 0; r <= n; ++r)
                for (int c = 0; c <= n; ++c) {
                    double v = 0.55 * std::sin(c * 0.45 + ph) * std::cos(r * 0.38 + pv) + 0.35 * std::sin((c + r) * 0.21 + pv);
                    v = std::max(0.0, v) * (theme == "deserto" ? 1.6 : 1.2);
                    double dPath = std::min(std::abs(c - hc - 0.5), std::abs(r - n / 2 - 0.5));
                    double dHero = std::hypot(c - hc - 0.5, r - hr - 0.5);
                    double k = std::min(1.0, std::max(0.0, (std::min(dPath, dHero / 2) - 1.0) / 2.5));
                    if (c <= 1 || r <= 1 || c >= n - 1 || r >= n - 1) k = 0;
                    if (lc >= 0 && c >= lc - 1 && c <= lc + lw + 1 && r >= lr - 1 && r <= lr + lh + 1) k = 0;
                    hs.push(std::round(v * k * 100) / 100);
                }
            Json terr = Json::object();
            terr["heights"] = hs;
            sc["terrain"] = terr;
        }
        // Caverna: colunas de pedra; castelo: salas com muros internos.
        if (theme == "caverna" || theme == "castelo") {
            int nPillars = n * n / 45;
            int pc, pr;
            for (int i = 0; i < nPillars; ++i)
                if (freeCell(grid, rng, hc, hr, 3, 2, pc, pr)) {
                    T(walls, pc, pr, 1);
                    if (theme == "castelo" && grid.free(pc + 1, pr)) { T(walls, pc + 1, pr, 1); grid.take(pc + 1, pr); }
                }
        }
        // Caixas espalhadas (cobertura para o tiroteio).
        int nCrates = n * n / (style == "fps" ? 40 : 70);
        int cc, cr;
        for (int i = 0; i < nCrates; ++i) if (freeCell(grid, rng, hc, hr, 3, 2, cc, cr)) T(crates, cc, cr, 2);
        // Enfeites: árvores (modelo 3D) ou sprites do tema; pedras.
        int nDeco = n * n / (theme == "floresta" ? 12 : theme == "caverna" || theme == "castelo" ? 40 : 20);
        for (int i = 0; i < nDeco; ++i) {
            int dc, dr;
            if (!freeCell(grid, rng, hc, hr, 2.5, 1, dc, dr)) break;
            std::string t = scenery;
            if (!scenery2.empty() && rng.range(0, 4) == 0) t = scenery2;
            if (!rockType.empty() && rng.range(0, 6) == 0) t = rockType;
            place(sc, t, objLayer, (dc + 0.5) * ts, (dr + 1) * ts);
        }
        L.insert(2, walls);
        L.insert(3, crates);
        objLayer = L[4].getStr("id");
        if (plan.getBool("water")) L.push(water);
        place(sc, hero, objLayer, (hc + 0.5) * ts, (hr + 0.5) * ts);
        // Fogueira perto do começo (com luz à noite).
        std::string fire = typeByName(p, "Fogueira");
        if (!fire.empty() && (night || theme == "caverna" || theme == "cemiterio")) {
            place(sc, fire, objLayer, (hc + 2.5) * ts, (hr - 1.5) * ts);
            Json& ft = *typeById(p, fire);
            bool hasLight = false;
            for (auto& b : ft["behaviors"].items()) if (b.getStr("type") == "light") hasLight = true;
            if (!hasLight) { Json li = beh("light"); li["color"] = "#ffa040"; li["radius"] = 5.0; ft["behaviors"].push(li); }
        }
        if (style == "fps") {   // na primeira pessoa, começa olhando para o norte (para dentro do mapa)
            Json c3 = sc.get("camera3d").isObject() ? sc.get("camera3d") : Json::object();
            c3["yaw"] = 0.0;
            sc["camera3d"] = c3;
        }
    }

    // Inimigos (vista de cima e 3D) longe do herói; moedas e baú.
    if (!platform) {
        double minD = std::max(5.0, cols * 0.3);
        for (auto& f : foes)
            for (int i = 0; i < f.count; ++i) {
                int c, r;
                if (!freeCell(grid, rng, hc, hr, minD, 2, c, r) && !freeCell(grid, rng, hc, hr, 3, 1, c, r)) break;
                place(sc, f.type, objLayer, (c + 0.5) * ts, (r + 0.5) * ts, f.flying ? 20 : 0);
            }
        if (plan.getBool("coins")) {
            int nCoins = cols * rows / 50 + 4, c, r;
            for (int i = 0; i < nCoins; ++i)
                if (freeCell(grid, rng, hc, hr, 2, 1, c, r)) { place(sc, coin, objLayer, (c + 0.5) * ts, (r + 0.5) * ts, 10); ++coinsPlaced; }
        }
        if (plan.getBool("chest")) {
            chestType = typeByName(p, "Baú 3D");
            if (!is3d || chestType.empty()) {
                std::string sh = addSheet(p, "Baú", "images/tiles.png", 128, 64, 32, 32);
                chestType = typeByName(p, "Baú");
                if (chestType.empty()) chestType = addPresetType(p, "decoration", "Baú", sh, 6);
            }
            int c, r;
            if (freeCell(grid, rng, hc, hr, cols * 0.45, 2, c, r)) place(sc, chestType, objLayer, (c + 0.5) * ts, (r + 1) * ts);
        }
    }

    // Luz (3D): dia, pôr do sol ou noite; neblina.
    if (is3d || iso) {
        Json li = sc.get("lighting").isObject() ? sc.get("lighting") : Json::object();
        if (night) {
            li["sunIntensity"] = 0.18; li["ambient"] = 0.28; li["sunColor"] = "#9fb0ff"; li["ambientColor"] = "#7080b0";
            li["sunPitch"] = 40.0;
            li["skyTop"] = "#050a20"; li["skyHorizon"] = "#1d2a50";
        } else if (sunset) {
            li["sunIntensity"] = 0.55; li["ambient"] = 0.42; li["sunColor"] = "#ffb070"; li["ambientColor"] = "#ffd8c0";
            li["sunPitch"] = 14.0;
            li["skyTop"] = "#3a2a6a"; li["skyHorizon"] = "#ff9a5a";
        }
        if (theme == "caverna") {   // escuro, mas dá para ver: luz ambiente lilás e a fogueira
            li["sky"] = false; li["ambient"] = 0.45; li["ambientColor"] = "#9088a8"; li["sunIntensity"] = 0.25;
        }
        if (theme == "neve" && !night) { li["ambient"] = 0.62; li["skyHorizon"] = "#e8f0fa"; }
        if (plan.getBool("fog")) {
            li["fogStart"] = 3.0;
            li["fogEnd"] = 12.0;
            li["fog"] = night ? "#141a30" : "#c8d0d8";
        }
        sc["lighting"] = li;
    }

    // ---- troca as fases do modelo por esta e põe as regras.
    p["scenes"] = Json::array();
    std::string sid = sc.getStr("id");
    p["scenes"].push(sc);
    p["settings"]["startScene"] = sid;
    dropSceneRefs(p, gone);
    // A missão de moedas do modelo era de outra fase.
    Json qs = Json::array();
    p["quests"] = qs;

    // A lógica da fase vira um Blueprint (blocos ligados): a pessoa abre "🧩 Blueprint" e vê como funciona.
    BlueprintBuilder bb("bp_assistente", "Lógica da fase (assistente)");
    float row = 40;
    auto line = [&](const std::string& ev, const std::vector<std::string>& chain) {
        // Coloca o evento e a corrente de blocos numa linha, da esquerda para a direita.
        std::string prev = ev;
        for (auto& n : chain) { bb.then(prev, n); prev = n; }
        row += 220;
    };
    // Pegar moeda (a regra geral do modelo de plataforma já existe; as outras eram da fase removida).
    if (coinsPlaced > 0 && !platform) {
        auto ev = bb.node("event:collision", obj({{"a", hero}, {"b", coin}}), 40, row);
        auto a1 = bb.node("action:addItem", obj({{"item", "moeda"}, {"amount", 1}}), 300, row);
        auto a2 = bb.node("action:emitParticles", obj({{"target", "other"}, {"preset", "sparks"}, {"count", 12}}), 560, row);
        auto a3 = bb.node("action:destroy", obj({{"target", "other"}}), 820, row);
        line(ev, {a1, a2, a3});
    }
    if (!chestType.empty()) {
        auto ev = bb.node("event:collision", obj({{"a", hero}, {"b", chestType}}), 40, row);
        auto a1 = bb.node("action:addItem", obj({{"item", "moeda"}, {"amount", 10}}), 300, row);
        auto a2 = bb.node("action:message", obj({{"text", "Tesouro! +10 moedas"}, {"seconds", 2}}), 560, row);
        auto a3 = bb.node("action:emitParticles", obj({{"target", "other"}, {"preset", "sparks"}, {"count", 24}}), 820, row);
        auto a4 = bb.node("action:destroy", obj({{"target", "other"}}), 1080, row);
        line(ev, {a1, a2, a3, a4});
    }
    // Objetivo: plataforma = chegar na bandeira; os outros = derrotar todos os inimigos (ou pegar as moedas).
    std::string goalText;
    int foesTotal = 0;
    for (auto& f : foes) foesTotal += f.count;
    if (platform) {
        goalText = foesTotal > 0 ? "Chegue à bandeira! Cuidado com os inimigos." : "Chegue à bandeira!";
        auto ev = bb.node("event:collision", obj({{"a", hero}, {"b", typeByName(p, "Bandeira")}}), 40, row);
        auto end = bb.node("action:endGame", obj({{"text", "Você venceu!"}}), 300, row);
        line(ev, {end});
    } else {
        std::vector<std::string> conds;
        float x = 300;
        if (foesTotal > 0) {
            for (auto& f : foes)
                if (f.count > 0) { conds.push_back(bb.node("cond:count", obj({{"object", f.type}, {"op", "=="}, {"value", 0}}), x, row)); x += 260; }
            goalText = style == "fps" ? "Derrote todos os inimigos! Arraste para mirar e toque 🔫 para atirar."
                                      : "Derrote todos os inimigos!";
        } else if (coinsPlaced > 0) {
            conds.push_back(bb.node("cond:count", obj({{"object", coin}, {"op", "=="}, {"value", 0}}), x, row));
            x += 260;
            goalText = "Pegue todas as moedas!";
        }
        if (!conds.empty()) {
            // A todo momento: se não sobrou nenhum (de cada tipo) -> só uma vez -> tela de vitória.
            auto ev = bb.node("event:everyFrame", Json::object(), 40, row);
            auto once = bb.node("doOnce", Json::object(), x, row);
            auto end = bb.node("action:endGame", obj({{"text", "Você venceu!"}}), x + 260, row);
            bb.then(ev, conds[0]);
            for (size_t i = 1; i < conds.size(); ++i) bb.then(conds[i - 1], conds[i], "true");
            bb.then(conds.back(), once, "true").then(once, end);
            row += 220;
        }
    }
    {
        auto ev = bb.node("event:start", Json::object(), 40, row);
        auto msg = bb.node("action:message", obj({{"text", plan.getStr("summary") + " " + goalText}, {"seconds", 4}}), 300, row);
        line(ev, {msg});
    }
    Json bpj = bb.build();
    bpj["scene"] = sid;
    if (!p.get("blueprints").isArray()) p["blueprints"] = Json::array();
    p["blueprints"].push(bpj);
    p["name"] = name.empty() ? std::string("Meu jogo") : name;
    p["settings"]["assistant"] = plan.getStr("text");
    normalizeProject(p);
    return saveProject(dir, p, err);
}

} // namespace mg
