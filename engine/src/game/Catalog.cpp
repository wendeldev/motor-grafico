#include "Catalog.h"

namespace mg {

namespace {

// Construtores de parâmetros ------------------------------------------------
Json pNum(const char* name, const char* label, double def, double min, double max, double step) {
    Json p = Json::object();
    p["name"] = name; p["label"] = label; p["kind"] = "number";
    p["default"] = def; p["min"] = min; p["max"] = max; p["step"] = step;
    return p;
}
Json pBool(const char* name, const char* label, bool def) {
    Json p = Json::object();
    p["name"] = name; p["label"] = label; p["kind"] = "bool"; p["default"] = def;
    return p;
}
Json pText(const char* name, const char* label, const char* def) {
    Json p = Json::object();
    p["name"] = name; p["label"] = label; p["kind"] = "text"; p["default"] = def;
    return p;
}
// kind de referência: "type" (tipo de objeto), "scene", "sound", "item", "quest", "input"
Json pRef(const char* name, const char* label, const char* kind, const char* def = "") {
    Json p = Json::object();
    p["name"] = name; p["label"] = label; p["kind"] = kind; p["default"] = def;
    return p;
}
Json pChoice(const char* name, const char* label, std::initializer_list<std::pair<const char*, const char*>> opts,
             const char* def) {
    Json p = Json::object();
    p["name"] = name; p["label"] = label; p["kind"] = "choice"; p["default"] = def;
    Json o = Json::array();
    for (auto& kv : opts) {
        Json e = Json::object();
        e["value"] = kv.first; e["label"] = kv.second;
        o.push(e);
    }
    p["options"] = o;
    return p;
}
Json pTarget(const char* name = "target", const char* label = "Alvo", const char* def = "self") {
    return pChoice(name, label, {{"self", "o próprio objeto"}, {"other", "o outro objeto"}, {"player", "o jogador"}}, def);
}
Json pOp() {
    return pChoice("op", "Comparação", {{"==", "="}, {"!=", "≠"}, {"<", "<"}, {"<=", "≤"}, {">", ">"}, {">=", "≥"}}, ">=");
}

Json entry(const char* type, const char* label, const char* status, const char* help,
           std::initializer_list<Json> params) {
    Json e = Json::object();
    e["type"] = type; e["label"] = label; e["status"] = status; e["help"] = help;
    Json ps = Json::array();
    for (auto& p : params) ps.push(p);
    e["params"] = ps;
    return e;
}

Json buildCatalog() {
    Json c = Json::object();

    // ------------------------------------------------------------ comportamentos
    Json& b = c["behaviors"] = Json::array();
    b.push(entry("platformer", "Personagem de plataforma", "pronto",
                 "Anda, pula e cai com gravidade. Usa os botões 'esquerda', 'direita' e 'pular'.",
                 {pNum("speed", "Velocidade máxima", 160, 10, 1000, 10),
                  pNum("accel", "Aceleração", 1400, 50, 10000, 50),
                  pNum("decel", "Desaceleração", 1800, 50, 10000, 50),
                  pNum("gravity", "Gravidade", 1100, 0, 5000, 50),
                  pNum("jumpSpeed", "Força do pulo", 480, 0, 3000, 10),
                  pNum("maxFall", "Velocidade máxima de queda", 700, 50, 3000, 10),
                  pNum("airControl", "Controle no ar (0 a 1)", 0.8, 0, 1, 0.05),
                  pNum("coyote", "Tolerância de pulo após sair da borda (s)", 0.08, 0, 0.5, 0.01),
                  pBool("controlled", "Controlado pelos botões touch", true)}));
    b.push(entry("topdown", "Movimento visto de cima (8 direções)", "pronto",
                 "Anda em 8 direções sem gravidade (RPG / 2.5D). Usa esquerda, direita, cima e baixo.",
                 {pNum("speed", "Velocidade máxima", 120, 10, 1000, 10),
                  pNum("accel", "Aceleração", 1000, 50, 10000, 50),
                  pBool("controlled", "Controlado pelos botões touch", true)}));
    b.push(entry("enemyAI", "Inimigo: patrulhar / perseguir", "pronto",
                 "Patrulha de um lado ao outro e/ou persegue o alvo quando ele chega perto. "
                 "Causa dano ao encostar. Com 'Ataque corpo a corpo' também ataca quando está no alcance.",
                 {pChoice("mode", "Modo", {{"patrol", "Patrulhar"}, {"chase", "Perseguir"},
                                           {"patrolChase", "Patrulhar e perseguir"}, {"idle", "Parado"}},
                          "patrolChase"),
                  pNum("speed", "Velocidade de patrulha", 60, 0, 1000, 5),
                  pNum("chaseSpeed", "Velocidade de perseguição", 100, 0, 1000, 5),
                  pNum("chaseRange", "Distância para começar a perseguir", 160, 0, 2000, 10),
                  pNum("gravity", "Gravidade (0 = voa / visto de cima)", 1100, 0, 5000, 50),
                  pBool("turnAtLedges", "Virar na beira de plataformas", true),
                  pRef("targetType", "Alvo (vazio = jogador)", "type"),
                  pNum("contactDamage", "Dano ao encostar", 1, 0, 100, 1),
                  pNum("knockback", "Empurrão ao causar dano", 220, 0, 2000, 10)}));
    b.push(entry("health", "Vida", "pronto",
                 "Pontos de vida, time e invencibilidade temporária depois de levar dano. "
                 "Dispara o gatilho 'Quando morrer'.",
                 {pNum("max", "Vida máxima", 3, 1, 1000, 1),
                  pChoice("team", "Time", {{"player", "Jogador"}, {"enemy", "Inimigo"}, {"neutral", "Neutro"}}, "player"),
                  pNum("invulnTime", "Invencibilidade após dano (s)", 0.8, 0, 10, 0.1),
                  pBool("destroyOnDeath", "Remover ao morrer", true)}));
    b.push(entry("meleeAttack", "Ataque corpo a corpo", "pronto",
                 "Golpe na direção em que o objeto olha. Jogador usa o botão 'atacar'; "
                 "inimigos atacam sozinhos quando o alvo está no alcance.",
                 {pNum("damage", "Dano", 1, 0, 1000, 1),
                  pNum("range", "Alcance", 26, 1, 500, 1),
                  pNum("duration", "Duração do golpe (s)", 0.18, 0.02, 3, 0.02),
                  pNum("cooldown", "Intervalo entre golpes (s)", 0.35, 0, 10, 0.05)}));
    b.push(entry("cameraFollow", "Câmera segue este objeto", "pronto",
                 "A câmera do jogo acompanha este objeto, sem sair dos limites da fase.",
                 {pNum("smoothing", "Suavidade (maior = mais rápido)", 8, 0.5, 60, 0.5),
                  pNum("offsetY", "Deslocamento vertical", -16, -500, 500, 2)}));
    b.push(entry("solid", "Sólido (parede / bloco)", "pronto",
                 "Outros objetos com movimento colidem com este objeto como se fosse um tile sólido.", {}));
    b.push(entry("projectile", "Projétil / tiro", "planejado", "Ainda não implementado.", {}));
    b.push(entry("movingPlatform", "Plataforma móvel", "planejado", "Ainda não implementado.", {}));
    b.push(entry("pathfinding", "Busca de caminho (A*)", "planejado", "Ainda não implementado.", {}));
    b.push(entry("ladder", "Escada / escalar", "planejado", "Ainda não implementado.", {}));
    b.push(entry("dialog", "Diálogo com NPC", "planejado", "Ainda não implementado.", {}));

    // ------------------------------------------------------------ gatilhos
    Json& t = c["triggers"] = Json::array();
    t.push(entry("start", "Quando a fase começar", "pronto", "", {}));
    t.push(entry("everyFrame", "A todo momento", "pronto", "Executa em todo quadro (use com condições).", {}));
    t.push(entry("collision", "Quando A tocar em B", "pronto",
                 "Dispara uma vez no início do contato. 'O próprio' = A, 'o outro' = B.",
                 {pRef("a", "Objeto A", "type"), pRef("b", "Objeto B", "type")}));
    t.push(entry("button", "Quando apertar o botão", "pronto", "", {pRef("input", "Botão", "input", "action1")}));
    t.push(entry("timer", "A cada X segundos", "pronto", "", {pNum("seconds", "Segundos", 1, 0.05, 3600, 0.5)}));
    t.push(entry("death", "Quando um objeto morrer", "pronto", "'O próprio' = quem morreu.",
                 {pRef("object", "Tipo de objeto", "type")}));
    t.push(entry("animationEnd", "Quando a animação terminar", "planejado", "Ainda não implementado.", {}));
    t.push(entry("enterArea", "Quando entrar numa área", "planejado", "Ainda não implementado.", {}));

    // ------------------------------------------------------------ condições
    Json& k = c["conditions"] = Json::array();
    k.push(entry("globalVar", "Variável global", "pronto", "",
                 {pText("name", "Variável", "pontos"), pOp(), pNum("value", "Valor", 0, -1e9, 1e9, 1)}));
    k.push(entry("item", "Quantidade de item no inventário", "pronto", "",
                 {pRef("item", "Item", "item"), pOp(), pNum("value", "Quantidade", 1, -1e9, 1e9, 1)}));
    k.push(entry("selfVar", "Variável do objeto", "pronto", "",
                 {pTarget(), pText("name", "Variável", "contador"), pOp(), pNum("value", "Valor", 0, -1e9, 1e9, 1)}));
    k.push(entry("count", "Quantidade de objetos na fase", "pronto", "",
                 {pRef("object", "Tipo de objeto", "type"), pOp(), pNum("value", "Quantidade", 0, 0, 1e6, 1)}));
    k.push(entry("health", "Vida do objeto", "pronto", "",
                 {pTarget(), pOp(), pNum("value", "Vida", 1, 0, 1e6, 1)}));
    k.push(entry("onGround", "Objeto está no chão", "pronto", "", {pTarget()}));
    k.push(entry("buttonHeld", "Botão está pressionado", "pronto", "", {pRef("input", "Botão", "input", "action1")}));
    k.push(entry("questState", "Estado da missão", "pronto", "",
                 {pRef("quest", "Missão", "quest"),
                  pChoice("state", "Estado", {{"inactive", "Não iniciada"}, {"active", "Em andamento"}, {"done", "Concluída"}}, "active")}));
    k.push(entry("equipped", "Item está equipado", "pronto", "", {pRef("item", "Item", "item")}));
    k.push(entry("chance", "Chance (%)", "pronto", "", {pNum("percent", "Porcentagem", 50, 0, 100, 5)}));
    k.push(entry("lineOfSight", "Tem linha de visão", "planejado", "Ainda não implementado.", {}));

    // ------------------------------------------------------------ ações
    Json& a = c["actions"] = Json::array();
    a.push(entry("addItem", "Adicionar item ao inventário", "pronto", "",
                 {pRef("item", "Item", "item"), pNum("amount", "Quantidade", 1, -1e6, 1e6, 1)}));
    a.push(entry("removeItem", "Remover item do inventário", "pronto", "",
                 {pRef("item", "Item", "item"), pNum("amount", "Quantidade", 1, 0, 1e6, 1)}));
    a.push(entry("equip", "Equipar item (se tiver no inventário)", "pronto",
                 "Usa o 'encaixe' e os bônus definidos em Itens.", {pRef("item", "Item", "item")}));
    a.push(entry("destroy", "Remover objeto", "pronto", "", {pTarget()}));
    a.push(entry("damage", "Causar dano", "pronto", "", {pTarget(), pNum("amount", "Dano", 1, 0, 1e6, 1)}));
    a.push(entry("heal", "Curar", "pronto", "", {pTarget(), pNum("amount", "Vida", 1, 0, 1e6, 1)}));
    a.push(entry("setGlobal", "Definir variável global", "pronto", "",
                 {pText("name", "Variável", "pontos"), pNum("value", "Valor", 0, -1e9, 1e9, 1)}));
    a.push(entry("addGlobal", "Somar na variável global", "pronto", "",
                 {pText("name", "Variável", "pontos"), pNum("amount", "Quantidade", 1, -1e9, 1e9, 1)}));
    a.push(entry("setSelfVar", "Definir variável do objeto", "pronto", "",
                 {pTarget(), pText("name", "Variável", "contador"), pNum("value", "Valor", 0, -1e9, 1e9, 1)}));
    a.push(entry("addSelfVar", "Somar na variável do objeto", "pronto", "",
                 {pTarget(), pText("name", "Variável", "contador"), pNum("amount", "Quantidade", 1, -1e9, 1e9, 1)}));
    a.push(entry("setVelocity", "Impulsionar (definir velocidade)", "pronto", "Ex.: trampolim.",
                 {pTarget(), pNum("vx", "Velocidade X", 0, -5000, 5000, 10), pNum("vy", "Velocidade Y", -500, -5000, 5000, 10)}));
    a.push(entry("spawn", "Criar objeto", "pronto", "Cria um objeto na posição do alvo.",
                 {pRef("object", "Tipo de objeto", "type"), pTarget("at", "Posição de"),
                  pNum("dx", "Deslocamento X", 0, -5000, 5000, 4), pNum("dy", "Deslocamento Y", 0, -5000, 5000, 4)}));
    a.push(entry("goToScene", "Ir para a fase", "pronto", "", {pRef("scene", "Fase", "scene")}));
    a.push(entry("restartScene", "Reiniciar a fase", "pronto", "Inventário e variáveis globais são mantidos.", {}));
    a.push(entry("playSound", "Tocar som", "pronto", "", {pRef("sound", "Som", "sound")}));
    a.push(entry("message", "Mostrar mensagem na tela", "pronto", "",
                 {pText("text", "Texto", "Olá!"), pNum("seconds", "Duração (s)", 2, 0.2, 60, 0.5)}));
    a.push(entry("startQuest", "Iniciar missão", "pronto", "", {pRef("quest", "Missão", "quest")}));
    a.push(entry("completeQuest", "Concluir missão", "pronto", "", {pRef("quest", "Missão", "quest")}));
    a.push(entry("setAnimation", "Trocar animação manualmente", "planejado", "Ainda não implementado.", {}));
    a.push(entry("cameraShake", "Tremer a câmera", "planejado", "Ainda não implementado.", {}));
    a.push(entry("saveGame", "Salvar progresso do jogador", "planejado", "Ainda não implementado.", {}));
    a.push(entry("showDialog", "Mostrar diálogo com escolhas", "planejado", "Ainda não implementado.", {}));

    // ------------------------------------------------------------ botões / ações de entrada
    Json& in = c["inputs"] = Json::array();
    const char* inputs[][2] = {{"left", "Esquerda"}, {"right", "Direita"}, {"up", "Cima"}, {"down", "Baixo"},
                               {"jump", "Pular"}, {"attack", "Atacar"}, {"action1", "Ação 1"}, {"action2", "Ação 2"}};
    for (auto& i : inputs) {
        Json e = Json::object();
        e["value"] = i[0]; e["label"] = i[1];
        in.push(e);
    }

    // Estados de animação reconhecidos pelos comportamentos.
    Json& st = c["animStates"] = Json::array();
    const char* states[][2] = {{"idle", "Parado"}, {"walk", "Andando"}, {"jump", "Pulando (subindo)"},
                               {"fall", "Caindo"}, {"attack", "Atacando"}, {"hurt", "Levando dano"}};
    for (auto& s : states) {
        Json e = Json::object();
        e["value"] = s[0]; e["label"] = s[1];
        st.push(e);
    }
    return c;
}

} // namespace

const Json& catalog() {
    static const Json c = buildCatalog();
    return c;
}

const Json* catalogEntry(const char* group, const std::string& type) {
    const Json& list = catalog().get(group);
    for (auto& e : list.items())
        if (e.getStr("type") == type) return &e;
    return nullptr;
}

void applyCatalogDefaults(const char* group, Json& block) {
    const Json* e = catalogEntry(group, block.getStr("type"));
    if (!e) return;
    for (auto& p : e->get("params").items()) {
        const std::string& n = p.getStr("name");
        if (!block.has(n)) block[n] = p.get("default");
    }
}

} // namespace mg
