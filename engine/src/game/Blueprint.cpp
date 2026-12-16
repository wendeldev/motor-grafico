// Blueprint.cpp - blocos do Blueprint: definições, conferência de erros, exemplos e o interpretador (no World).
#include "Blueprint.h"
#include "Catalog.h"
#include "World.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <set>

namespace mg {

namespace {

// ------------------------------------------------------------------ definições
Json pin(const char* name, const char* label, const char* type) {
    Json p = Json::object();
    p["name"] = name; p["label"] = label; p["type"] = type;
    return p;
}
Json prm(const char* name, const char* label, const char* kind, Json def) {
    Json p = Json::object();
    p["name"] = name; p["label"] = label; p["kind"] = kind; p["default"] = std::move(def);
    return p;
}
Json num(const char* name, const char* label, double def, double min = -1e9, double max = 1e9, double step = 1) {
    Json p = prm(name, label, "number", def);
    p["min"] = min; p["max"] = max; p["step"] = step;
    return p;
}
Json choice(const char* name, const char* label, std::initializer_list<std::pair<const char*, const char*>> opts,
            const char* def) {
    Json p = prm(name, label, "choice", def);
    Json o = Json::array();
    for (auto& kv : opts) {
        Json e = Json::object();
        e["value"] = kv.first; e["label"] = kv.second;
        o.push(e);
    }
    p["options"] = o;
    return p;
}
Json objChoice(const char* name, const char* label, const char* def) {
    return choice(name, label, {{"self", "o próprio objeto"}, {"other", "o outro objeto"}, {"player", "o jogador"},
                                {"none", "nenhum"}}, def);
}

Json def(const char* type, const char* label, const char* cat, const char* help, std::initializer_list<Json> params,
         std::initializer_list<Json> inputs, std::initializer_list<Json> outputs) {
    Json d = Json::object();
    d["type"] = type; d["label"] = label; d["category"] = cat; d["help"] = help;
    Json ps = Json::array(), is = Json::array(), os = Json::array();
    for (auto& p : params) ps.push(p);
    for (auto& p : inputs) is.push(p);
    for (auto& p : outputs) os.push(p);
    d["params"] = ps; d["inputs"] = is; d["outputs"] = os;
    return d;
}

const char* actionCategory(const std::string& t) {
    static const std::map<std::string, const char*> m = {
        {"setVelocity", "movimento"}, {"tweenMove", "movimento"}, {"tweenRotate", "movimento"}, {"tweenScale", "movimento"},
        {"stopTweens", "movimento"}, {"attach", "movimento"}, {"detach", "movimento"},
        {"damage", "combate"}, {"heal", "combate"}, {"destroy", "combate"}, {"destroyAll", "combate"},
        {"destroyGroup", "combate"}, {"spawn", "combate"}, {"dropLoot", "combate"}, {"addExp", "combate"},
        {"setClass", "combate"}, {"restoreMp", "combate"},
        {"setAnimation", "animacao"}, {"copyLook", "animacao"}, {"tweenFade", "animacao"}, {"modelMorph", "animacao"},
        {"objectEffect", "animacao"}, {"playTimeline", "animacao"}, {"stopTimeline", "animacao"},
        {"physicsPush", "fisica"},
        {"cameraShake", "camera"}, {"cameraZoom", "camera"}, {"camera3d", "camera"}, {"slowMotion", "camera"},
        {"freezeFrame", "camera"},
        {"emitParticles", "efeitos"}, {"screenEffect", "efeitos"}, {"screenShader", "efeitos"}, {"lights2d", "efeitos"},
        {"leaveMark", "efeitos"}, {"vibrate", "efeitos"},
        {"addItem", "inventario"}, {"removeItem", "inventario"}, {"equip", "inventario"},
        {"startQuest", "missoes"}, {"completeQuest", "missoes"}, {"showDialog", "missoes"}, {"playCutscene", "missoes"},
        {"message", "interface"}, {"setText", "interface"}, {"showScreen", "interface"}, {"hideScreen", "interface"},
        {"endGame", "interface"}, {"setLanguage", "interface"},
        {"playSound", "som"}, {"changeMusic", "som"}, {"setBusVolume", "som"}, {"audioEffect", "som"}, {"playVideo", "som"},
        {"setGlobal", "variaveis"}, {"addGlobal", "variaveis"}, {"setSelfVar", "variaveis"}, {"addSelfVar", "variaveis"},
    };
    auto it = m.find(t);
    return it == m.end() ? "fase" : it->second;
}
const char* conditionCategory(const std::string& t) {
    if (t == "touching" || t == "onGround" || t == "raycast") return "colisao";
    if (t == "lineOfSight") return "ia";
    if (t == "item" || t == "equipped") return "inventario";
    if (t == "questState") return "missoes";
    if (t == "globalVar" || t == "selfVar") return "variaveis";
    return "condicoes";
}

// Pino de dado de um parâmetro do catálogo: alvo vira pino de objeto; números, sim/não e textos viram pinos.
Json paramPin(const Json& p) {
    const std::string n = p.getStr("name"), k = p.getStr("kind");
    Json q = Json::object();
    q["name"] = n; q["label"] = p.getStr("label");
    if (n == "target" && k == "choice") q["type"] = "object";
    else if (k == "number") q["type"] = "number";
    else if (k == "bool") q["type"] = "bool";
    else q["type"] = "text";
    return q;
}

Json buildNodes() {
    Json all = Json::array();
    const Json& cat = catalog();
    // Eventos = gatilhos das regras.
    for (auto& t : cat.get("triggers").items()) {
        if (t.getStr("status") != "pronto") continue;
        Json d = def("", "", "eventos", "", {}, {}, {pin("out", "", "exec"), pin("self", "O próprio", "object"),
                                                    pin("other", "O outro", "object")});
        d["type"] = "event:" + t.getStr("type");
        d["label"] = t.getStr("label");
        d["help"] = t.getStr("help");
        d["params"] = t.get("params");
        d["event"] = true;
        all.push(d);
    }
    all.push(def("function", "Função (definir)", "funcoes",
                 "Começo de uma função sua. Use o bloco \"Chamar função\" com o mesmo nome para rodar estes blocos.",
                 {prm("name", "Nome da função", "text", "minha_funcao")}, {},
                 {pin("out", "", "exec"), pin("self", "O próprio", "object"), pin("other", "O outro", "object")}));
    all[all.size() - 1]["event"] = true;
    all.push(def("callFunction", "Chamar função", "funcoes", "Roda os blocos da função com este nome e depois continua.",
                 {prm("name", "Nome da função", "text", "minha_funcao")}, {pin("in", "", "exec")}, {pin("out", "", "exec")}));

    // Fluxo.
    all.push(def("branch", "Se / senão", "fluxo", "Segue por \"sim\" se a condição ligada for verdadeira, senão por \"não\".",
                 {}, {pin("in", "", "exec"), pin("cond", "Condição", "bool")},
                 {pin("true", "sim", "exec"), pin("false", "não", "exec")}));
    all.push(def("sequence", "Sequência", "fluxo", "Roda as saídas em ordem: 1, depois 2, depois 3.", {},
                 {pin("in", "", "exec")}, {pin("1", "1", "exec"), pin("2", "2", "exec"), pin("3", "3", "exec")}));
    all.push(def("repeat", "Repetir N vezes", "fluxo", "Roda \"cada vez\" N vezes (o número da vez sai em \"vez\", de 0 a N-1).",
                 {num("count", "Vezes", 3, 0, 1000)}, {pin("in", "", "exec"), pin("count", "Vezes", "number")},
                 {pin("body", "cada vez", "exec"), pin("done", "terminou", "exec"), pin("index", "vez", "number")}));
    all.push(def("forEach", "Para cada objeto", "fluxo",
                 "Roda \"cada um\" para cada objeto do tipo (ou grupo) na fase. O objeto da vez sai em \"objeto\".",
                 {prm("object", "Tipo de objeto", "type", "")}, {pin("in", "", "exec")},
                 {pin("body", "cada um", "exec"), pin("done", "terminou", "exec"), pin("item", "objeto", "object"),
                  pin("index", "número", "number")}));
    all.push(def("doOnce", "Só uma vez", "fluxo", "Deixa passar só na primeira vez (volta a valer quando a fase recomeça).",
                 {}, {pin("in", "", "exec")}, {pin("out", "", "exec")}));
    all.push(def("delay", "Esperar", "fluxo", "Espera alguns segundos e continua (o jogo não para).",
                 {num("seconds", "Segundos", 1, 0, 3600, 0.25)}, {pin("in", "", "exec"), pin("seconds", "Segundos", "number")},
                 {pin("out", "", "exec")}));

    // Variáveis.
    all.push(def("getVar", "Ler variável", "variaveis", "Valor de uma variável global ou do objeto (0 se não existir).",
                 {choice("scope", "Onde", {{"global", "global (do jogo)"}, {"object", "do objeto"}}, "global"),
                  prm("name", "Nome", "text", "pontos"), objChoice("object", "Objeto", "self")},
                 {pin("object", "Objeto", "object")}, {pin("value", "valor", "number")}));
    all.push(def("setVar", "Mudar variável", "variaveis", "Define ou soma um valor numa variável global ou do objeto.",
                 {choice("scope", "Onde", {{"global", "global (do jogo)"}, {"object", "do objeto"}}, "global"),
                  prm("name", "Nome", "text", "pontos"),
                  choice("op", "Como", {{"set", "definir ="}, {"add", "somar +"}}, "set"), num("value", "Valor", 0),
                  objChoice("object", "Objeto", "self")},
                 {pin("in", "", "exec"), pin("value", "Valor", "number"), pin("object", "Objeto", "object")},
                 {pin("out", "", "exec")}));
    all.push(def("getLocal", "Ler variável local", "variaveis",
                 "Valor guardado com \"Mudar variável local\" nesta execução do evento (ou da função). Some quando o "
                 "evento termina; continua depois de \"Esperar\". Guarda número, texto, sim/não, objeto ou lista.",
                 {prm("name", "Nome", "text", "temp")}, {}, {pin("value", "valor", "any")}));
    all.push(def("setLocal", "Mudar variável local", "variaveis",
                 "Guarda um valor só para esta execução (não aparece para outros eventos). \"Somar\" soma números.",
                 {prm("name", "Nome", "text", "temp"), choice("op", "Como", {{"set", "definir ="}, {"add", "somar +"}}, "set"),
                  prm("value", "Valor", "text", "0")},
                 {pin("in", "", "exec"), pin("value", "Valor", "any")}, {pin("out", "", "exec")}));

    // Listas: locais (desta execução) ou globais (do jogo: ficam entre fases e no progresso salvo).
    auto scope = [] { return choice("scope", "Onde", {{"global", "global (do jogo)"}, {"local", "local (desta execução)"}}, "global"); };
    auto lname = [] { return prm("list", "Lista", "text", "lista"); };
    all.push(def("listAdd", "Lista: adicionar", "listas", "Põe um valor (número, texto, sim/não ou objeto) no fim da lista.",
                 {scope(), lname(), prm("value", "Valor", "text", "0")},
                 {pin("in", "", "exec"), pin("value", "Valor", "any")}, {pin("out", "", "exec")}));
    all.push(def("listSet", "Lista: trocar item", "listas", "Troca o item na posição (0 = primeiro; -1 = último).",
                 {scope(), lname(), num("index", "Posição", 0, -1e6, 1e6), prm("value", "Valor", "text", "0")},
                 {pin("in", "", "exec"), pin("index", "Posição", "number"), pin("value", "Valor", "any")}, {pin("out", "", "exec")}));
    all.push(def("listRemove", "Lista: tirar item", "listas",
                 "Tira o item da posição (0 = primeiro; -1 = último) ou o primeiro item igual ao valor.",
                 {scope(), lname(), choice("by", "Tirar", {{"index", "pela posição"}, {"value", "pelo valor"}}, "index"),
                  num("index", "Posição", 0, -1e6, 1e6), prm("value", "Valor", "text", "0")},
                 {pin("in", "", "exec"), pin("index", "Posição", "number"), pin("value", "Valor", "any")}, {pin("out", "", "exec")}));
    all.push(def("listClear", "Lista: esvaziar", "listas", "Tira todos os itens.", {scope(), lname()},
                 {pin("in", "", "exec")}, {pin("out", "", "exec")}));
    all.push(def("listGet", "Lista: item", "listas", "O item na posição (0 = primeiro; -1 = último). Fora da lista: vazio.",
                 {scope(), lname(), num("index", "Posição", 0, -1e6, 1e6)},
                 {pin("index", "Posição", "number")}, {pin("value", "item", "any")}));
    all.push(def("listLength", "Lista: tamanho", "listas", "Quantos itens a lista tem.", {scope(), lname()}, {},
                 {pin("value", "", "number")}));
    all.push(def("listFind", "Lista: procurar", "listas", "Posição do primeiro item igual ao valor (-1 se não tem).",
                 {scope(), lname(), prm("value", "Valor", "text", "0")}, {pin("value", "Valor", "any")},
                 {pin("index", "posição", "number"), pin("found", "tem", "bool")}));
    all.push(def("forEachList", "Para cada item da lista", "listas",
                 "Roda \"cada um\" para cada item (o item sai em \"item\" e a posição em \"posição\").",
                 {scope(), lname()}, {pin("in", "", "exec")},
                 {pin("body", "cada um", "exec"), pin("done", "terminou", "exec"), pin("item", "item", "any"),
                  pin("index", "posição", "number")}));
    all.push(def("getItem", "Quantidade do item", "inventario", "Quantos o jogador tem do item.",
                 {prm("item", "Item", "item", "")}, {}, {pin("value", "quantidade", "number")}));

    // Matemática e lógica.
    all.push(def("number", "Número", "matematica", "", {num("value", "Valor", 0)}, {}, {pin("value", "", "number")}));
    all.push(def("bool", "Sim / não", "matematica", "", {prm("value", "Valor", "bool", true)}, {}, {pin("value", "", "bool")}));
    all.push(def("text", "Texto", "matematica", "", {prm("value", "Texto", "text", "")}, {}, {pin("value", "", "text")}));
    all.push(def("math", "Conta", "matematica", "Soma, subtrai, multiplica, divide, mínimo, máximo, resto ou potência.",
                 {choice("op", "Conta", {{"+", "+"}, {"-", "−"}, {"*", "×"}, {"/", "÷"}, {"min", "menor"}, {"max", "maior"},
                                         {"%", "resto"}, {"pow", "potência"}}, "+"),
                  num("a", "A", 0), num("b", "B", 1)},
                 {pin("a", "A", "number"), pin("b", "B", "number")}, {pin("result", "resultado", "number")}));
    all.push(def("func", "Função matemática", "matematica", "",
                 {choice("fn", "Função", {{"abs", "valor absoluto"}, {"round", "arredondar"}, {"floor", "para baixo"},
                                          {"ceil", "para cima"}, {"sqrt", "raiz"}, {"sin", "seno (graus)"},
                                          {"cos", "cosseno (graus)"}, {"neg", "negativo"}}, "abs"),
                  num("a", "Valor", 0)},
                 {pin("a", "Valor", "number")}, {pin("result", "resultado", "number")}));
    all.push(def("compare", "Comparar", "matematica", "",
                 {choice("op", "Comparação", {{"==", "="}, {"!=", "≠"}, {"<", "<"}, {"<=", "≤"}, {">", ">"}, {">=", "≥"}}, ">="),
                  num("a", "A", 0), num("b", "B", 0)},
                 {pin("a", "A", "number"), pin("b", "B", "number")}, {pin("result", "resultado", "bool")}));
    all.push(def("and", "E", "matematica", "Verdadeiro se as duas forem.", {prm("a", "A", "bool", true), prm("b", "B", "bool", true)},
                 {pin("a", "A", "bool"), pin("b", "B", "bool")}, {pin("result", "", "bool")}));
    all.push(def("or", "OU", "matematica", "Verdadeiro se uma delas for.", {prm("a", "A", "bool", false), prm("b", "B", "bool", false)},
                 {pin("a", "A", "bool"), pin("b", "B", "bool")}, {pin("result", "", "bool")}));
    all.push(def("not", "NÃO", "matematica", "Inverte.", {prm("a", "A", "bool", false)}, {pin("a", "A", "bool")},
                 {pin("result", "", "bool")}));
    all.push(def("random", "Número sorteado", "matematica", "",
                 {num("min", "Mínimo", 0), num("max", "Máximo", 10), prm("integer", "Só inteiros", "bool", true)},
                 {pin("min", "Mínimo", "number"), pin("max", "Máximo", "number")}, {pin("value", "", "number")}));
    all.push(def("join", "Juntar textos", "matematica", "Ex.: \"Moedas: \" + 5 = \"Moedas: 5\".",
                 {prm("a", "A", "text", ""), prm("b", "B", "text", "")}, {pin("a", "A", "text"), pin("b", "B", "text")},
                 {pin("result", "", "text")}));
    all.push(def("time", "Tempo de jogo", "matematica", "Segundos desde o começo da fase.", {}, {}, {pin("value", "", "number")}));

    // Objetos.
    all.push(def("object", "Objeto", "objetos", "O próprio, o outro (na colisão) ou o jogador.",
                 {objChoice("which", "Qual", "player")}, {}, {pin("value", "", "object")}));
    all.push(def("findObject", "Achar objeto", "objetos", "O mais perto, o primeiro ou um sorteado do tipo (ou grupo).",
                 {prm("object", "Tipo de objeto", "type", ""),
                  choice("which", "Qual", {{"nearest", "o mais perto"}, {"first", "o primeiro"}, {"random", "sorteado"}}, "nearest"),
                  objChoice("from", "Perto de", "self")},
                 {pin("from", "Perto de", "object")}, {pin("value", "objeto", "object"), pin("found", "achou", "bool")}));
    all.push(def("getProp", "Ler do objeto", "objetos", "Posição, velocidade, vida ou direção do objeto.",
                 {choice("prop", "O quê", {{"x", "posição x"}, {"y", "posição y"}, {"z", "altura z"}, {"vx", "velocidade x"},
                                           {"vy", "velocidade y"}, {"hp", "vida"}, {"maxHp", "vida máxima"},
                                           {"heading", "direção (graus)"}, {"onGround", "no chão (1/0)"}}, "x"),
                  objChoice("object", "Objeto", "self")},
                 {pin("object", "Objeto", "object")}, {pin("value", "", "number")}));
    all.push(def("setProp", "Mudar no objeto", "objetos", "Muda posição, velocidade, vida ou direção. Vida 0 = morre.",
                 {choice("prop", "O quê", {{"x", "posição x"}, {"y", "posição y"}, {"z", "altura z"}, {"vx", "velocidade x"},
                                           {"vy", "velocidade y"}, {"hp", "vida"}, {"heading", "direção (graus)"}}, "x"),
                  num("value", "Valor", 0), objChoice("object", "Objeto", "self")},
                 {pin("in", "", "exec"), pin("value", "Valor", "number"), pin("object", "Objeto", "object")},
                 {pin("out", "", "exec")}));
    all.push(def("distance", "Distância", "objetos", "Distância em pixels entre dois objetos (muito grande se faltar um).",
                 {objChoice("a", "De", "self"), objChoice("b", "Até", "player")},
                 {pin("a", "De", "object"), pin("b", "Até", "object")}, {pin("value", "", "number")}));
    all.push(def("isValid", "Objeto existe", "objetos", "Verdadeiro se o objeto está na fase (não morreu).",
                 {objChoice("object", "Objeto", "self")}, {pin("object", "Objeto", "object")}, {pin("result", "", "bool")}));
    all.push(def("count", "Contar objetos", "objetos", "Quantos objetos do tipo (ou grupo) há na fase.",
                 {prm("object", "Tipo de objeto", "type", "")}, {}, {pin("value", "", "number")}));

    // IA e movimento próprios do Blueprint.
    all.push(def("moveToward", "Andar até", "ia",
                 "Move o objeto um passo na direção do alvo (use com \"A todo momento\"). Velocidade negativa = fugir. "
                 "Para nas paredes; em jogos de plataforma só anda para os lados.",
                 {objChoice("object", "Quem anda", "self"), objChoice("target", "Até quem", "player"),
                  num("speed", "Velocidade (px/s)", 80, -2000, 2000, 10)},
                 {pin("in", "", "exec"), pin("object", "Quem anda", "object"), pin("target", "Até quem", "object"),
                  pin("speed", "Velocidade", "number")},
                 {pin("out", "", "exec")}));
    all.push(def("lookAt", "Virar para", "ia", "Vira o objeto (modelo 3D ou sprite) para o alvo.",
                 {objChoice("object", "Quem vira", "self"), objChoice("target", "Para quem", "player")},
                 {pin("in", "", "exec"), pin("object", "Quem vira", "object"), pin("target", "Para quem", "object")},
                 {pin("out", "", "exec")}));

    // Ações e condições do catálogo de regras.
    for (auto& a : cat.get("actions").items()) {
        if (a.getStr("status") != "pronto") continue;
        Json d = def("", "", actionCategory(a.getStr("type")), "", {}, {pin("in", "", "exec")}, {pin("out", "", "exec")});
        d["type"] = "action:" + a.getStr("type");
        d["label"] = a.getStr("label");
        d["help"] = a.getStr("help");
        d["params"] = a.get("params");
        for (auto& p : a.get("params").items()) d["inputs"].push(paramPin(p));
        all.push(d);
    }
    for (auto& c : cat.get("conditions").items()) {
        if (c.getStr("status") != "pronto") continue;
        Json d = def("", "", conditionCategory(c.getStr("type")), "", {}, {pin("in", "", "exec")},
                     {pin("true", "sim", "exec"), pin("false", "não", "exec"), pin("result", "resultado", "bool")});
        d["type"] = "cond:" + c.getStr("type");
        d["label"] = "Se: " + c.getStr("label");
        d["help"] = c.getStr("help");
        d["params"] = c.get("params");
        for (auto& p : c.get("params").items()) d["inputs"].push(paramPin(p));
        all.push(d);
    }
    return all;
}

Json buildCategories() {
    const char* cats[][3] = {
        {"eventos", "Eventos", "⚡"}, {"fluxo", "Fluxo", "🔀"}, {"variaveis", "Variáveis", "🔢"}, {"matematica", "Matemática", "➗"},
        {"objetos", "Objetos", "📦"}, {"movimento", "Movimento", "🏃"}, {"combate", "Combate", "⚔"}, {"animacao", "Animação", "🎞"},
        {"fisica", "Física", "🧲"}, {"colisao", "Colisão", "💥"}, {"camera", "Câmera", "🎥"}, {"ia", "IA", "🧠"},
        {"inventario", "Inventário", "🎒"}, {"missoes", "Missões e diálogos", "📜"}, {"interface", "Interface", "🪧"},
        {"som", "Som", "🔊"}, {"efeitos", "Efeitos", "✨"}, {"condicoes", "Condições", "❓"}, {"fase", "Fase e jogo", "🗺"},
        {"funcoes", "Funções", "🧩"}, {"listas", "Listas", "📋"}};
    Json c = Json::array();
    for (auto& e : cats) {
        Json j = Json::object();
        j["id"] = e[0]; j["label"] = e[1]; j["icon"] = e[2];
        c.push(j);
    }
    return c;
}

const Json* findPin(const Json& list, const std::string& name) {
    for (auto& p : list.items()) if (p.getStr("name") == name) return &p;
    return nullptr;
}

bool typeCompatible(const std::string& from, const std::string& to) {
    if (from == to) return true;
    if (from == "exec" || to == "exec") return false;
    if (from == "any" || to == "any") return true;      // "qualquer" (listas e variáveis locais) liga em tudo
    if (from == "object" || to == "object") return false;
    if (to == "text") return true;                      // números e sim/não viram texto
    if (from == "number" && to == "bool") return true;  // 0 = não
    if (from == "bool" && to == "number") return true;  // sim = 1
    return false;
}

} // namespace

const Json& blueprintNodes() {
    static const Json n = buildNodes();
    return n;
}

const Json* blueprintNodeDef(const std::string& type) {
    static std::map<std::string, const Json*> idx;
    if (idx.empty()) for (auto& d : blueprintNodes().items()) idx[d.getStr("type")] = &d;
    auto it = idx.find(type);
    return it == idx.end() ? nullptr : it->second;
}

const Json& blueprintCategories() {
    static const Json c = buildCategories();
    return c;
}

// ------------------------------------------------------------------ conferência
Json validateBlueprint(const Json& project, const Json& bp) {
    Json out = Json::array();
    auto add = [&](const char* level, const std::string& node, const std::string& msg) {
        Json e = Json::object();
        e["level"] = level; e["node"] = node; e["message"] = msg;
        out.push(e);
    };
    const Json& nodes = bp.get("nodes");
    if (nodes.size() == 0) { add("aviso", "", "O blueprint está vazio: comece por um bloco de Evento."); return out; }
    std::map<std::string, const Json*> byId;
    for (auto& n : nodes.items()) {
        const std::string id = n.getStr("id");
        if (byId.count(id)) add("erro", id, "Dois blocos com o mesmo id.");
        byId[id] = &n;
        if (!blueprintNodeDef(n.getStr("type"))) add("erro", id, "Bloco desconhecido: " + n.getStr("type"));
    }
    std::set<std::string> typeIds, sceneIds, soundIds, functions;
    for (auto& t : project.get("objectTypes").items()) typeIds.insert(t.getStr("id"));
    for (auto& s : project.get("scenes").items()) sceneIds.insert(s.getStr("id"));
    for (auto& s : project.get("sounds").items()) soundIds.insert(s.getStr("id"));
    for (auto& b : project.get("blueprints").items())
        for (auto& n : b.get("nodes").items())
            if (n.getStr("type") == "function") functions.insert(n.get("params").getStr("name"));
    {   // nomes de função repetidos neste blueprint
        std::set<std::string> mine;
        for (auto& n : nodes.items())
            if (n.getStr("type") == "function" && !mine.insert(n.get("params").getStr("name")).second)
                add("erro", n.getStr("id"), "Já existe outra função com o nome \"" + n.get("params").getStr("name") + "\".");
    }

    // Ligações: blocos e pinos existem, tipos combinam, uma ligação por entrada de dado.
    std::map<std::string, std::vector<std::string>> execNext;      // nó -> nós seguintes
    std::map<std::string, std::vector<std::string>> dataSrc;       // nó -> nós que alimentam suas entradas
    std::set<std::string> linkedIn, linkedOut;                     // "nó.pino"
    for (auto& l : bp.get("links").items()) {
        const std::string f = l.getStr("from"), fp = l.getStr("fromPin"), t = l.getStr("to"), tp = l.getStr("toPin");
        auto fi = byId.find(f), ti = byId.find(t);
        if (fi == byId.end() || ti == byId.end()) { add("erro", fi == byId.end() ? t : f, "Ligação com um bloco que não existe."); continue; }
        const Json* fd = blueprintNodeDef(fi->second->getStr("type"));
        const Json* td = blueprintNodeDef(ti->second->getStr("type"));
        if (!fd || !td) continue;
        const Json* op = findPin(fd->get("outputs"), fp);
        const Json* ip = findPin(td->get("inputs"), tp);
        if (!op) { add("erro", f, "Saída \"" + fp + "\" não existe neste bloco."); continue; }
        if (!ip) { add("erro", t, "Entrada \"" + tp + "\" não existe neste bloco."); continue; }
        const std::string ot = op->getStr("type"), it = ip->getStr("type");
        if (!typeCompatible(ot, it)) {
            add("erro", t, "Não dá para ligar \"" + op->getStr("label", fp) + "\" (" + ot + ") em \"" + ip->getStr("label", tp) +
                               "\" (" + it + ").");
            continue;
        }
        if (it == "exec") execNext[f].push_back(t);
        else {
            if (!linkedIn.insert(t + "." + tp).second) add("erro", t, "A entrada \"" + ip->getStr("label", tp) + "\" tem mais de uma ligação.");
            dataSrc[t].push_back(f);
        }
        linkedIn.insert(t + "." + tp);
        linkedOut.insert(f + "." + fp);
    }

    // Alcance: o que um evento (ou função) roda.
    std::set<std::string> reached;
    std::function<void(const std::string&)> walk = [&](const std::string& id) {
        if (!reached.insert(id).second) return;
        for (auto& n : execNext[id]) walk(n);
    };
    for (auto& n : nodes.items()) {
        const Json* d = blueprintNodeDef(n.getStr("type"));
        if (d && d->getBool("event")) {
            walk(n.getStr("id"));
            if (execNext[n.getStr("id")].empty()) add("aviso", n.getStr("id"), "Evento sem nada ligado: ligue a saída ▶ a uma ação.");
        }
    }
    // Dados: os blocos que alimentam um bloco alcançado também contam; ciclos de dados não são permitidos.
    std::map<std::string, int> mark;   // 1 = visitando, 2 = pronto
    bool cycle = false;
    std::function<void(const std::string&)> feed = [&](const std::string& id) {
        int& m = mark[id];
        if (m == 1) { cycle = true; return; }
        if (m == 2) return;
        m = 1;
        for (auto& s : dataSrc[id]) { reached.insert(s); feed(s); }
        m = 2;
    };
    std::vector<std::string> roots(reached.begin(), reached.end());
    for (auto& id : roots) feed(id);
    if (cycle) add("erro", "", "Há um círculo de ligações de dados (um bloco depende dele mesmo).");

    std::set<std::string> localSet, localLists;   // variáveis locais que algum bloco guarda; listas locais que recebem itens
    for (auto& n : nodes.items()) {
        const std::string type = n.getStr("type");
        if (type == "setLocal") localSet.insert(n.get("params").getStr("name"));
        if ((type == "listAdd" || type == "listSet") && n.get("params").getStr("scope", "global") == "local")
            localLists.insert(n.get("params").getStr("list"));
    }
    for (auto& n : nodes.items()) {
        const std::string id = n.getStr("id"), type = n.getStr("type");
        const Json* d = blueprintNodeDef(type);
        if (!d) continue;
        const Json& ps = n.get("params");
        bool hasExecIn = findPin(d->get("inputs"), "in") != nullptr;
        bool pure = !hasExecIn && !d->getBool("event");
        if ((hasExecIn || pure) && !reached.count(id))
            add("aviso", id, pure ? "Bloco de dado sem uso: ligue a saída dele numa entrada."
                                  : "Bloco solto: não está ligado a nenhum evento e não vai rodar.");
        if (type == "branch" && !linkedIn.count(id + ".cond"))
            add("aviso", id, "\"Se\" sem condição ligada: sempre segue por \"não\".");
        if ((type == "getLocal" || type == "setLocal") && ps.getStr("name").empty())
            add("erro", id, "Dê um nome para a variável local.");
        if (type.compare(0, 4, "list") == 0 || type == "forEachList") {
            if (ps.getStr("list").empty()) add("erro", id, "Dê um nome para a lista.");
            else if (ps.getStr("scope", "global") == "local" && !localLists.count(ps.getStr("list")) &&
                     (type == "listGet" || type == "listLength" || type == "listFind" || type == "forEachList" ||
                      type == "listRemove" || type == "listSet"))
                add("aviso", id, "A lista local \"" + ps.getStr("list") + "\" nunca recebe itens neste blueprint (fica vazia).");
        }
        if (type == "getLocal" && !ps.getStr("name").empty() && !localSet.count(ps.getStr("name")))
            add("aviso", id, "Nenhum bloco \"Mudar variável local\" guarda \"" + ps.getStr("name") + "\" (vale 0).");
        if (type == "callFunction" && !functions.count(ps.getStr("name")))
            add("erro", id, "Não existe função chamada \"" + ps.getStr("name") + "\".");
        // Referências dos parâmetros (só quando a entrada não vem de uma ligação).
        for (auto& p : d->get("params").items()) {
            const std::string pn = p.getStr("name"), k = p.getStr("kind");
            if (linkedIn.count(id + "." + pn)) continue;
            const std::string v = ps.getStr(pn);
            if (v.empty()) {
                if (k == "type" && (type == "forEach" || type == "findObject" || type == "count" || type == "event:collision" ||
                                    type == "event:death" || type == "event:enterArea" || type == "action:spawn"))
                    add("erro", id, "Escolha o tipo de objeto em \"" + p.getStr("label") + "\".");
                continue;
            }
            if (k == "type" && v.compare(0, 6, "grupo:") != 0 && !typeIds.count(v))
                add("erro", id, "Tipo de objeto inexistente em \"" + p.getStr("label") + "\": " + v);
            else if (k == "scene" && !sceneIds.count(v)) add("erro", id, "Fase inexistente: " + v);
            else if (k == "sound" && !soundIds.count(v)) add("erro", id, "Som inexistente: " + v);
        }
    }
    return out;
}

Json validateBlueprints(const Json& project) {
    Json out = Json::array();
    for (auto& b : project.get("blueprints").items()) {
        const Json problems = validateBlueprint(project, b);
        for (auto& e : problems.items()) {
            Json x = e;
            x["blueprint"] = b.getStr("id");
            x["name"] = b.getStr("name");
            out.push(x);
        }
    }
    return out;
}

namespace {
std::string lowerStr(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
} // namespace

Json repairBlueprint(const Json& project, const Json& bpIn, Json& fixes) {
    fixes = Json::array();
    Json bp = bpIn.isObject() ? bpIn : Json::object();
    if (!bp.get("nodes").isArray()) bp["nodes"] = Json::array();
    if (!bp.get("links").isArray()) bp["links"] = Json::array();
    // Ids repetidos ou vazios.
    std::set<std::string> ids;
    int next = 1;
    for (auto& n : bp["nodes"].items()) {
        std::string id = n.getStr("id");
        if (id.empty() || ids.count(id)) {
            while (ids.count("n" + std::to_string(next))) ++next;
            std::string nid = "n" + std::to_string(next);
            fixes.push("Bloco com id repetido ganhou o id " + nid + ".");
            n["id"] = nid;
            id = nid;
        }
        ids.insert(id);
    }
    // Blocos desconhecidos saem; parâmetros que faltam ganham o padrão; tipo de objeto escrito pelo nome vira o id.
    Json kept = Json::array();
    std::map<std::string, std::string> typeByName;
    std::set<std::string> typeIds;
    for (auto& t : project.get("objectTypes").items()) {
        typeIds.insert(t.getStr("id"));
        typeByName[lowerStr(t.getStr("name"))] = t.getStr("id");
    }
    for (auto& n : bp["nodes"].items()) {
        const Json* d = blueprintNodeDef(n.getStr("type"));
        if (!d) { fixes.push("Bloco desconhecido \"" + n.getStr("type") + "\" removido."); continue; }
        if (!n.get("params").isObject()) n["params"] = Json::object();
        for (auto& p : d->get("params").items()) {
            const std::string pn = p.getStr("name");
            if (!n["params"].has(pn)) n["params"][pn] = p.get("default");
            if (p.getStr("kind") == "type") {
                const std::string v = n["params"].getStr(pn);
                if (!v.empty() && v.compare(0, 6, "grupo:") != 0 && !typeIds.count(v)) {
                    auto it = typeByName.find(lowerStr(v));
                    if (it != typeByName.end()) {
                        n["params"][pn] = it->second;
                        fixes.push("\"" + v + "\" trocado pelo tipo de objeto com esse nome.");
                    }
                }
            }
        }
        if (!n.has("x")) n["x"] = 40;
        if (!n.has("y")) n["y"] = 40;
        kept.push(n);
    }
    bp["nodes"] = kept;
    std::map<std::string, const Json*> byId;
    for (auto& n : bp["nodes"].items()) byId[n.getStr("id")] = &n;
    // Ligações: só as válidas; uma por entrada de dado (fica a última); sem círculos de dados.
    std::vector<Json> links;
    for (auto& l : bp["links"].items()) links.push_back(l);
    std::map<std::string, size_t> dataIn;              // "nó.pino" -> posição em `out`
    std::vector<Json> out;
    std::map<std::string, std::vector<std::string>> src;   // nó -> nós de onde recebe dados
    std::function<bool(const std::string&, const std::string&, std::set<std::string>&)> dependsOn =
        [&](const std::string& a, const std::string& b, std::set<std::string>& seen) {
            if (a == b) return true;
            if (!seen.insert(a).second) return false;
            for (auto& s : src[a]) if (dependsOn(s, b, seen)) return true;
            return false;
        };
    for (auto& l : links) {
        const std::string f = l.getStr("from"), fp = l.getStr("fromPin"), t = l.getStr("to"), tp = l.getStr("toPin");
        auto fi = byId.find(f), ti = byId.find(t);
        const Json* fd = fi == byId.end() ? nullptr : blueprintNodeDef(fi->second->getStr("type"));
        const Json* td = ti == byId.end() ? nullptr : blueprintNodeDef(ti->second->getStr("type"));
        const Json* op = fd ? findPin(fd->get("outputs"), fp) : nullptr;
        const Json* ip = td ? findPin(td->get("inputs"), tp) : nullptr;
        if (!op || !ip) { fixes.push("Ligação quebrada removida (" + f + "." + fp + " → " + t + "." + tp + ")."); continue; }
        if (!typeCompatible(op->getStr("type"), ip->getStr("type"))) {
            fixes.push("Ligação de tipos que não combinam removida (" + op->getStr("label", fp) + " → " + ip->getStr("label", tp) + ").");
            continue;
        }
        if (ip->getStr("type") != "exec") {
            std::set<std::string> seen;
            if (dependsOn(f, t, seen)) { fixes.push("Ligação que fechava um círculo de dados removida."); continue; }
            auto it = dataIn.find(t + "." + tp);
            if (it != dataIn.end()) {
                fixes.push("A entrada \"" + ip->getStr("label", tp) + "\" tinha duas ligações: ficou a última.");
                out[it->second] = l;
                continue;
            }
            dataIn[t + "." + tp] = out.size();
            src[t].push_back(f);
        }
        out.push_back(l);
    }
    Json la = Json::array();
    for (auto& l : out) la.push(l);
    bp["links"] = la;
    return bp;
}

// ------------------------------------------------------------------ montador e exemplos
BlueprintBuilder::BlueprintBuilder(const std::string& id, const std::string& name) {
    bp_ = Json::object();
    bp_["id"] = id; bp_["name"] = name; bp_["scene"] = ""; bp_["enabled"] = true;
    bp_["nodes"] = Json::array(); bp_["links"] = Json::array();
}

std::string BlueprintBuilder::node(const std::string& type, Json params, float x, float y) {
    std::string id = "n" + std::to_string(next_++);
    Json n = Json::object();
    n["id"] = id; n["type"] = type;
    int i = (int)bp_["nodes"].size();
    n["x"] = x >= 0 ? x : 40.f + (float)(i % 4) * 260.f;
    n["y"] = y >= 0 ? y : 40.f + (float)(i / 4) * 200.f;
    if (!params.isObject()) params = Json::object();
    // Completa com os padrões do bloco (o editor mostra os valores).
    if (const Json* d = blueprintNodeDef(type))
        for (auto& p : d->get("params").items())
            if (!params.has(p.getStr("name"))) params[p.getStr("name")] = p.get("default");
    n["params"] = params;
    bp_["nodes"].push(n);
    return id;
}

BlueprintBuilder& BlueprintBuilder::link(const std::string& from, const std::string& fromPin, const std::string& to,
                                         const std::string& toPin) {
    Json l = Json::object();
    l["from"] = from; l["fromPin"] = fromPin; l["to"] = to; l["toPin"] = toPin;
    bp_["links"].push(l);
    return *this;
}

BlueprintBuilder& BlueprintBuilder::then(const std::string& from, const std::string& to, const std::string& fromPin) {
    return link(from, fromPin, to, "in");
}

namespace {
Json obj(std::initializer_list<std::pair<const char*, Json>> kv) {
    Json o = Json::object();
    for (auto& e : kv) o[e.first] = e.second;
    return o;
}
bool hasBehavior(const Json& t, const char* b) {
    for (auto& x : t.get("behaviors").items()) if (x.getStr("type") == b) return true;
    return false;
}
std::string lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
} // namespace

Json blueprintExamples(const Json& project) {
    std::string player, enemy, coin;
    for (auto& t : project.get("objectTypes").items()) {
        const std::string id = t.getStr("id"), nm = lower(t.getStr("name"));
        bool ctl = false;
        for (auto& b : t.get("behaviors").items())
            if ((b.getStr("type") == "platformer" || b.getStr("type") == "topdown") && b.getBool("controlled", true)) ctl = true;
        if (player.empty() && ctl) player = id;
        else if (enemy.empty() && (hasBehavior(t, "enemyAI") || nm.find("inimigo") != std::string::npos ||
                                   nm.find("zumbi") != std::string::npos || nm.find("slime") != std::string::npos))
            enemy = id;
        if (coin.empty() && (nm.find("moeda") != std::string::npos || nm.find("coin") != std::string::npos)) coin = id;
    }
    Json ex = Json::array();
    auto push = [&](const char* id, const char* name, const char* help, const Json& bp) {
        Json e = Json::object();
        e["id"] = id; e["name"] = name; e["help"] = help; e["blueprint"] = bp;
        ex.push(e);
    };
    {   // Moeda dá ponto e mostra o placar.
        BlueprintBuilder b("bp_moeda", "Moeda dá ponto");
        auto ev = b.node("event:collision", obj({{"a", player}, {"b", coin}}), 40, 40);
        auto add = b.node("setVar", obj({{"scope", "global"}, {"name", "pontos"}, {"op", "add"}, {"value", 1}}), 320, 40);
        auto des = b.node("action:destroy", obj({{"target", "other"}}), 600, 40);
        auto msg = b.node("action:message", obj({{"seconds", 1.5}}), 880, 40);
        auto get = b.node("getVar", obj({{"scope", "global"}, {"name", "pontos"}}), 320, 260);
        auto txt = b.node("join", obj({{"a", "Pontos: "}}), 600, 260);
        b.then(ev, add).then(add, des).then(des, msg);
        b.link(get, "value", txt, "b").link(txt, "result", msg, "text");
        push("moeda", "Moeda dá ponto", "Ao tocar numa moeda: soma 1 ponto, tira a moeda e mostra o placar.", b.build());
    }
    {   // Inimigos perseguem quando o jogador chega perto.
        BlueprintBuilder b("bp_perseguir", "Inimigos perseguem");
        auto ev = b.node("event:everyFrame", Json::object(), 40, 40);
        auto each = b.node("forEach", obj({{"object", enemy}}), 300, 40);
        auto dist = b.node("distance", obj({{"b", "player"}}), 300, 260);
        auto cmp = b.node("compare", obj({{"op", "<"}, {"b", 400}}), 560, 260);
        auto br = b.node("branch", Json::object(), 560, 40);
        auto mv = b.node("moveToward", obj({{"target", "player"}, {"speed", 70}}), 820, 40);
        b.then(ev, each).then(each, br, "body").then(br, mv, "true");
        b.link(each, "item", dist, "a").link(dist, "value", cmp, "a").link(cmp, "result", br, "cond").link(each, "item", mv, "object");
        push("perseguir", "Inimigos perseguem", "Cada inimigo a menos de 400 px anda até o jogador.", b.build());
    }
    {   // Vitória quando não sobra inimigo.
        BlueprintBuilder b("bp_vitoria", "Vitória");
        auto ev = b.node("event:everyFrame", Json::object(), 40, 40);
        auto cnt = b.node("cond:count", obj({{"object", enemy}, {"op", "=="}, {"value", 0}}), 300, 40);
        auto once = b.node("doOnce", Json::object(), 580, 40);
        auto end = b.node("action:endGame", obj({{"text", "Você venceu!"}}), 840, 40);
        b.then(ev, cnt).then(cnt, once, "true").then(once, end);
        push("vitoria", "Vitória ao derrotar todos", "Quando não sobra nenhum inimigo, mostra a tela de vitória.", b.build());
    }
    {   // Contagem regressiva.
        BlueprintBuilder b("bp_tempo", "Contagem regressiva");
        auto st = b.node("event:start", Json::object(), 40, 40);
        auto set = b.node("setVar", obj({{"scope", "global"}, {"name", "tempo"}, {"op", "set"}, {"value", 60}}), 300, 40);
        auto tick = b.node("event:timer", obj({{"seconds", 1}}), 40, 260);
        auto dec = b.node("setVar", obj({{"scope", "global"}, {"name", "tempo"}, {"op", "add"}, {"value", -1}}), 300, 260);
        auto get = b.node("getVar", obj({{"scope", "global"}, {"name", "tempo"}}), 300, 480);
        auto cmp = b.node("compare", obj({{"op", "<="}, {"b", 0}}), 560, 480);
        auto br = b.node("branch", Json::object(), 560, 260);
        auto end = b.node("action:endGame", obj({{"text", "O tempo acabou!"}}), 820, 260);
        b.then(st, set).then(tick, dec).then(dec, br).then(br, end, "true");
        b.link(get, "value", cmp, "a").link(cmp, "result", br, "cond");
        push("tempo", "Contagem regressiva", "60 segundos para terminar a fase (variável global \"tempo\").", b.build());
    }
    {   // Pulo duplo com variável do objeto.
        BlueprintBuilder b("bp_ataque_area", "Ataque em área");
        auto ev = b.node("event:button", obj({{"input", "action1"}}), 40, 40);
        auto each = b.node("forEach", obj({{"object", enemy}}), 300, 40);
        auto dist = b.node("distance", obj({{"b", "player"}}), 300, 260);
        auto cmp = b.node("compare", obj({{"op", "<"}, {"b", 120}}), 560, 260);
        auto br = b.node("branch", Json::object(), 560, 40);
        auto dmg = b.node("action:damage", obj({{"amount", 1}}), 820, 40);
        auto shake = b.node("action:cameraShake", Json::object(), 300, 480);
        b.then(ev, each).then(each, br, "body").then(br, dmg, "true").then(each, shake, "done");
        b.link(each, "item", dist, "a").link(dist, "value", cmp, "a").link(cmp, "result", br, "cond").link(each, "item", dmg, "target");
        push("ataque_area", "Ataque em área", "No botão de ação, todo inimigo a menos de 120 px leva dano e a câmera treme.",
             b.build());
    }
    {   // Lista local: marca os inimigos perto, espera e acerta todos os marcados (mesmo se andaram para longe).
        BlueprintBuilder b("bp_marcar", "Ataque marcado (lista)");
        auto ev = b.node("event:button", obj({{"input", "skill1"}}), 40, 40);
        auto each = b.node("forEach", obj({{"object", enemy}}), 300, 40);
        auto dist = b.node("distance", obj({{"b", "player"}}), 300, 260);
        auto cmp = b.node("compare", obj({{"op", "<"}, {"b", 250}}), 560, 260);
        auto br = b.node("branch", Json::object(), 560, 40);
        auto add = b.node("listAdd", obj({{"scope", "local"}, {"list", "marcados"}}), 820, 40);
        auto fx = b.node("action:emitParticles", obj({{"target", "self"}, {"preset", "sparks"}, {"count", 8}}), 1080, 40);
        auto wait = b.node("delay", obj({{"seconds", 0.6}}), 300, 480);
        auto hit = b.node("forEachList", obj({{"scope", "local"}, {"list", "marcados"}}), 560, 480);
        auto dmg = b.node("action:damage", obj({{"amount", 2}}), 820, 480);
        auto cnt = b.node("listLength", obj({{"scope", "local"}, {"list", "marcados"}}), 820, 700);
        auto txt = b.node("join", obj({{"a", "Acertos: "}}), 1080, 700);
        auto msg = b.node("action:message", obj({{"seconds", 1.2}}), 1080, 480);
        b.then(ev, each).then(each, br, "body").then(br, add, "true").then(add, fx).then(each, wait, "done").then(wait, hit)
         .then(hit, dmg, "body").then(hit, msg, "done");
        b.link(each, "item", dist, "a").link(dist, "value", cmp, "a").link(cmp, "result", br, "cond").link(each, "item", add, "value")
         .link(each, "item", fx, "target").link(hit, "item", dmg, "target").link(cnt, "value", txt, "b").link(txt, "result", msg, "text");
        push("marcar", "Ataque marcado (lista)",
             "No Poder 1: marca os inimigos a menos de 250 px numa lista local, espera 0,6 s e acerta todos os marcados.", b.build());
    }
    return ex;
}

// ================================================================== interpretador (World)

namespace {
double toNum(const Json& v) {
    if (v.isNumber() || v.isBool()) return v.num();
    if (v.isString()) return std::atof(v.str().c_str());
    return 0;
}
bool toBool(const Json& v) {
    if (v.isBool() || v.isNumber()) return v.num() != 0;
    if (v.isString()) return !v.str().empty() && v.str() != "0" && v.str() != "false";
    return false;
}
std::string numText(double d) {
    char buf[32];
    if (std::fabs(d - std::round(d)) < 1e-9 && std::fabs(d) < 1e15) std::snprintf(buf, sizeof buf, "%lld", (long long)std::llround(d));
    else {
        std::snprintf(buf, sizeof buf, "%.2f", d);
        std::string s = buf;
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
        return s;
    }
    return buf;
}
std::string toText(const Json& v) {
    if (v.isString()) return v.str();
    if (v.isBool()) return v.boolean() ? "sim" : "não";
    if (v.isNumber()) return numText(v.num());
    if (v.isObject()) return "objeto";
    if (v.isArray()) {
        std::string r;
        for (size_t i = 0; i < v.size(); ++i) r += (i ? ", " : "") + toText(v[i]);
        return r;
    }
    return "";
}
// Valor digitado num campo de "qualquer" tipo: "12" vira número; o resto fica texto.
Json literal(const Json& v) {
    if (!v.isString()) return v;
    const std::string& s = v.str();
    if (s.empty()) return v;
    char* end = nullptr;
    double d = std::strtod(s.c_str(), &end);
    while (end && *end == ' ') ++end;
    if (end && *end == 0 && s[0] != ' ') return Json(d);
    return v;
}
// Igualdade para "procurar"/"tirar pelo valor": objetos pelo uid, números com folga, o resto pelo texto.
bool sameValue(const Json& a, const Json& b) {
    if (a.isObject() || b.isObject())
        return a.isObject() && b.isObject() && a.getInt("uid", -1) == b.getInt("uid", -2);
    if ((a.isNumber() || a.isBool()) && (b.isNumber() || b.isBool())) return std::fabs(a.num() - b.num()) < 1e-9;
    if (a.isNumber() && b.isString()) return std::fabs(a.num() - toNum(b)) < 1e-9 && !b.str().empty();
    if (b.isNumber() && a.isString()) return std::fabs(b.num() - toNum(a)) < 1e-9 && !a.str().empty();
    return toText(a) == toText(b);
}
} // namespace

void World::compileBlueprints() {
    bps_.clear();
    bpFunctions_.clear();
    bpDelays_.clear();
    for (auto& b : proj_->get("blueprints").items()) {
        if (!b.getBool("enabled", true)) continue;
        const std::string sc = b.getStr("scene");
        if (!sc.empty() && !sceneId.empty() && sc != sceneId) continue;
        const Json problems = validateBlueprint(*proj_, b);
        for (auto& e : problems.items())
            if (e.getStr("level") == "erro") {
                if (ruleLog.size() >= 40) ruleLog.erase(ruleLog.begin());
                ruleLog.push_back("⚠ " + b.getStr("name") + ": " + e.getStr("message"));
            }
        BpGraphRT g;
        g.name = b.getStr("name", "blueprint");
        std::map<std::string, int> idx;
        for (auto& n : b.get("nodes").items()) {
            BpNodeRT r;
            r.type = n.getStr("type");
            r.def = blueprintNodeDef(r.type);
            r.params = n.get("params").isObject() ? n.get("params") : Json::object();
            if (r.type.compare(0, 7, "action:") == 0 || r.type.compare(0, 5, "cond:") == 0) {
                r.act = r.params;
                r.act["type"] = r.type.substr(r.type.find(':') + 1);
                applyCatalogDefaults(r.type[0] == 'a' ? "actions" : "conditions", r.act);
            }
            idx[n.getStr("id")] = (int)g.nodes.size();
            g.nodes.push_back(std::move(r));
        }
        for (auto& l : b.get("links").items()) {
            auto fi = idx.find(l.getStr("from")), ti = idx.find(l.getStr("to"));
            if (fi == idx.end() || ti == idx.end()) continue;
            BpNodeRT& to = g.nodes[(size_t)ti->second];
            const Json* ip = to.def ? findPin(to.def->get("inputs"), l.getStr("toPin")) : nullptr;
            if (!ip) continue;
            if (ip->getStr("type") == "exec") {
                g.nodes[(size_t)fi->second].execOut[l.getStr("fromPin")].push_back(ti->second);
            } else {
                BpNodeRT::DataIn d;
                d.pin = l.getStr("toPin");
                d.src = fi->second;
                d.srcPin = l.getStr("fromPin");
                d.type = ip->getStr("type");
                // Tipo do parâmetro da ação/condição (número, sim/não ou texto) para converter o valor ligado.
                d.kind = d.type;
                if (to.def)
                    for (auto& p : to.def->get("params").items())
                        if (p.getStr("name") == d.pin) {
                            const std::string k = p.getStr("kind");
                            if (k == "number" || k == "bool") d.kind = k;
                        }
                to.dataIn.push_back(d);
            }
        }
        int gi = (int)bps_.size();
        bps_.push_back(std::move(g));
        // Eventos viram regras do mesmo motor de regras; funções ficam numa tabela por nome.
        BpGraphRT& gr = bps_.back();
        for (size_t i = 0; i < gr.nodes.size(); ++i) {
            const BpNodeRT& n = gr.nodes[i];
            if (n.type == "function") { bpFunctions_[n.params.getStr("name")] = {gi, (int)i}; continue; }
            if (n.type.compare(0, 6, "event:") != 0) continue;
            Json rule = Json::object();
            rule["name"] = "🧩 " + gr.name;
            Json tr = n.params;
            tr["type"] = n.type.substr(6);
            rule["trigger"] = tr;
            rule["conditions"] = Json::array();
            Json act = Json::object();
            act["type"] = "_blueprint"; act["g"] = gi; act["n"] = (int)i;
            Json acts = Json::array();
            acts.push(act);
            rule["actions"] = acts;
            bpRuleJson_.push_back(rule);
            addRule(bpRuleJson_.back());
        }
    }
}

int World::bpValid(int idx) const {
    return idx >= 0 && idx < (int)instances.size() && !instances[(size_t)idx].dead ? idx : -1;
}

Json World::bpObjVal(int idx) const {
    if (bpValid(idx) < 0) return Json();
    Json o = Json::object();
    o["uid"] = instances[(size_t)idx].uid;
    o["i"] = idx;   // dica: onde estava (confere pelo uid)
    return o;
}

int World::bpObjIdx(const Json& v) const {
    if (!v.isObject()) return -1;
    int uid = v.getInt("uid", -1), i = v.getInt("i", -1);
    if (uid < 0) return -1;
    if (i >= 0 && i < (int)instances.size() && instances[(size_t)i].uid == uid) return bpValid(i);
    for (size_t k = 0; k < instances.size(); ++k)
        if (instances[k].uid == uid) return bpValid((int)k);
    return -1;
}

Json* World::bpList(BpCtx& c, int n) {
    const Json& p = bps_[(size_t)c.g].nodes[(size_t)n].params;
    const std::string name = p.getStr("list", "lista");
    Json& l = p.getStr("scope", "global") == "local" ? c.vars[name] : state.lists[name];
    if (!l.isArray()) l = Json::array();
    return &l;
}

int World::bpObjParam(const Json& params, const std::string& name, const char* def, const BpCtx& c) const {
    const std::string v = params.getStr(name, def);
    if (v == "none") return -1;
    if (v == "other") return bpValid(c.other);
    if (v == "player") return playerIndex();
    return bpValid(c.self);
}

Json World::bpInput(BpCtx& c, int n, const std::string& pin, const Json& def) {
    const BpNodeRT& node = bps_[(size_t)c.g].nodes[(size_t)n];
    for (auto& d : node.dataIn) if (d.pin == pin) return bpEval(c, d.src, d.srcPin);
    const Json& v = node.params.get(pin);
    return v.isNull() ? def : v;
}

int World::bpObject(BpCtx& c, int n, const std::string& pin, const char* def) {
    const BpNodeRT& node = bps_[(size_t)c.g].nodes[(size_t)n];
    for (auto& d : node.dataIn)
        if (d.pin == pin) {
            return bpObjIdx(bpEval(c, d.src, d.srcPin));
        }
    return bpObjParam(node.params, pin, def, c);
}

Json World::bpEval(BpCtx& c, int n, const std::string& pin) {
    if (++c.depth > 200 || --c.budget < 0) { c.depth--; return Json(); }
    struct DepthGuard { int& d; ~DepthGuard() { --d; } } guard{c.depth};
    const BpNodeRT& node = bps_[(size_t)c.g].nodes[(size_t)n];
    const std::string& t = node.type;
    const Json& p = node.params;
    if (t.compare(0, 6, "event:") == 0 || t == "function") {
        if (pin == "self") return bpObjVal(c.self);
        if (pin == "other") return bpObjVal(c.other);
        return Json();
    }
    if (t == "number" || t == "bool" || t == "text") return p.get("value");
    if (t == "repeat" || t == "forEach" || t == "forEachList") {
        auto it = c.locals.find(n * 2 + (pin == "item" ? 1 : 0));
        return it == c.locals.end() ? (pin == "item" ? Json() : Json(0)) : it->second;
    }
    if (t == "getLocal") {
        auto it = c.vars.find(p.getStr("name"));
        return it == c.vars.end() ? Json(0) : it->second;
    }
    if (t == "listGet" || t == "listLength" || t == "listFind") {
        const Json l = *bpList(c, n);   // cópia: a lista pode mudar enquanto o valor é usado
        if (t == "listLength") return Json((double)l.size());
        if (t == "listGet") {
            long i = (long)std::floor(toNum(bpInput(c, n, "index", Json(0))));
            if (i < 0) i += (long)l.size();
            return i >= 0 && i < (long)l.size() ? l[(size_t)i] : Json();
        }
        Json v = literal(bpInput(c, n, "value", Json(0)));
        int found = -1;
        for (size_t i = 0; i < l.size(); ++i) if (sameValue(l[i], v)) { found = (int)i; break; }
        return pin == "found" ? Json(found >= 0) : Json(found);
    }
    if (t == "getVar") {
        const std::string name = p.getStr("name");
        if (p.getStr("scope", "global") == "object") {
            int o = bpObject(c, n, "object", "self");
            if (o < 0) return Json(0);
            auto it = instances[(size_t)o].vars.find(name);
            return Json(it == instances[(size_t)o].vars.end() ? 0.0 : it->second);
        }
        auto it = state.globals.find(name);
        return Json(it == state.globals.end() ? 0.0 : it->second);
    }
    if (t == "getItem") {
        auto it = state.items.find(p.getStr("item"));
        return Json(it == state.items.end() ? 0 : it->second);
    }
    if (t == "math") {
        double a = toNum(bpInput(c, n, "a", Json(0))), b = toNum(bpInput(c, n, "b", Json(0)));
        const std::string op = p.getStr("op", "+");
        double r = 0;
        if (op == "+") r = a + b;
        else if (op == "-") r = a - b;
        else if (op == "*") r = a * b;
        else if (op == "/") r = b == 0 ? 0 : a / b;
        else if (op == "min") r = std::min(a, b);
        else if (op == "max") r = std::max(a, b);
        else if (op == "%") r = b == 0 ? 0 : std::fmod(a, b);
        else if (op == "pow") r = std::pow(a, b);
        return Json(std::isfinite(r) ? r : 0.0);
    }
    if (t == "func") {
        double a = toNum(bpInput(c, n, "a", Json(0)));
        const std::string fn = p.getStr("fn", "abs");
        const double rad = 3.14159265358979 / 180.0;
        double r = fn == "abs" ? std::fabs(a) : fn == "round" ? std::round(a) : fn == "floor" ? std::floor(a)
                 : fn == "ceil" ? std::ceil(a) : fn == "sqrt" ? (a > 0 ? std::sqrt(a) : 0) : fn == "sin" ? std::sin(a * rad)
                 : fn == "cos" ? std::cos(a * rad) : fn == "neg" ? -a : a;
        return Json(r);
    }
    if (t == "compare") {
        double a = toNum(bpInput(c, n, "a", Json(0))), b = toNum(bpInput(c, n, "b", Json(0)));
        const std::string op = p.getStr("op", ">=");
        bool r = op == "==" ? std::fabs(a - b) < 1e-9 : op == "!=" ? std::fabs(a - b) >= 1e-9 : op == "<" ? a < b
               : op == "<=" ? a <= b : op == ">" ? a > b : a >= b;
        return Json(r);
    }
    if (t == "and") return Json(toBool(bpInput(c, n, "a", Json(true))) && toBool(bpInput(c, n, "b", Json(true))));
    if (t == "or") return Json(toBool(bpInput(c, n, "a", Json(false))) || toBool(bpInput(c, n, "b", Json(false))));
    if (t == "not") return Json(!toBool(bpInput(c, n, "a", Json(false))));
    if (t == "random") {
        double lo = toNum(bpInput(c, n, "min", Json(0))), hi = toNum(bpInput(c, n, "max", Json(10)));
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        double u = (rng_ % 1000000) / 1000000.0;
        if (p.getBool("integer", true)) return Json(std::floor(lo + u * (std::floor(hi) - lo + 1)));
        return Json(lo + u * (hi - lo));
    }
    if (t == "join") return Json(toText(bpInput(c, n, "a", Json(""))) + toText(bpInput(c, n, "b", Json(""))));
    if (t == "time") return Json(time);
    if (t == "object") return bpObjVal(bpObjParam(p, "which", "player", c));
    if (t == "count") {
        int ref = -1;
        std::string group;
        const std::string o = p.getStr("object");
        if (o.compare(0, 6, "grupo:") == 0) group = o.substr(6); else ref = typeIndex(o);
        int k = 0;
        for (auto& in : instances) if (!in.dead && (ref >= 0 || !group.empty()) && typeMatches(in.type, ref, group)) ++k;
        return Json(k);
    }
    if (t == "findObject") {
        int ref = -1;
        std::string group;
        const std::string o = p.getStr("object");
        if (o.compare(0, 6, "grupo:") == 0) group = o.substr(6); else ref = typeIndex(o);
        int from = bpObject(c, n, "from", "self");
        if (from < 0) from = playerIndex();
        const std::string which = p.getStr("which", "nearest");
        std::vector<int> found;
        for (size_t i = 0; i < instances.size(); ++i)
            if (!instances[i].dead && (int)i != from && (ref >= 0 || !group.empty()) && typeMatches(instances[i].type, ref, group))
                found.push_back((int)i);
        int r = -1;
        if (!found.empty()) {
            if (which == "first") r = found[0];
            else if (which == "random") {
                rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
                r = found[rng_ % found.size()];
            } else {
                float best = 1e30f;
                for (int i : found) {
                    float dx = from >= 0 ? instances[(size_t)i].x - instances[(size_t)from].x : 0;
                    float dy = from >= 0 ? instances[(size_t)i].y - instances[(size_t)from].y : 0;
                    float d = dx * dx + dy * dy;
                    if (d < best) { best = d; r = i; }
                }
            }
        }
        if (pin == "found") return Json(r >= 0);
        return bpObjVal(r);
    }
    if (t == "getProp") {
        int o = bpObject(c, n, "object", "self");
        if (o < 0) return Json(0);
        const Instance& in = instances[(size_t)o];
        const std::string pr = p.getStr("prop", "x");
        double v = pr == "x" ? in.x : pr == "y" ? in.y : pr == "z" ? in.z : pr == "vx" ? in.vx : pr == "vy" ? in.vy
                 : pr == "hp" ? in.hp : pr == "maxHp" ? in.maxHp : pr == "heading" ? in.heading : pr == "onGround" ? (in.onGround ? 1 : 0) : 0;
        return Json(v);
    }
    if (t == "distance") {
        int a = bpObject(c, n, "a", "self"), b = bpObject(c, n, "b", "player");
        if (a < 0 || b < 0) return Json(1e9);
        const Instance& ia = instances[(size_t)a];
        const Instance& ib = instances[(size_t)b];
        double dx = ia.x - ib.x, dy = ia.y - ib.y, dz = ia.z - ib.z;
        return Json(std::sqrt(dx * dx + dy * dy + dz * dz));
    }
    if (t == "isValid") return Json(bpObject(c, n, "object", "self") >= 0);
    if (t.compare(0, 5, "cond:") == 0) return Json(bpCondition(c, n));
    return Json();
}

Json World::bpBuildBlock(BpCtx& c, int n, int& self) {
    const BpNodeRT& node = bps_[(size_t)c.g].nodes[(size_t)n];
    Json a = node.act;
    self = c.self;
    for (auto& d : node.dataIn) {
        if (d.type == "object") {
            if (d.pin != "target") continue;
            self = bpObjIdx(bpEval(c, d.src, d.srcPin));
            a["target"] = "self";
            if (self < 0) a["_skip"] = true;
            continue;
        }
        Json v = bpEval(c, d.src, d.srcPin);
        if (d.kind == "number") a[d.pin] = toNum(v);
        else if (d.kind == "bool") a[d.pin] = toBool(v);
        else a[d.pin] = toText(v);
    }
    return a;
}

bool World::bpCondition(BpCtx& c, int n) {
    int self;
    Json cj = bpBuildBlock(c, n, self);
    if (cj.getBool("_skip")) return false;
    int other = c.other;
    return evalCondition(cj, self, other);
}

void World::bpFollow(BpCtx& c, int n, const std::string& pin) {
    const BpNodeRT& node = bps_[(size_t)c.g].nodes[(size_t)n];
    auto it = node.execOut.find(pin);
    if (it == node.execOut.end()) return;
    std::vector<int> next = it->second;   // cópia: a execução pode recompilar as regras (troca de fase)
    for (int t : next) {
        if (c.budget <= 0 || c.g >= (int)bps_.size() || c.gen != bpGen_) return;
        bpExec(c, t);
    }
}

void World::bpExec(BpCtx& c, int n) {
    if (c.g >= (int)bps_.size() || c.gen != bpGen_) return;
    if (--c.budget < 0 || c.depth >= 200) {
        c.budget = std::min(c.budget, 0);
        if (!c.warned) {
            c.warned = true;
            if (ruleLog.size() >= 40) ruleLog.erase(ruleLog.begin());
            ruleLog.push_back("⚠ " + bps_[(size_t)c.g].name + ": blocos demais de uma vez (laço sem fim?)");
        }
        return;
    }
    ++c.depth;
    struct DepthGuard { int& d; ~DepthGuard() { --d; } } guard{c.depth};
    BpNodeRT& node = bps_[(size_t)c.g].nodes[(size_t)n];
    const std::string t = node.type;
    const Json& p = node.params;
    if (t.compare(0, 7, "action:") == 0) {
        int self;
        Json a = bpBuildBlock(c, n, self);
        if (!a.getBool("_skip")) runAction(a, self, c.other);
        bpFollow(c, n, "out");
    } else if (t.compare(0, 5, "cond:") == 0) {
        bpFollow(c, n, bpCondition(c, n) ? "true" : "false");
    } else if (t == "branch") {
        bpFollow(c, n, toBool(bpInput(c, n, "cond", Json(false))) ? "true" : "false");
    } else if (t == "sequence") {
        bpFollow(c, n, "1");
        bpFollow(c, n, "2");
        bpFollow(c, n, "3");
    } else if (t == "repeat") {
        int count = std::max(0, std::min(1000, (int)toNum(bpInput(c, n, "count", Json(3)))));
        for (int i = 0; i < count && c.budget > 0; ++i) {
            c.locals[n * 2] = Json(i);
            bpFollow(c, n, "body");
        }
        bpFollow(c, n, "done");
    } else if (t == "forEach") {
        int ref = -1;
        std::string group;
        const std::string o = p.getStr("object");
        if (o.compare(0, 6, "grupo:") == 0) group = o.substr(6); else ref = typeIndex(o);
        std::vector<int> list;
        if (ref >= 0 || !group.empty())
            for (size_t i = 0; i < instances.size(); ++i)
                if (!instances[i].dead && typeMatches(instances[i].type, ref, group)) list.push_back((int)i);
        int k = 0;
        for (int i : list) {
            if (c.budget <= 0) break;
            if (bpValid(i) < 0) continue;
            c.locals[n * 2] = Json(k++);
            c.locals[n * 2 + 1] = bpObjVal(i);
            bpFollow(c, n, "body");
        }
        bpFollow(c, n, "done");
    } else if (t == "forEachList") {
        const Json l = *bpList(c, n);   // cópia: mexer na lista dentro do laço não atrapalha a volta
        for (size_t i = 0; i < l.size() && c.budget > 0; ++i) {
            c.locals[n * 2] = Json((double)i);
            c.locals[n * 2 + 1] = l[i];
            bpFollow(c, n, "body");
        }
        bpFollow(c, n, "done");
    } else if (t == "setLocal") {
        Json v = literal(bpInput(c, n, "value", Json(0)));
        Json& x = c.vars[p.getStr("name")];
        if (p.getStr("op", "set") == "add") x = Json(toNum(x) + toNum(v));
        else x = v;
        bpFollow(c, n, "out");
    } else if (t == "listAdd" || t == "listSet" || t == "listRemove" || t == "listClear") {
        Json* l = bpList(c, n);
        if (t == "listClear") *l = Json::array();
        else if (t == "listAdd") {
            if (l->size() < 100000) l->push(literal(bpInput(c, n, "value", Json(0))));
        } else {
            long sz = (long)l->size();
            if (t == "listRemove" && p.getStr("by", "index") == "value") {
                Json v = literal(bpInput(c, n, "value", Json(0)));
                for (size_t i = 0; i < l->size(); ++i) if (sameValue((*l)[i], v)) { l->erase(i); break; }
            } else {
                long i = (long)std::floor(toNum(bpInput(c, n, "index", Json(0))));
                if (i < 0) i += sz;
                if (i >= 0 && i < sz) {
                    if (t == "listSet") (*l)[(size_t)i] = literal(bpInput(c, n, "value", Json(0)));
                    else l->erase((size_t)i);
                }
            }
        }
        bpFollow(c, n, "out");
    } else if (t == "doOnce") {
        if (!node.once) { node.once = true; bpFollow(c, n, "out"); }
    } else if (t == "delay") {
        BpDelay d;
        d.g = c.g; d.n = n;
        d.t = (float)std::max(0.0, toNum(bpInput(c, n, "seconds", Json(1))));
        d.selfUid = bpValid(c.self) >= 0 ? instances[(size_t)c.self].uid : -1;
        d.otherUid = bpValid(c.other) >= 0 ? instances[(size_t)c.other].uid : -1;
        d.locals = c.locals;
        d.vars = c.vars;
        bpDelays_.push_back(d);
    } else if (t == "callFunction") {
        auto it = bpFunctions_.find(p.getStr("name"));
        if (it != bpFunctions_.end()) {
            BpCtx f = c;
            f.g = it->second.first;
            f.locals.clear();
            f.vars.clear();   // a função tem as variáveis locais dela
            bpFollow(f, it->second.second, "out");
            c.budget = f.budget;
        }
        bpFollow(c, n, "out");
    } else if (t == "setVar") {
        const std::string name = p.getStr("name");
        double v = toNum(bpInput(c, n, "value", Json(0)));
        bool add = p.getStr("op", "set") == "add";
        if (p.getStr("scope", "global") == "object") {
            int o = bpObject(c, n, "object", "self");
            if (o >= 0) { double& x = instances[(size_t)o].vars[name]; x = add ? x + v : v; }
        } else {
            double& x = state.globals[name];
            x = add ? x + v : v;
        }
        bpFollow(c, n, "out");
    } else if (t == "setProp") {
        int o = bpObject(c, n, "object", "self");
        if (o >= 0) {
            Instance& in = instances[(size_t)o];
            float v = (float)toNum(bpInput(c, n, "value", Json(0)));
            const std::string pr = p.getStr("prop", "x");
            if (pr == "x") in.x = v;
            else if (pr == "y") in.y = v;
            else if (pr == "z") in.z = v;
            else if (pr == "vx") in.vx = v;
            else if (pr == "vy") in.vy = v;
            else if (pr == "heading") in.heading = v;
            else if (pr == "hp") {
                in.hp = in.maxHp > 0 ? std::min(v, in.maxHp) : v;
                if (in.hp <= 0 && in.maxHp > 0) kill(o);
            }
        }
        bpFollow(c, n, "out");
    } else if (t == "moveToward" || t == "lookAt") {
        int o = bpObject(c, n, "object", "self"), tg = bpObject(c, n, "target", "player");
        if (o >= 0 && tg >= 0 && o != tg) {
            Instance& in = instances[(size_t)o];
            const TypeRT& ty = types[(size_t)in.type];
            float dx = instances[(size_t)tg].x - in.x, dy = instances[(size_t)tg].y - in.y;
            if (sideView_) dy = 0;
            float len = std::sqrt(dx * dx + dy * dy);
            if (len > 0.5f) {
                dx /= len; dy /= len;
                if (t == "moveToward") {
                    float speed = (float)toNum(bpInput(c, n, "speed", Json(80)));
                    float step = std::min(std::fabs(speed) / 60.f, len);
                    if (speed < 0) { dx = -dx; dy = -dy; }
                    float ox = in.x, oy = in.y;
                    in.x += dx * step;
                    if (overlapsSolid(in.box(ty), false, in.y, &in)) in.x = ox;
                    in.y += dy * step;
                    if (overlapsSolid(in.box(ty), dy > 0, oy, &in)) in.y = oy;
                    // Objetos sem movimento próprio: a velocidade só serve para a animação de andar.
                    if (!ty.moves()) { in.vx = (in.x - ox) * 60.f; in.vy = sideView_ ? 0 : (in.y - oy) * 60.f; in.bpWalk = 2; }
                }
                in.heading = std::atan2(dx, dy) * 57.29578f;
                if (std::fabs(dx) > 0.05f) in.facingLeft = dx < 0;
            }
        }
        bpFollow(c, n, "out");
    } else if (t.compare(0, 6, "event:") == 0 || t == "function") {
        bpFollow(c, n, "out");
    }
}

void World::runBlueprintEvent(int g, int n, int self, int other) {
    if (g < 0 || g >= (int)bps_.size() || n < 0 || n >= (int)bps_[(size_t)g].nodes.size()) return;
    BpCtx c;
    c.g = g; c.self = self; c.other = other; c.gen = bpGen_;
    bpFollow(c, n, "out");
}

void World::updateBlueprints(float dt) {
    for (auto& in : instances)
        if (in.bpWalk > 0 && --in.bpWalk == 0) { in.vx = 0; in.vy = 0; }
    if (bpDelays_.empty()) return;
    std::vector<BpDelay> ready;
    for (size_t i = 0; i < bpDelays_.size();) {
        bpDelays_[i].t -= dt;
        if (bpDelays_[i].t <= 0) { ready.push_back(bpDelays_[i]); bpDelays_.erase(bpDelays_.begin() + (long)i); }
        else ++i;
    }
    const int gen = bpGen_;
    for (auto& d : ready) {
        if (gen != bpGen_) break;   // a fase mudou no meio
        auto idxOf = [&](int uid) {
            if (uid < 0) return -1;
            Instance* p = findInstance(uid);
            return p && !p->dead ? (int)(p - instances.data()) : -1;
        };
        BpCtx c;
        c.g = d.g; c.self = idxOf(d.selfUid); c.other = idxOf(d.otherUid); c.gen = bpGen_;
        c.locals = d.locals;
        c.vars = d.vars;
        bpFollow(c, d.n, "out");
    }
}

} // namespace mg
