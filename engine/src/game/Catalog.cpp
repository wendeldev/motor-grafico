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
                  pBool("controlled", "Controlado pelos botões touch", true),
                  pNum("stepUp", "Subir degrau andando (px; rampas em escadinha)", 0, 0, 64, 2)}));
    b.push(entry("topdown", "Movimento visto de cima (8 direções)", "pronto",
                 "Anda em 8 direções sem gravidade (RPG / 2.5D). Usa esquerda, direita, cima e baixo.",
                 {pNum("speed", "Velocidade máxima", 120, 10, 1000, 10),
                  pNum("accel", "Aceleração", 1000, 50, 10000, 50),
                  pBool("controlled", "Controlado pelos botões touch", true),
                  pNum("jumpSpeed", "Força do pulo (só fases 3D; 0 = não pula)", 330, 0, 3000, 10),
                  pNum("gravity3d", "Gravidade (só fases 3D)", 900, 50, 5000, 50),
                  pNum("runSpeed", "Correr: velocidade x (1 = não corre)", 1, 1, 4, 0.1),
                  pRef("runInput", "Botão de correr (segurar)", "input", "action2")}));
    b.push(entry("enemyAI", "Inimigo: patrulhar / perseguir", "pronto",
                 "Patrulha de um lado ao outro e/ou persegue o alvo quando ele chega perto. "
                 "Causa dano ao encostar. Com 'Ataque corpo a corpo' também ataca quando está no alcance.",
                 {pChoice("mode", "Modo", {{"patrol", "Patrulhar"}, {"chase", "Perseguir"},
                                           {"patrolChase", "Patrulhar e perseguir"}, {"idle", "Parado"},
                                           {"states", "Máquina de estados (editar estados)"}},
                          "patrolChase"),
                  pNum("speed", "Velocidade de patrulha", 60, 0, 1000, 5),
                  pNum("chaseSpeed", "Velocidade de perseguição", 100, 0, 1000, 5),
                  pNum("chaseRange", "Distância para começar a perseguir", 160, 0, 2000, 10),
                  pNum("gravity", "Gravidade (0 = voa / visto de cima)", 1100, 0, 5000, 50),
                  pBool("turnAtLedges", "Virar na beira de plataformas", true),
                  pRef("targetType", "Alvo (vazio = jogador)", "type"),
                  pNum("contactDamage", "Dano ao encostar", 1, 0, 100, 1),
                  pNum("knockback", "Empurrão ao causar dano", 220, 0, 2000, 10),
                  pBool("pathfinding", "Desviar de paredes (busca de caminho; só sem gravidade)", false),
                  pBool("needSight", "Só persegue se enxergar o alvo (paredes tapam a vista)", false)}));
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
                  pNum("cooldown", "Intervalo entre golpes (s)", 0.35, 0, 10, 0.05),
                  pNum("combo", "Golpes no combo (1 a 3)", 1, 1, 3, 1),
                  pNum("comboWindow", "Tempo para emendar o próximo golpe (s)", 0.6, 0.05, 3, 0.05),
                  pNum("finisherMul", "Força do último golpe do combo", 1.6, 0, 10, 0.1)}));
    b.push(entry("rpgEnemy", "Atributos de RPG (inimigo)", "pronto",
                 "Com o RPG ligado (Configurações do RPG): vida, ataque, defesa, EXP e ouro no nível 1. A fase define o "
                 "nível dos monstros e eles ficam mais fortes a cada nível. Substitui a vida do comportamento Vida.",
                 {pNum("hp", "Vida (nível 1)", 30, 1, 1e6, 5), pNum("atk", "Ataque", 6, 0, 1e5, 1),
                  pNum("def", "Defesa", 1, 0, 1e5, 1), pNum("exp", "EXP", 8, 0, 1e6, 1), pNum("gold", "Ouro", 4, 0, 1e6, 1),
                  pBool("boss", "Chefe (barra de vida no alto da tela)", false),
                  pBool("enrage", "Fúria abaixo de 50% de vida (mais rápido)", false),
                  pNum("loot", "Chance de saque (× a do RPG; 0 = nunca)", 1, 0, 100, 0.5)}));
    b.push(entry("hordeSpawner", "Gerador de hordas (bullet heaven)", "pronto",
                 "Ponha um objeto com este comportamento na fase (pode ser invisível): inimigos nascem em volta do jogador, "
                 "fora da tela, cada vez mais rápido. O 2º e o 3º tipo entram depois de alguns segundos; um elite de tempos em "
                 "tempos. A variável \"tempo\" conta os segundos de horda e \"abates\" os inimigos derrotados.",
                 {pRef("type1", "Inimigo 1", "type"), pRef("type2", "Inimigo 2", "type"), pNum("after2", "Inimigo 2 entra depois de (s)", 60, 0, 3600, 5),
                  pRef("type3", "Inimigo 3", "type"), pNum("after3", "Inimigo 3 entra depois de (s)", 150, 0, 3600, 5),
                  pNum("rateStart", "Inimigos por segundo no começo", 0.6, 0, 50, 0.1),
                  pNum("rateEnd", "Inimigos por segundo no máximo", 4, 0, 50, 0.1),
                  pNum("rampSeconds", "Segundos até o máximo", 300, 1, 3600, 10),
                  pNum("maxAlive", "Máximo de inimigos vivos", 120, 1, 1000, 10),
                  pNum("minDistance", "Distância mínima do jogador (tiles)", 9, 1, 100, 1),
                  pNum("maxDistance", "Distância máxima do jogador (tiles)", 13, 1, 100, 1),
                  pRef("eliteType", "Elite (mais forte)", "type"), pNum("eliteEvery", "Um elite a cada (s; 0 = nunca)", 60, 0, 3600, 5),
                  pText("stopVariable", "Para quando esta variável for maior que 0", ""),
                  pNum("growthPerMinute", "Vida e ataque a mais por minuto (fração)", 0.3, 0, 10, 0.05)}));
    b.push(entry("expGem", "Gema de EXP", "pronto",
                 "Escolha este tipo em RPG → \"Inimigos soltam gema\": cada inimigo derrotado solta uma gema com a EXP dele. "
                 "O jogador puxa as gemas por perto (ímã) e ganha a EXP ao encostar.",
                 {pNum("value", "EXP (se a gema for colocada à mão)", 1, 0, 1e6, 1),
                  pNum("magnet", "Ímã: distância que puxa (tiles)", 3, 0, 50, 0.5),
                  pNum("speed", "Velocidade ao ser puxada", 260, 10, 3000, 10)}));
    b.push(entry("enemyAbility", "Habilidade de inimigo (chefe)", "pronto",
                 "Golpe especial com aviso antes (círculo vermelho): pancada em volta, investida, rajada de tiros ou "
                 "invocar ajudantes. Adicione várias ao mesmo inimigo. Usa o ataque do inimigo (RPG) ou o dano ao encostar.",
                 {pChoice("kind", "Tipo", {{"slam", "Pancada no chão (área em volta)"}, {"charge", "Investida"},
                                           {"shoot", "Rajada de tiros"}, {"summon", "Invocar ajudantes"}}, "slam"),
                  pNum("cooldown", "Recarga (s)", 6, 0.2, 120, 0.5), pNum("windup", "Aviso antes (s)", 0.8, 0, 5, 0.1),
                  pNum("damageMul", "Força (× ataque)", 1.5, 0, 50, 0.1), pNum("radius", "Raio (px)", 80, 4, 1000, 4),
                  pNum("speed", "Velocidade (investida / tiros)", 400, 20, 3000, 20),
                  pNum("range", "Alcance (px)", 300, 20, 3000, 20), pNum("count", "Quantidade (tiros / ajudantes)", 3, 1, 30, 1),
                  pNum("spread", "Abertura dos tiros (rad)", 0.3, 0, 3, 0.05), pRef("summon", "Ajudante (invocar)", "type"),
                  pRef("fx", "Animação do golpe", "anim"), pNum("fxScale", "Tamanho da animação", 1, 0.1, 10, 0.1)}));
    b.push(entry("cameraFollow", "Câmera segue este objeto", "pronto",
                 "A câmera do jogo acompanha este objeto, sem sair dos limites da fase.",
                 {pNum("smoothing", "Suavidade (maior = mais rápido)", 8, 0.5, 60, 0.5),
                  pNum("offsetY", "Deslocamento vertical", -16, -500, 500, 2)}));
    b.push(entry("solid", "Sólido (parede / bloco)", "pronto",
                 "Outros objetos com movimento colidem com este objeto como se fosse um tile sólido.", {}));
    b.push(entry("projectile", "Projétil (tiro, flecha, bola de fogo)", "pronto",
                 "Voa na direção em que foi lançado e causa dano a quem tem Vida e é de outro time. "
                 "Use com 'Atirar projéteis' em outro objeto, ou com a ação 'Criar objeto'.",
                 {pNum("speed", "Velocidade", 320, 0, 3000, 10),
                  pNum("gravity", "Gravidade (0 = reto)", 0, 0, 5000, 50),
                  pNum("lifetime", "Duração (s)", 2, 0.05, 30, 0.1),
                  pNum("damage", "Dano", 1, 0, 1000, 1),
                  pChoice("team", "Time", {{"auto", "O de quem atirou"}, {"player", "Jogador"}, {"enemy", "Inimigo"},
                                           {"neutral", "Neutro"}}, "auto"),
                  pBool("destroyOnHit", "Some ao acertar", true),
                  pBool("destroyOnWall", "Some ao bater em parede", true)}));
    b.push(entry("shooter", "Atirar projéteis", "pronto",
                 "Jogador: atira ao apertar o botão escolhido. Inimigo: atira sozinho quando o alvo está no alcance. "
                 "Arma com munição: pente > 0 (recarrega sozinha quando acaba, ou no botão de recarregar). "
                 "Várias armas: adicione este comportamento mais de uma vez (cada uma com seu nome); "
                 "o botão de trocar passa para a próxima arma que o jogador tem.",
                 {pText("weapon", "Nome da arma", ""),
                  pRef("projectile", "Objeto projétil", "type"),
                  pRef("input", "Botão (jogador)", "input", "action1"),
                  pNum("cooldown", "Intervalo entre tiros (s)", 0.5, 0.05, 30, 0.05),
                  pBool("automatic", "Automática (atira segurando o botão)", false),
                  pNum("magazine", "Balas no pente (0 = sem fim)", 0, 0, 999, 1),
                  pNum("reserve", "Balas de reserva (-1 = sem fim)", -1, -1, 9999, 1),
                  pNum("reloadTime", "Tempo de recarga (s)", 1.2, 0, 10, 0.1),
                  pRef("reloadInput", "Botão de recarregar", "input", "action1"),
                  pRef("switchInput", "Botão de trocar de arma", "input", "skill6"),
                  pBool("owned", "Começa com esta arma", true),
                  pNum("offsetY", "Altura do tiro (acima dos pés)", 14, -500, 500, 2),
                  pNum("range", "Alcance para inimigo atirar", 240, 0, 5000, 10)}));
    b.push(entry("movingPlatform", "Plataforma móvel", "pronto",
                 "Vai e volta entre a posição no mapa e o deslocamento indicado, carregando quem está em cima. "
                 "Sólida só por cima (dá para subir por baixo).",
                 {pNum("dx", "Deslocamento X", 96, -10000, 10000, 16),
                  pNum("dy", "Deslocamento Y", 0, -10000, 10000, 16),
                  pNum("speed", "Velocidade", 50, 1, 2000, 5)}));
    b.push(entry("physics", "Corpo físico", "pronto",
                 "Física de verdade: cai, rola, tomba, quica e empilha. O herói empurra e sobe; caixas pesadas são mais "
                 "difíceis de empurrar. Juntas (dobradiça, corda, mola) ficam no painel do objeto colocado (2D). "
                 "Em fases 3D: física simples (cai, quica, rola, bate nas paredes e é empurrado; sem juntas).",
                 {pChoice("shape", "Forma", {{"box", "Caixa"}, {"circle", "Bola"}}, "box"),
                  pNum("density", "Peso", 1, 0.05, 100, 0.25),
                  pNum("friction", "Atrito (escorrega menos)", 0.5, 0, 2, 0.1),
                  pNum("bounce", "Quique", 0.1, 0, 1, 0.1),
                  pNum("gravity", "Gravidade (1 = normal, 0 = flutua)", 1, -5, 5, 0.25),
                  pNum("damping", "Resistência do ar", 0.1, 0, 20, 0.1),
                  pBool("fixedRotation", "Não girar", false)}));
    b.push(entry("light", "Luz", "pronto",
                 "Ilumina em volta do objeto (tocha, lâmpada, cristal). Fases 3D: até 64 luzes, com sombras (as 4 mais "
                 "perto da câmera). Fases 2D e isométricas: aparece quando a fase tem \"Luzes 2D (escuridão)\" ligada.",
                 {pChoice("color", "Cor", {{"#ffc070", "Tocha (laranja)"}, {"#fff4d6", "Lâmpada (branca)"},
                                           {"#80b0ff", "Azul"}, {"#90ff90", "Verde"}, {"#ff6060", "Vermelha"},
                                           {"#d090ff", "Roxa"}}, "#ffc070"),
                  pNum("radius", "Alcance (tiles)", 5, 0.5, 50, 0.5),
                  pNum("intensity", "Intensidade", 1.2, 0, 5, 0.1),
                  pBool("flicker", "Tremeluzir (fogo)", false),
                  pBool("shadows", "Projeta sombras", true)}));
    b.push(entry("followPath", "Seguir caminho", "pronto",
                 "Anda pelos pontos de um caminho desenhado no editor (ferramenta Caminho). Plataforma móvel leva quem "
                 "está em cima; inimigo com patrulha usa o caminho em vez de ir e voltar (e volta a ele depois de perseguir).",
                 {pRef("path", "Caminho", "path"), pNum("speed", "Velocidade", 60, 1, 2000, 5),
                  pChoice("mode", "Ao chegar no fim", {{"loop", "Dar a volta (volta ao primeiro)"}, {"pingpong", "Ir e voltar"},
                                                       {"once", "Parar"}}, "loop"),
                  pNum("wait", "Espera em cada ponto (s)", 0, 0, 60, 0.25)}));
    b.push(entry("particles", "Partículas", "pronto",
                 "Fogo, fumaça, poeira, faíscas, chuva ou neve saindo do objeto. Chuva e neve cobrem a tela inteira "
                 "(ponha num objeto qualquer da fase). Poeira 'ao pular'/'ao aterrissar' fica ótima no personagem.",
                 {pChoice("preset", "Tipo", {{"fire", "Fogo"}, {"smoke", "Fumaça"}, {"dust", "Poeira"}, {"sparks", "Faíscas"},
                                             {"rain", "Chuva"}, {"snow", "Neve"}, {"custom", "Personalizado"}}, "fire"),
                  pChoice("mode", "Quando", {{"continuous", "Sempre"}, {"onJump", "Ao pular"}, {"onLand", "Ao aterrissar"},
                                             {"onWalk", "Ao andar"}}, "continuous"),
                  pNum("amount", "Quantidade (×)", 1, 0, 10, 0.25),
                  pNum("size", "Tamanho (×)", 1, 0.1, 10, 0.25),
                  pText("color", "Cor (#rrggbb; vazio = do tipo)", ""),
                  pText("colorEnd", "Personalizado: cor final", "#ffffff"),
                  pNum("alpha", "Personalizado: opacidade inicial", 1, 0, 1, 0.1),
                  pNum("alphaEnd", "Personalizado: opacidade final", 0, 0, 1, 0.1),
                  pNum("rate", "Personalizado: por segundo", 20, 0, 1000, 5),
                  pNum("speed", "Personalizado: velocidade", 40, 0, 2000, 5),
                  pNum("spread", "Personalizado: abertura (graus)", 30, 0, 180, 5),
                  pNum("lifetime", "Personalizado: duração (s)", 1, 0.05, 30, 0.1),
                  pNum("gravity", "Personalizado: gravidade (negativo sobe)", 0, -2000, 2000, 10),
                  pNum("sizeStart", "Personalizado: tamanho inicial", 6, 0, 200, 1),
                  pNum("sizeEnd", "Personalizado: tamanho final", 2, 0, 200, 1),
                  pBool("glow", "Personalizado: brilho (soma luz)", false),
                  pBool("collide", "Quicar no chão e nas paredes", false), pNum("bounce", "Quique (0 a 1)", 0.4, 0, 1, 0.1),
                  pNum("attract", "Atração para o jogador (0 = não)", 0, 0, 10, 0.5),
                  pChoice("onDeath", "Ao sumir, soltar", {{"", "nada"}, {"smoke", "fumaça"}, {"sparks", "faíscas"}, {"dust", "poeira"},
                                                          {"fire", "fogo"}}, ""),
                  pBool("trail", "Rastro (risco na direção do movimento)", false)}));
    b.push(entry("ladder", "Escada (área para subir)", "pronto",
                 "O personagem de plataforma que tocar nesta área sobe e desce com Cima/Baixo; Pular sai da escada.",
                 {pNum("climbSpeed", "Velocidade para subir", 100, 10, 2000, 10)}));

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
    t.push(entry("enterArea", "Quando o jogador entrar numa área", "pronto",
                 "A área é um objeto (pode ser invisível). 'O próprio' = jogador, 'o outro' = a área.",
                 {pRef("area", "Objeto da área", "type")}));
    t.push(entry("exitArea", "Quando o jogador sair de uma área", "pronto",
                 "Quando para de tocar no objeto da área (pode ser um grupo). 'O próprio' = jogador, 'o outro' = a área.",
                 {pRef("area", "Objeto da área", "type")}));
    t.push(entry("inArea", "Enquanto o jogador estiver numa área", "pronto",
                 "Roda a cada passo do jogo (60 vezes por segundo) enquanto o jogador toca na área. Ex.: água que tira vida.",
                 {pRef("area", "Objeto da área", "type")}));
    t.push(entry("signal", "Quando receber um sinal", "pronto",
                 "Sinal enviado pela ação \"Enviar sinal\" (ex.: a alavanca envia \"abrir\", a porta recebe). "
                 "'O outro' = quem enviou.",
                 {pText("signal", "Nome do sinal", "abrir")}));
    t.push(entry("animationEnd", "Quando uma animação terminar", "pronto",
                 "Só para animações sem repetição (loop desligado). 'O próprio' = o objeto.",
                 {pRef("object", "Tipo de objeto", "type"),
                  pChoice("state", "Estado", {{"", "Qualquer"}, {"idle", "Parado"}, {"walk", "Andando"}, {"jump", "Pulando"},
                                              {"fall", "Caindo"}, {"attack", "Atacando"}, {"hurt", "Levando dano"},
                                              {"climb", "Subindo escada"}}, "")}));
    t.push(entry("levelUp", "Quando subir de nível", "pronto", "RPG: o próprio = jogador.", {}));
    t.push(entry("questDone", "Quando concluir missão", "pronto", "Vazio = qualquer missão.",
                 {pRef("quest", "Missão", "quest")}));
    t.push(entry("stateEnter", "Quando o inimigo entrar no estado", "pronto",
                 "Máquina de estados do inimigo: o próprio objeto é o \"próprio\". Estado vazio = qualquer um.",
                 {pRef("object", "Objeto (vazio = qualquer)", "type"), pText("state", "Estado (nome)", "")}));
    t.push(entry("useItem", "Quando usar item", "pronto",
                 "Dispara quando o jogador usa o item no inventário (menu de pausa). O item precisa estar marcado "
                 "como 'pode ser usado'. Vazio = qualquer item. 'O próprio' = jogador.",
                 {pRef("item", "Item", "item")}));
    t.push(entry("dialogChoice", "Quando escolher no diálogo", "pronto",
                 "Dispara quando o jogador toca numa escolha do diálogo. Escolha 0 = qualquer uma.",
                 {pRef("dialog", "Diálogo", "dialog"), pNum("choice", "Número da escolha (0 = qualquer)", 1, 0, 10, 1)}));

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
    k.push(entry("ammo", "Munição da arma", "pronto", "Balas no pente, na reserva ou no total (sem fim conta como 9999).",
                 {pTarget("target", "Objeto", "player"), pText("weapon", "Arma (vazio = a da mão)", ""),
                  pChoice("what", "Contar", {{"total", "pente + reserva"}, {"mag", "pente"}, {"reserve", "reserva"}}, "total"),
                  pOp(), pNum("value", "Balas", 1, 0, 1e6, 1)}));
    k.push(entry("inGroup", "Objeto é do grupo", "pronto", "Ex.: o outro objeto é do grupo \"inimigos\".",
                 {pTarget("target", "Objeto", "other"), pText("group", "Grupo", "inimigos")}));
    k.push(entry("raycast", "Raio de visão / sensor", "pronto",
                 "Um raio invisível sai do objeto. Ex.: \"chão à frente\" + parede = não cair da beirada; \"para o jogador\" + "
                 "jogador = enxerga o jogador sem parede no meio.",
                 {pTarget(), pChoice("direction", "Direção", {{"front", "para a frente"}, {"frontDown", "chão à frente (para baixo)"},
                                                             {"up", "para cima"}, {"down", "para baixo"}, {"player", "para o jogador"}}, "front"),
                  pNum("distance", "Distância (tiles)", 3, 0.25, 100, 0.25),
                  pChoice("what", "Acerta", {{"wall", "parede / chão"}, {"player", "o jogador"}, {"object", "qualquer objeto"}}, "wall")}));
    k.push(entry("onGround", "Objeto está no chão", "pronto", "", {pTarget()}));
    k.push(entry("buttonHeld", "Botão está pressionado", "pronto", "", {pRef("input", "Botão", "input", "action1")}));
    k.push(entry("questState", "Estado da missão", "pronto", "",
                 {pRef("quest", "Missão", "quest"),
                  pChoice("state", "Estado", {{"inactive", "Não iniciada"}, {"active", "Em andamento"}, {"done", "Concluída"}}, "active")}));
    k.push(entry("equipped", "Item está equipado", "pronto", "", {pRef("item", "Item", "item")}));
    k.push(entry("playerLevel", "Nível do jogador (RPG)", "pronto", "", {pOp(), pNum("value", "Nível", 5, 1, 999, 1)}));
    k.push(entry("scriptCheck", "Script diz que sim (Lua)", "pronto",
                 "Chama uma função dos Scripts com (próprio, outro): verdadeiro se ela devolver true.",
                 {pText("function", "Função", "pode_abrir")}));
    k.push(entry("tweening", "Está animando (animação suave)", "pronto", "", {pTarget()}));
    k.push(entry("chance", "Chance (%)", "pronto", "", {pNum("percent", "Porcentagem", 50, 0, 100, 5)}));
    k.push(entry("touching", "Está tocando em", "pronto", "Ex.: jogador perto de um NPC.",
                 {pTarget("target", "Quem", "player"), pRef("object", "Tipo de objeto", "type")}));
    k.push(entry("hasSave", "Existe progresso salvo", "pronto", "", {}));
    k.push(entry("lineOfSight", "Tem linha de visão", "pronto",
                 "Verdadeiro se nada sólido estiver entre os dois (em 3D, só blocos mais altos que os olhos tapam). "
                 "Com um tipo escolhido: algum objeto desse tipo enxerga; ele vira 'o próprio' nas ações.",
                 {pRef("object", "Tipo de quem olha (vazio = usar 'Quem olha')", "type"),
                  pTarget("target", "Quem olha", "self"), pTarget("to", "Enxerga", "player"),
                  pNum("range", "Alcance (tiles; 0 = sem limite)", 10, 0, 500, 1),
                  pBool("front", "Só olhando para a frente", false)}));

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
    a.push(entry("addAmmo", "Dar munição", "pronto",
                 "Soma balas na reserva da arma (nome vazio = a arma na mão). Ex.: o jogador pega uma caixa de munição.",
                 {pTarget("target", "Quem recebe", "player"), pText("weapon", "Arma (vazio = a da mão)", ""),
                  pNum("amount", "Balas", 30, 0, 1e6, 1)}));
    a.push(entry("giveWeapon", "Dar arma", "pronto",
                 "O jogador passa a ter a arma (comportamento \"Atirar\" com esse nome, marcado para não começar com ela).",
                 {pTarget("target", "Quem recebe", "player"), pText("weapon", "Arma", ""),
                  pBool("select", "Já pegar na mão", true)}));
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
    auto pTrans = [&]() {
        return pChoice("transition", "Transição", {{"default", "Padrão do projeto"}, {"none", "Nenhuma (corte seco)"},
                                                   {"fade", "Escurecer"}, {"wipe", "Cortina"}, {"circle", "Círculo"}}, "default");
    };
    a.push(entry("goToScene", "Ir para a fase", "pronto", "", {pRef("scene", "Fase", "scene"), pTrans()}));
    a.push(entry("restartScene", "Reiniciar a fase", "pronto", "Inventário e variáveis globais são mantidos.", {pTrans()}));
    a.push(entry("playSound", "Tocar som", "pronto",
                 "Com 'De onde vem', o som fica mais baixo longe do jogador e sai do lado certo (esquerda/direita; em 3D, "
                 "pela câmera).",
                 {pRef("sound", "Som", "sound"), pNum("volume", "Volume (0 a 1)", 1, 0, 1, 0.1),
                  pChoice("from", "De onde vem", {{"none", "De todo lugar (normal)"}, {"self", "Do próprio objeto"},
                                                  {"other", "Do outro objeto"}, {"player", "Do jogador"}}, "none"),
                  pNum("range", "Alcance (tiles)", 12, 1, 200, 1)}));
    a.push(entry("message", "Mostrar mensagem na tela", "pronto", "",
                 {pText("text", "Texto", "Olá!"), pNum("seconds", "Duração (s)", 2, 0.2, 60, 0.5)}));
    a.push(entry("startQuest", "Iniciar missão", "pronto", "", {pRef("quest", "Missão", "quest")}));
    a.push(entry("completeQuest", "Concluir missão", "pronto", "", {pRef("quest", "Missão", "quest")}));
    a.push(entry("showDialog", "Mostrar diálogo", "pronto",
                 "Pausa o jogo e mostra as falas; as escolhas disparam 'Quando escolher no diálogo'.",
                 {pRef("dialog", "Diálogo", "dialog")}));
    a.push(entry("cameraShake", "Tremer a câmera", "pronto", "",
                 {pNum("intensity", "Intensidade (px)", 6, 0, 200, 1), pNum("seconds", "Duração (s)", 0.4, 0.05, 10, 0.05)}));
    // Animação suave: curva e repetição comuns.
    auto pEase = [&]() {
        return pChoice("ease", "Curva", {{"linear", "Constante"}, {"in", "Acelerar"}, {"out", "Frear"}, {"inOut", "Suave"},
                                         {"back", "Passar e voltar"}, {"bounce", "Quicar"}, {"elastic", "Mola"}}, "inOut");
    };
    auto pLoop = [&]() {
        return pChoice("loop", "Repetir", {{"once", "Uma vez"}, {"pingpong", "Ida e volta (sempre)"}, {"repeat", "Recomeçar (sempre)"}}, "once");
    };
    a.push(entry("tweenMove", "Animar: mover", "pronto",
                 "Move o alvo suavemente (em tiles, a partir de onde está). Ex.: porta que sobe, elevador, item flutuando.",
                 {pTarget(), pNum("dx", "Para o lado (tiles)", 0, -500, 500, 0.5), pNum("dy", "Para baixo (tiles)", -2, -500, 500, 0.5),
                  pNum("dz", "Altura (tiles, 2.5D/3D)", 0, -100, 100, 0.5), pNum("seconds", "Duração (s)", 1, 0, 60, 0.1),
                  pEase(), pLoop(), pNum("delay", "Esperar antes (s)", 0, 0, 60, 0.1)}));
    a.push(entry("tweenRotate", "Animar: girar", "pronto", "Gira o desenho (graus; positivo = horário). Não muda a colisão.",
                 {pTarget(), pNum("degrees", "Graus", 360, -3600, 3600, 15), pNum("seconds", "Duração (s)", 1, 0, 60, 0.1),
                  pEase(), pLoop(), pNum("delay", "Esperar antes (s)", 0, 0, 60, 0.1)}));
    a.push(entry("tweenScale", "Animar: tamanho", "pronto", "Aumenta ou diminui o desenho (1 = normal). Não muda a colisão.",
                 {pTarget(), pNum("size", "Tamanho final", 1.5, 0, 10, 0.1), pNum("seconds", "Duração (s)", 0.5, 0, 60, 0.1),
                  pEase(), pLoop(), pNum("delay", "Esperar antes (s)", 0, 0, 60, 0.1)}));
    a.push(entry("tweenFade", "Animar: transparência", "pronto", "0 = invisível, 1 = normal.",
                 {pTarget(), pNum("opacity", "Opacidade final", 0, 0, 1, 0.1), pNum("seconds", "Duração (s)", 0.5, 0, 60, 0.1),
                  pEase(), pLoop(), pNum("delay", "Esperar antes (s)", 0, 0, 60, 0.1)}));
    a.push(entry("copyLook", "Usar a aparência de outro tipo", "pronto",
                 "O alvo passa a ser desenhado com as animações e a imagem do tipo escolhido (ex.: trocar de classe). "
                 "Vazio = volta à própria.", {pTarget(), pRef("object", "Tipo", "type")}));
    a.push(entry("addExp", "Dar EXP (RPG)", "pronto", "Pode subir de nível.", {pNum("amount", "EXP", 50, 0, 1e9, 10)}));
    a.push(entry("setClass", "Trocar classe (RPG)", "pronto", "Ex.: escolha de classe na vila.", {pText("class", "Classe (id)", "")}));
    a.push(entry("restoreMp", "Recuperar MP (RPG)", "pronto", "", {pNum("amount", "MP", 9999, 0, 1e9, 10)}));
    a.push(entry("runScript", "Rodar script (Lua)", "pronto",
                 "Chama uma função dos Scripts com (próprio, outro). Para quem quer ir além das regras prontas.",
                 {pText("function", "Função", "minha_funcao")}));
    a.push(entry("stopTweens", "Parar animações suaves", "pronto", "O alvo fica onde está.", {pTarget()}));
    a.push(entry("destroyAll", "Remover todos de um tipo", "pronto",
                 "Remove todos os objetos de um tipo na fase (uma grade que abre, uma barreira que cai).",
                 {pRef("object", "Tipo de objeto", "type"), pBool("sparks", "Poeira ao sumir", true)}));
    a.push(entry("layerVisible", "Mostrar/esconder camada", "pronto",
                 "Mostra ou esconde uma camada da fase atual pelo nome (ex.: a água que escoa). Camada escondida não colide.",
                 {pText("layer", "Nome da camada", "Água"), pBool("visible", "Visível", false)}));
    a.push(entry("dropLoot", "Soltar saque (itens gerados)", "pronto",
                 "Solta equipamentos com raridade e atributos sorteados (como num Diablo), no lugar do objeto. Use em baús e "
                 "recompensas. Precisa do saque ligado em RPG.",
                 {pTarget("at", "Onde"), pNum("count", "Quantos itens", 1, 1, 10, 1),
                  pNum("minRarity", "Raridade mínima (0 comum, 1 mágico, 2 raro, 3 lendário)", 0, 0, 3, 1),
                  pNum("luck", "Sorte (raridade maior)", 1, 0.2, 10, 0.1), pNum("levelBonus", "Nível do item a mais", 0, -50, 50, 1)}));
    a.push(entry("slowMotion", "Câmera lenta", "pronto", "O jogo todo fica mais lento por um tempo (ex.: último golpe no chefe).",
                 {pNum("speed", "Velocidade (1 = normal)", 0.3, 0.05, 1, 0.05), pNum("seconds", "Duração (s, tempo real)", 1, 0, 30, 0.1)}));
    a.push(entry("freezeFrame", "Congelar por um instante", "pronto",
                 "Para o jogo por uma fração de segundo: dá peso aos golpes (\"hit-stop\").",
                 {pNum("seconds", "Duração (s)", 0.08, 0.01, 2, 0.01)}));
    a.push(entry("vibrate", "Vibrar o aparelho", "pronto", "Vibração curta no celular/tablet (se o aparelho tiver).",
                 {pNum("ms", "Duração (ms)", 60, 1, 2000, 10)}));
    a.push(entry("saveGame", "Salvar progresso", "pronto",
                 "Grava fase atual, inventário, variáveis globais e missões (um arquivo por jogo).",
                 {pBool("notify", "Mostrar \"Progresso salvo\"", true)}));
    a.push(entry("loadGame", "Carregar progresso", "pronto", "Volta ao último progresso salvo.", {}));
    a.push(entry("endGame", "Mostrar tela de fim", "pronto", "Pausa o jogo e mostra a tela de fim com o texto.",
                 {pText("text", "Texto", "Fim! Obrigado por jogar.")}));
    a.push(entry("cameraZoom", "Zoom da câmera", "pronto", "1 = normal, 2 = aproxima o dobro, 0,5 = afasta.",
                 {pNum("zoom", "Zoom", 1.5, 0.25, 4, 0.25), pNum("seconds", "Transição (s)", 0.5, 0, 10, 0.1)}));
    a.push(entry("showScreen", "Mostrar tela de interface", "pronto",
                 "Abre uma tela feita em Jogo → Telas de interface (menu, loja, mapa, placar). Telas que pausam param o jogo.",
                 {pRef("screen", "Tela", "uiScreen")}));
    a.push(entry("hideScreen", "Fechar tela de interface", "pronto", "Fecha a tela (nenhuma = fecha todas).",
                 {pRef("screen", "Tela", "uiScreen")}));
    a.push(entry("playVideo", "Tocar vídeo", "pronto",
                 "Toca um vídeo em tela cheia (abertura, cena, final). O jogo espera o vídeo acabar. Importe em Arte → Vídeos.",
                 {pRef("video", "Vídeo", "video"), pBool("skippable", "Pode pular", true)}));
    a.push(entry("setBusVolume", "Volume do canal de som", "pronto",
                 "Muda o volume da música, dos efeitos ou de tudo, com transição (ex.: abaixar a música num diálogo).",
                 {pChoice("bus", "Canal", {{"music", "Música"}, {"sfx", "Efeitos sonoros"}, {"master", "Tudo"}}, "music"),
                  pNum("volume", "Volume (0 a 1)", 0.4, 0, 1, 0.1), pNum("seconds", "Transição (s)", 0.5, 0, 30, 0.1)}));
    a.push(entry("changeMusic", "Trocar música (suave)", "pronto",
                 "A música atual some enquanto a nova entra (ex.: exploração → batalha). Nenhuma = silêncio.",
                 {pRef("sound", "Música", "sound"), pNum("seconds", "Tempo da troca (s)", 1.5, 0, 20, 0.5)}));
    a.push(entry("audioEffect", "Efeito de ambiente no som", "pronto",
                 "Eco de caverna, salão grande ou som abafado (debaixo d'água). Vale para a música.",
                 {pChoice("effect", "Efeito", {{"none", "Nenhum"}, {"cave", "Caverna (eco)"}, {"hall", "Salão grande"},
                                               {"muffled", "Abafado (debaixo d'água)"}}, "cave")}));
    a.push(entry("setText", "Definir texto", "pronto", "Variável de texto (ex.: nome do herói), usada como {nome} em diálogos e telas.",
                 {pText("name", "Variável", "nome"), pText("value", "Texto", "Herói")}));
    a.push(entry("setLanguage", "Trocar idioma", "pronto", "Troca o idioma dos textos (tabela em Jogo → Idiomas).",
                 {pChoice("language", "Idioma", {{"pt", "Português"}, {"en", "Inglês"}, {"es", "Espanhol"}, {"fr", "Francês"},
                                                 {"de", "Alemão"}, {"it", "Italiano"}, {"ja", "Japonês"}}, "en")}));
    a.push(entry("playTimeline", "Tocar linha do tempo", "pronto",
                 "Toca uma animação de Jogo → Linhas do tempo no objeto (mover, girar, crescer, sumir, zoom, ações no tempo certo).",
                 {pRef("timeline", "Linha do tempo", "timeline"), pTarget()}));
    a.push(entry("stopTimeline", "Parar linha do tempo", "pronto", "Para a linha do tempo (nenhuma = todas).",
                 {pRef("timeline", "Linha do tempo", "timeline")}));
    a.push(entry("leaveMark", "Deixar marca no chão", "pronto",
                 "Deixa uma marca onde o objeto está: mancha, queimado, pegada, buraco de tiro (imagem opcional). "
                 "Tempo 0 = fica para sempre (no máximo 128 marcas; as mais antigas saem).",
                 {pTarget(), pRef("image", "Imagem (vazio = mancha redonda)", "sheet"),
                  pChoice("color", "Cor", {{"#3a2a20", "Terra / queimado"}, {"#8a1010", "Vermelho"}, {"#202020", "Preto"},
                                           {"#40a0ff", "Água / azul"}, {"#60ff60", "Gosma verde"}, {"#ffffff", "Sem tom (imagem original)"}},
                          "#3a2a20"),
                  pNum("size", "Tamanho (tiles)", 1, 0.2, 10, 0.1), pNum("opacity", "Opacidade", 0.8, 0.1, 1, 0.1),
                  pNum("seconds", "Tempo (s; 0 = sempre)", 10, 0, 600, 1)}));
    a.push(entry("objectEffect", "Efeito no objeto", "pronto",
                 "Muda o desenho do objeto: piscar branco, tom vermelho, preto e branco, dissolver (sumindo em pedacinhos), "
                 "holograma ou negativo. Tempo 0 = fica até mudar de novo.",
                 {pTarget(), pChoice("effect", "Efeito", {{"flash", "Piscar branco"}, {"tint", "Tom vermelho"}, {"gray", "Preto e branco"},
                                                          {"dissolve", "Dissolver"}, {"hologram", "Holograma"}, {"invert", "Negativo"},
                                                          {"none", "Nenhum (normal)"}}, "dissolve"),
                  pNum("amount", "Intensidade (0 a 1)", 1, 0, 1, 0.1), pNum("seconds", "Tempo (s)", 1, 0, 60, 0.1)}));
    a.push(entry("emitSignal", "Enviar sinal", "pronto",
                 "Avisa as regras \"Quando receber um sinal\" com o mesmo nome (no mesmo instante).",
                 {pText("signal", "Nome do sinal", "abrir")}));
    a.push(entry("attach", "Prender um objeto no outro", "pronto",
                 "O filho passa a seguir o pai (posição, lado e altura), como um chapéu na cabeça ou uma tocha na mão. "
                 "Se o pai sumir, o filho some junto.",
                 {pTarget("child", "Filho (que vai seguir)", "other"), pTarget("parent", "Pai", "self")}));
    a.push(entry("detach", "Soltar objeto preso", "pronto", "O objeto deixa de seguir o pai.", {pTarget()}));
    a.push(entry("destroyGroup", "Remover todos do grupo", "pronto", "Ex.: remover todos os \"inimigos\" ao vencer o chefe.",
                 {pText("group", "Grupo", "inimigos")}));
    a.push(entry("physicsPush", "Empurrar / lançar (física)", "pronto",
                 "Dá um empurrão num corpo físico (tiles por segundo; Y negativo = para cima) e, se quiser, um giro. "
                 "Em 3D: Y negativo = para o alto e Z = para frente/trás no chão.",
                 {pTarget(), pNum("dx", "Empurrão X", 0, -100, 100, 1), pNum("dy", "Empurrão Y", -5, -100, 100, 1),
                  pNum("dz", "Empurrão Z (só 3D)", 0, -100, 100, 1),
                  pNum("spin", "Giro (graus/s)", 0, -3600, 3600, 30)}));
    a.push(entry("screenEffect", "Efeito de tela", "pronto",
                 "Muda um efeito de tela com transição. Ex.: preto e branco 1 quando a vida está baixa, brilho 1,5 numa "
                 "magia. Os valores normais ficam em Fases → Efeitos de tela.",
                 {pChoice("effect", "Efeito", {{"grayscale", "Preto e branco (0 a 1)"}, {"sepia", "Sépia (0 a 1)"},
                                               {"bloom", "Brilho em volta das luzes (0 a 2)"}, {"vignette", "Bordas escuras (0 a 1)"},
                                               {"brightness", "Claridade (-0,5 a 0,5)"}, {"contrast", "Contraste (1 = normal)"},
                                               {"saturation", "Cores (1 = normal, 0 = cinza)"}, {"pixelate", "Pixelado (tamanho)"},
                                               {"crt", "TV antiga (0 a 1)"}, {"aberration", "Cores separadas (0 a 1)"},
                                               {"wave", "Ondulação (0 a 1)"}}, "grayscale"),
                  pNum("value", "Valor", 1, -1, 32, 0.1), pNum("seconds", "Transição (s)", 0.5, 0, 30, 0.1)}));
    a.push(entry("screenShader", "Shader de tela", "pronto",
                 "Liga um shader de tela (Fases → Efeitos de tela → Shaders) ou desliga (nenhum).",
                 {pRef("shader", "Shader", "shader")}));
    a.push(entry("lights2d", "Luzes 2D (escuridão)", "pronto",
                 "Fases 2D e isométricas: liga a escuridão (só os objetos com o comportamento Luz iluminam) ou desliga.",
                 {pBool("enabled", "Ligado", true), pText("ambient", "Cor do escuro (#rrggbb)", "#3a3a55")}));
    a.push(entry("camera3d", "Câmera 3D", "pronto", "Só em fases 3D. Girar soma graus; altura e distância 0 = não mudar. "
                 "Modo: trocar entre a câmera de fora (órbita) e a dos olhos do jogador (primeira pessoa).",
                 {pNum("turn", "Girar (graus)", 90, -360, 360, 15), pNum("pitch", "Inclinação (graus)", 0, 0, 89, 5),
                  pNum("distance", "Distância (tiles)", 0, 0, 100, 1),
                  pChoice("mode", "Modo", {{"keep", "Não mudar"}, {"orbit", "De fora (órbita)"},
                                           {"firstPerson", "Primeira pessoa (olhos do jogador)"}}, "keep")}));
    a.push(entry("modelMorph", "Deformação do modelo 3D (expressão)", "pronto",
                 "Morph target do modelo (ex.: Sorriso, Piscar): 0 = sem, 1 = completo. Os nomes aparecem em Modelos 3D.",
                 {pTarget(), pText("morph", "Nome da deformação", "Sorriso"), pNum("weight", "Intensidade (0 a 1)", 1, 0, 1, 0.1),
                  pNum("seconds", "Transição (s)", 0.3, 0, 10, 0.05)}));
    a.push(entry("emitParticles", "Emitir partículas", "pronto", "Uma rajada saindo do alvo (ex.: faíscas ao pegar moeda).",
                 {pTarget(), pChoice("preset", "Tipo", {{"sparks", "Faíscas"}, {"dust", "Poeira"}, {"smoke", "Fumaça"},
                                                        {"fire", "Fogo"}}, "sparks"),
                  pNum("count", "Quantidade", 24, 1, 500, 1)}));
    a.push(entry("playCutscene", "Tocar cutscene", "pronto",
                 "Toca uma cutscene (painel Cutscenes): o jogador fica sem controle até ela acabar.",
                 {pRef("cutscene", "Cutscene", "cutscene")}));
    a.push(entry("setAnimation", "Trocar animação manualmente", "pronto",
                 "Toca uma animação por cima da automática (ex.: acenar, dançar) e depois volta ao normal. "
                 "Modelo 3D: nome da animação do arquivo (vazio = mesmo nome da animação de sprite).",
                 {pTarget(), pRef("animation", "Animação (sprite)", "anim"),
                  pText("modelAnim", "Animação do modelo 3D (nome)", ""),
                  pNum("seconds", "Duração (s; 0 = uma vez inteira)", 0, 0, 600, 0.1),
                  pBool("loop", "Repetir durante a duração", false)}));

    // ------------------------------------------------------------ botões / ações de entrada
    Json& in = c["inputs"] = Json::array();
    const char* inputs[][2] = {{"left", "Esquerda"}, {"right", "Direita"}, {"up", "Cima"}, {"down", "Baixo"},
                               {"jump", "Pular"}, {"attack", "Atacar"}, {"action1", "Ação 1"}, {"action2", "Ação 2"},
                               {"skill1", "Poder 1"}, {"skill2", "Poder 2"}, {"skill3", "Poder 3"}, {"skill4", "Poder 4"},
                               {"skill5", "Poder 5"}, {"skill6", "Poder 6"}};
    for (auto& i : inputs) {
        Json e = Json::object();
        e["value"] = i[0]; e["label"] = i[1];
        in.push(e);
    }

    // Estados de animação reconhecidos pelos comportamentos.
    Json& st = c["animStates"] = Json::array();
    const char* states[][2] = {{"idle", "Parado"}, {"walk", "Andando"}, {"jump", "Pulando (subindo)"},
                               {"fall", "Caindo"}, {"attack", "Atacando"}, {"hurt", "Levando dano"},
                               {"climb", "Subindo escada"}};
    for (auto& s : states) {
        Json e = Json::object();
        e["value"] = s[0]; e["label"] = s[1];
        st.push(e);
    }
    // ------------------------------------------------------------ passos de cutscene
    // (além destes, uma cutscene aceita qualquer ação do catálogo como passo)
    Json& cs = c["steps"] = Json::array();
    cs.push(entry("wait", "Esperar", "pronto", "", {pNum("seconds", "Segundos", 1, 0, 600, 0.25)}));
    cs.push(entry("csDialog", "Mostrar diálogo", "pronto", "Espera o jogador terminar o diálogo.",
                  {pRef("dialog", "Diálogo", "dialog")}));
    cs.push(entry("csText", "Texto na tela", "pronto", "Mostra o texto e espera os segundos.",
                  {pText("text", "Texto", "..."), pNum("seconds", "Segundos", 2, 0.2, 60, 0.5)}));
    cs.push(entry("csCamera", "Câmera", "pronto",
                  "Leva a câmera até um objeto (o primeiro do tipo; vazio = jogador), um ponto (tiles) ou de volta ao jogador.",
                  {pChoice("target", "Para onde", {{"object", "Um objeto"}, {"point", "Um ponto (tiles)"}, {"back", "De volta ao jogador"}},
                           "object"),
                   pRef("object", "Objeto (vazio = jogador)", "type"), pNum("x", "Ponto: x (tiles)", 0, -1000, 10000, 0.5),
                   pNum("y", "Ponto: y (tiles)", 0, -1000, 10000, 0.5), pNum("zoom", "Zoom (0 = não mudar)", 0, 0, 4, 0.25),
                   pNum("seconds", "Duração (s)", 1, 0, 60, 0.25), pBool("wait", "Esperar terminar", true)}));
    cs.push(entry("csMove", "Mover objeto", "pronto", "Desloca um objeto (o primeiro do tipo; vazio = jogador) em tiles.",
                  {pRef("object", "Objeto (vazio = jogador)", "type"), pNum("dx", "Para a direita (tiles)", 3, -1000, 1000, 0.5),
                   pNum("dy", "Para baixo (tiles)", 0, -1000, 1000, 0.5), pNum("seconds", "Duração (s)", 1, 0, 60, 0.25),
                   pBool("wait", "Esperar terminar", true)}));
    cs.push(entry("csFade", "Escurecer / clarear a tela", "pronto", "",
                  {pChoice("mode", "Efeito", {{"out", "Escurecer"}, {"in", "Clarear"}}, "out"), pText("color", "Cor", "#000000"),
                   pNum("seconds", "Duração (s)", 1, 0, 60, 0.25)}));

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
