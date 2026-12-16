// World.h - runtime de uma fase: compila o JSON do projeto em estruturas tipadas
// e executa física, comportamentos prontos e regras de eventos.
//
// O mesmo World é usado para:
//   - pré-visualização no editor (simulate = false: só monta a cena para desenhar)
//   - modo Jogar no editor e no app exportado (simulate = true)
#pragma once
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "../core/Json.h"
#include "../core/Math.h"
#include "../core/Math3D.h"
#include "../render/PostFx.h"
#include "Physics.h"

namespace mg {

enum Input { In_Left, In_Right, In_Up, In_Down, In_Jump, In_Attack, In_Action1, In_Action2,
             In_Skill1, In_Skill2, In_Skill3, In_Skill4, In_Skill5, In_Skill6, In_Count };
constexpr int kSkillSlots = 6;   // botões Poder 1..6
int inputFromName(const std::string& name);
const char* inputName(int input);

enum class AnimState { Idle, Walk, Jump, Fall, Attack, Hurt, Climb, Count };
const char* animStateName(AnimState s);

enum class Team { Player, Enemy, Neutral };

struct SheetRT {
    std::string id, file;
    int imgW = 0, imgH = 0, frameW = 32, frameH = 32, cols = 1, rows = 1;
    int frameCount() const { return cols * rows; }
    // Colisão própria de cada tile: -1 = segue a camada, 0 = nenhuma, 1 = sólido, 2 = mão única.
    std::vector<int8_t> tileCollision;
    struct TileAnim { std::vector<int> frames; float fps = 4; };
    std::map<int, TileAnim> tileAnims;
    // Quadro a desenhar para o tile v no instante t (tiles animados).
    int animatedTile(int v, float t) const;
    // Retângulo do quadro em pixels da imagem.
    Rect frameRect(int frame) const;
};

// Animação 2D por ossos: peças recortadas de uma imagem (um quadro da folha cada), presas em ossos que giram em
// volta do pino. Animações por quadros-chave (giro e deslocamento por osso), ligadas aos estados do personagem.
struct BoneRT {
    std::string name;
    int parent = -1;
    float x = 0, y = 0, rot = 0;      // posição do pino em relação ao pino do pai (px) e giro de descanso (graus)
    int frame = 0;                    // peça: quadro da folha
    float px = 0, py = 0;             // ponto da peça que fica no pino (px dentro do quadro)
    int z = 0;                        // ordem de desenho (maior = na frente)
};
struct BoneKey { float t = 0, rot = 0, x = 0, y = 0; };
struct SkelAnimRT {
    std::string id, name;
    float length = 1;
    bool loop = true;
    std::vector<std::vector<BoneKey>> tracks;   // por osso (vazio = parado)
};
struct SkeletonRT {
    std::string id;
    int sheet = -1;
    std::vector<BoneRT> bones;        // pai sempre antes do filho
    std::vector<SkelAnimRT> anims;
};
// Pose de um osso: pino no mundo (relativo aos pés do objeto, px) e giro (radianos).
struct BonePose { float x = 0, y = 0, rot = 0; };

struct AnimRT {
    std::string id;
    int sheet = -1;
    std::vector<int> frames;
    float fps = 8;
    bool loop = true;
};

struct PlatformerP { float speed, accel, decel, gravity, jumpSpeed, maxFall, airControl, coyote; bool controlled; float stepUp = 0; };
struct TopdownP { float speed, accel; bool controlled; float jumpSpeed, gravity3d;   // pulo/gravidade: só fases 3D
                  float runMult = 1; int runInput = -1; };                       // correr segurando um botão
enum class AIMode { Patrol, Chase, PatrolChase, Idle, States };
// Máquina de estados do inimigo: cada estado faz uma coisa (ficar parado, patrulhar, perseguir, fugir, vagar,
// voltar para casa, seguir o caminho) e tem setas para outros estados com uma condição.
enum class SMAct { Idle, Patrol, Chase, Flee, Wander, Home, FollowPath };
enum class SMCond { Sees, Near, Far, NotSees, Time, HpBelow, Hurt, NoTarget, AtHome, Chance, Var };
struct SMTrans { int to = -1; SMCond cond = SMCond::Time; float value = 0; std::string var; };
struct SMState {
    std::string id, name;
    SMAct act = SMAct::Idle;
    float speed = 60;
    std::vector<SMTrans> trans;
    Json onEnter;                    // ações ao entrar no estado (cópia: o JSON do comportamento é temporário)
};
struct EnemyAIP { AIMode mode; float speed, chaseSpeed, chaseRange, gravity; bool turnAtLedges; int targetType; float contactDamage, knockback; bool pathfinding; bool needSight; };
struct ProjectileP { float speed, gravity, lifetime, damage; int team; bool destroyOnHit, destroyOnWall; };  // team: -1 = do atirador
// Arma (comportamento "Atira"). Um tipo pode ter várias: o jogador troca entre as que tem.
// magazine 0 = sem pente (tiros sem fim); reserve -1 = reserva sem fim.
struct ShooterP {
    int projectileType = -1; float cooldown = 0.5f, offsetY = 14, range = 240; int input = -1;
    std::string name, projectileId;
    int magazine = 0, reserve = -1; float reloadTime = 1.2f; int reloadInput = -1, switchInput = -1; bool owned = true;
    bool automatic = false;          // atira sem parar enquanto segura o botão
};
// Munição de uma arma do jogador guardada entre fases e no progresso salvo.
struct WeaponSave { int mag = 0, reserve = 0; bool owned = false; };
struct PlatformP { float dx, dy, speed; };
// Seguir caminho: modo 0 = dar a volta (do último volta ao primeiro), 1 = ir e voltar, 2 = uma vez (para no fim).
struct FollowPathP { std::string path; float speed = 60, wait = 0; int mode = 0; };
// Animação suave (tween): uma propriedade de um objeto indo de um valor a outro em N segundos, com curva.
struct Tween {
    enum Prop { X, Y, Z, Look, Rot, Alpha, Fx };
    int uid = 0;
    Prop prop = X;
    float from = 0, to = 0, dur = 1, t = 0, delay = 0;
    int ease = 0;        // ver easeValue()
    int loop = 0;        // 0 = uma vez, 1 = repetir, 2 = ida e volta
    bool done = false;
};
// Curvas: 0 linear, 1 acelerar, 2 frear, 3 suave (acelera e freia), 4 passar e voltar, 5 quicar, 6 mola.
float easeValue(int ease, float t);
int easeFromName(const std::string& n);

struct PathRT {
    std::string id, name;
    std::vector<Vec2> points;      // por onde o objeto passa (curvo: já suavizado)
    std::vector<Vec2> ctrl;        // pontos que a pessoa colocou (o editor desenha e arrasta estes)
    bool loop = false;             // fechado: o último ponto liga no primeiro (no desenho do editor)
    bool curve = false;            // curva suave pelos pontos (Catmull-Rom)
};
struct LadderP { float climbSpeed; };
struct HealthP { float max; Team team; float invulnTime; bool destroyOnDeath; };
struct MeleeP { float damage, range, duration, cooldown; int combo = 1; float comboWindow = 0.6f, finisherMul = 1.6f; };
// RPG (opcional, project.rpg): classes, nível e EXP, atributos e fórmula de dano.
struct RpgClass {
    std::string id, name;
    float hp = 100, mp = 40, atk = 10, def = 3, crit = 0.05f;      // nível 1
    float hpLv = 11, mpLv = 4, atkLv = 1.5f, defLv = 0.5f;        // ganho por nível
    // Poderes nos botões Poder 1..4. Cada botão é uma lista: vale o último já liberado pelo nível
    // (o poder "evolui" no mesmo botão).
    std::vector<std::vector<std::string>> slots;
};
struct HordeP {
    std::string types[3];         // tipos que nascem (o 2º e o 3º entram depois de t2 e t3 segundos)
    float t2 = 60, t3 = 150;
    float rate0 = 0.6f, rate1 = 4, ramp = 300;   // inimigos por segundo: do começo até "ramp" segundos
    int maxAlive = 120;
    float minDist = 9, maxDist = 13;             // em tiles, em volta do jogador (fora da tela)
    std::string eliteType;
    float eliteEvery = 60;                       // um elite a cada N segundos (0 = nunca)
    std::string stopVar;                         // variável global: maior que 0 = a horda para (ex.: amanheceu)
    float growth = 0.3f;                         // vida e ataque dos que nascem: +fração por minuto de horda
};
struct GemP { float value = 1, magnet = 3, speed = 260; };   // magnet em tiles
// Poder (project.skills): custo, recarga, nível para liberar e efeito.
enum class SkillKind { Slash, Dash, Projectile, Area, Rain, Heal, Shield, Fury, Orbit, Aura, Chain };
struct SkillDef {
    std::string id, name, cls;
    SkillKind kind = SkillKind::Slash;
    float mp = 10, cooldown = 3, dmgMul = 1.5f, range = 60, radius = 30, speed = 300, duration = 0.4f;
    float heal = 0.3f, knock = 160, spread = 0.3f, fxScale = 1;
    int unlock = 1, count = 1, hits = 1;
    int fxAnim = -1;     // animação do efeito (sprite)
    bool pierce = false;
    // Lançado sozinho quando a recarga acaba (e há inimigo no alcance, se o poder precisa de alvo): "arma".
    bool autoCast = false;
    // Nível do poder (menu de escolhas ao subir de nível): cada nível acima do 1º soma estes bônus.
    int maxLevel = 5, lvCount = 0;
    float lvDmg = 0.25f, lvCd = 0.07f, lvArea = 0.1f;
    Color color{1, 0.75f, 0.35f, 1};   // cor do efeito em 3D
    std::string desc, icon;
    std::string soundPath;             // som ao lançar (arquivo resolvido)
};
// Passiva escolhida ao subir de nível: soma "amount" por nível no atributo "stat".
// stat: damage, cooldown, area, speed, maxHp, magnet, regen, armor, exp, count.
struct PassiveDef {
    std::string id, name, desc, stat, icon;
    float amount = 0.1f;
    int maxLevel = 5;
    Color color{0.6f, 0.8f, 1, 1};
};
// Opção do menu de subir de nível.
struct LevelChoice {
    std::string kind, id, name, desc, icon;   // kind: "skill" (aprender/evoluir), "passive" ou "heal"
    int level = 1;                             // nível que vai ter depois de escolher
    bool isNew = false;
    Color color{1, 1, 1, 1};
};
// Efeito de poder em andamento: área, corte, projétil (com animação) que acerta inimigos.
inline uint32_t g_skillFxSeed = 0;      // semente de cada efeito (faíscas e tremidos do desenho)
struct SkillFx {
    uint32_t seed = ++g_skillFxSeed;
    float x = 0, y = 0, vx = 0, vy = 0, life = 0, maxLife = 0, delay = 0;
    float radius = 20, w = 0, h = 0;     // w/h > 0: retângulo (corte); senão círculo
    float mul = 1, knock = 0, tick = 0, tickT = 0;
    int hitsLeft = 1, anim = -1;
    float scale = 1;
    bool flip = false, projectile = false, pierce = false, follow = false, damaging = true;
    bool hostile = false;                 // de um inimigo: acerta o jogador
    float atk = 0;                        // ataque de quem lançou (inimigo com RPG)
    int ownerUid = -1;                    // segue este objeto (investida do chefe)
    bool warn = false;                    // só o aviso (círculo vermelho), não machuca
    std::vector<int> hit;                 // uids já acertados neste golpe
    // Órbita (gira em volta do jogador), raio entre dois pontos (só visual) e cor do efeito em 3D.
    bool orbit = false, beam = false, ground = false;
    float orbitA = 0, orbitR = 0, orbitW = 0, x2 = 0, y2 = 0;
    Color color{1, 0.75f, 0.35f, 1};
    int kind = 0;                         // SkillKind (para o desenho)
};
struct RpgConfig {
    bool enabled = false;
    std::vector<RpgClass> classes;
    float expBase = 34, expPow = 1.27f;      // EXP para o próximo nível = base × nível^pow
    int maxLevel = 99;
    float defWeight = 0.9f, critMul = 2.f;   // dano = a² / (a + defesa × peso); crítico multiplica
    float lvPower = 0.105f, hpPow = 1.42f, atkPow = 1.32f, expPow2 = 1.15f, goldPow = 1.f;   // inimigos por nível
    std::string goldItem = "ouro";
    float mpRegen = 0.02f;                   // fração do MP máximo por segundo
    // Bullet heaven: ao subir de nível abre um menu com N opções (aprender/evoluir poder, passiva).
    bool choices = false;
    int choiceCount = 3;
    std::vector<std::string> startSkills;    // poderes que o jogador já começa sabendo
    std::vector<PassiveDef> passives;
    std::string gemType;                     // inimigo derrotado solta esta gema (com a EXP dele) em vez de dar EXP direto
    // Saque estilo Diablo: inimigos soltam equipamentos gerados (raridade e atributos sorteados).
    struct Loot {
        bool enabled = false;
        float chance = 0.03f;                // por inimigo comum (× "loot" do inimigo); chefe: sempre, e melhor
        std::string dropType;                // tipo do objeto no chão (o saque, com feixe de luz na cor da raridade)
        bool autoEquip = true;               // ao pegar, equipa se for melhor que o atual
        std::string rareSound;               // arquivo: raro/lendário caindo no chão
    } loot;
    std::string levelUpSound;                // arquivo: subir de nível
};
struct RpgEnemyP { float hp = 30, atk = 6, def = 1, exp = 8, gold = 4; bool boss = false; bool enrage = false; float loot = 1; };
// Habilidade especial de inimigo (chefes): aviso (windup) e depois o golpe. Pode haver várias no mesmo tipo.
enum class AbilityKind { Slam, Charge, Shoot, Summon };
struct AbilityP {
    AbilityKind kind = AbilityKind::Slam;
    float cooldown = 6, windup = 0.8f, dmgMul = 1.5f, radius = 80, speed = 400, spread = 0.3f, range = 300;
    int count = 3, summonType = -1, fxAnim = -1;
    float fxScale = 1;
};
struct RpgStats { float maxHp = 0, maxMp = 0, atk = 0, def = 0, crit = 0; };
struct CameraP { float smoothing, offsetY; };

// Partículas: fogo, fumaça, poeira, faíscas, chuva, neve (ou personalizadas).
// Coordenadas do mapa (x, y) e altura z acima do chão (z para cima em todas as projeções: no 2D de lado,
// z sobe na tela), como os objetos.
struct Particle {
    float x, y, z, vx, vy, vz;
    float age = 0, life = 1, size0 = 4, size1 = 4, az = 0, drag = 0, wobble = 0;
    Color c0, c1;
    bool additive = false, streak = false, weather = false, dieOnGround = false;
    int layer = -1;
    float bounce = -1, attract = 0;   // quica no chão (-1 = não colide) e atração para o jogador
    int subPreset = -1;               // ao sumir, solta uma rajada deste efeito (ParticlePreset)
};

enum class ParticlePreset { Fire, Smoke, Dust, Sparks, Rain, Snow, Custom };
enum class EmitMode { Continuous, OnJump, OnLand, OnWalk };

struct ParticleSpec {
    float rate = 20, lifeMin = 0.5f, lifeMax = 1, speedMin = 20, speedMax = 40, spread = 30;   // graus em volta de "para cima"
    float size0 = 6, size1 = 2, az = 0, drag = 0, wobble = 0, offset = 0;   // offset: altura de saída (fração da altura do objeto)
    Color c0{1, 1, 1, 1}, c1{1, 1, 1, 0};
    bool additive = false, streak = false, weather = false, horizontal = false, dieOnGround = false;
    int burst = 12;
    float bounce = -1, attract = 0;
    int subPreset = -1;
};
ParticleSpec particlePreset(ParticlePreset p);

struct TypeRT {
    std::string id, name;
    int sheet = -1, frame = 0;
    float w = 24, h = 24, scale = 1;
    int anims[(int)AnimState::Count];
    bool platformer = false, topdown = false, ai = false, health = false, melee = false, camera = false, solid = false;
    bool projectile = false, shooter = false, movingPlatform = false, ladder = false;
    std::vector<SMState> states;    // inimigo com "Máquina de estados" (o primeiro é o inicial)
    bool rpgEnemy = false;          // atributos de RPG (vida, ataque, defesa, EXP, ouro) no nível 1
    RpgEnemyP rpgE;
    int comboAnims[2] = {-1, -1};   // animações do 2º e 3º golpe do combo (anims.attack2 / attack3)
    std::string ambientPath;        // som ambiente em loop (arquivo) e alcance em tiles
    float ambientRange = 0;
    // Marca no minimapa: 0 nenhuma, 1 jogador, 2 inimigo, 3 item, 4 saída/objetivo, 5 personagem (NPC).
    int mapMark = 0;
    bool shadow = false;            // sombra projetada no chão (2.5D)
    bool invisible = false;         // não é desenhado no jogo (áreas de gatilho); no editor aparece apagado
    bool horde = false;             // gerador de hordas (bullet heaven)
    HordeP hordeP;
    bool gem = false;               // gema de EXP (atraída pelo jogador, dá EXP ao encostar)
    GemP gemP;
    // Sons automáticos do tipo (arquivos já resolvidos): ao levar dano, ao morrer, ao atacar e ao ser pego.
    std::string hurtSound, deathSound, attackSound, pickupSound;
    // Corpo físico (caixas que giram, bolas): o motor de física move o objeto (Physics.cpp).
    std::vector<std::string> groups;   // grupos do tipo (ex.: "inimigos", "coletáveis")
    bool player2 = false;           // controlado pelo jogador 2 (segundo controle) no modo de 2 jogadores
    uint32_t colLayer = 1, colMask = 0xFFFFFFFFu;   // camadas de colisão: em qual está e com quais colide
    int skeleton = -1;               // animação por ossos (índice em World::skeletons); -1 = sprite normal
    int skelAnims[16];               // animação do esqueleto por estado (-1 = a de "parado")
    float skelScale = 1;
    bool flashOnHit = true;          // pisca branco ao levar dano
    int fxDefault = 0;               // efeito fixo do tipo (ex.: fantasma holograma)
    float fxDefaultAmount = 1;
    bool animBySpeed = false;        // animação de andar acompanha a velocidade
    bool physics = false;
    struct PhysP { bool circle = false, fixedRotation = false; float density = 1, friction = 0.5f, bounce = 0.1f, gravity = 1, damping = 0.1f; } phy;
    bool light = false;             // fonte de luz em fases 3D (tocha, lâmpada)
    Color lightColor{1, 0.75f, 0.45f, 1};
    float lightRadius = 160, lightIntensity = 1;
    bool lightFlicker = false, lightShadows = true;
    struct Emitter { ParticlePreset preset = ParticlePreset::Fire; EmitMode mode = EmitMode::Continuous; ParticleSpec spec; };
    std::vector<Emitter> emitters;   // comportamentos "Partículas" (pode haver vários: poeira ao pular e ao aterrissar)
    std::vector<AbilityP> abilities; // comportamentos "Habilidade de inimigo" (chefes)
    std::vector<std::string> abSummonIds;   // tipo invocado de cada habilidade (resolvido depois)
    std::string modelPath;          // modelo 3D (fases 3D); "" = sprite em pé
    bool modelCollision = true;     // sólido com modelo em 3D: colide pela forma (pegada) do modelo, não pela caixa
    float modelScale = 1, modelYaw = 0;
    std::map<std::string, std::string> modelAnims;   // estado -> nome da animação do modelo ("" = automático)
    float modelBlend = 0.18f;       // transição entre animações do modelo (s; 0 = troca imediata)
    float wind = 0;                 // 3D: balanço ao vento (0 = parado; 1 = grama alta). O topo balança, a base fica.
    bool detail = false;            // 3D: enfeite (grama, flores): some na qualidade baixa, metade na média
    float shadowScale = 1;
    ProjectileP proj{};
    ShooterP shoot{};               // primeira arma (atalho)
    std::vector<ShooterP> weapons;  // todas as armas do tipo, na ordem dos comportamentos
    PlatformP plt{};
    bool followPath = false;
    FollowPathP fpath;
    LadderP lad{};
    PlatformerP plat{};
    TopdownP td{};
    EnemyAIP aiP{};
    HealthP hp{};
    MeleeP mel{};
    CameraP cam{};
    std::map<std::string, double> vars;
    bool isPlayer() const { return (platformer && plat.controlled) || (topdown && td.controlled); }
    float gravity() const { return platformer ? plat.gravity : ai ? aiP.gravity : projectile ? proj.gravity : 0.f; }
    bool moves() const { return platformer || topdown || ai || projectile; }
};

enum class LayerKind { Tiles, Objects, Image };

struct LayerRT {
    std::string id, name;
    LayerKind kind = LayerKind::Tiles;
    bool visible = true, solid = false, oneWay = false, ySort = false;
    float parallaxX = 1, parallaxY = 1, opacity = 1;
    int sheet = -1;                 // tileset (Tiles) ou imagem (Image)
    std::vector<int> tiles;         // cols*rows, -1 = vazio
    std::vector<int8_t> collision;  // por índice de tile: 0 nenhuma, 1 sólido, 2 mão única
    bool repeatX = true, repeatY = false;
    float offsetX = 0, offsetY = 0, imageScale = 1;
    // Modo 3D: altura dos blocos (0 = chão plano) e elevação da base, em pixels do mundo.
    float height3d = 0, elevation3d = 0;
    bool water = false;             // 3D: água (transparente, reflete, ondula; não serve de chão)
    float waterSlow = 0.7f;         // água: velocidade do jogador dentro dela (1 = normal)
    bool terrain = false;           // 3D: relevo (o chão segue as alturas da fase: morros e vales)
    float waterDepth = 1.5f;        // profundidade visual (tiles): rasa na margem, funda no meio
    Color waterColor{0.06f, 0.22f, 0.32f, 1};   // cor da água funda
    bool caustics = true;           // luz dançando no fundo
};

struct Instance {
    int uid = 0;
    int type = -1;
    int layer = 0;
    float x = 0, y = 0, z = 0;      // base-centro da caixa de colisão; z = elevação (2.5D)
    float vx = 0, vy = 0;
    bool facingLeft = false;
    bool onGround = false;
    bool hitWall = false;
    bool dead = false;              // será removido no fim do passo
    bool deathFired = false;
    float hp = 0, maxHp = 0;
    float invuln = 0, hurtTimer = 0;
    float coyoteTimer = 0, jumpBuffer = 0;
    bool jumpCut = false;
    float attackTimer = 0, attackCooldown = 0;
    std::vector<int> hitThisSwing;
    int aiDir = 1;
    AnimState state = AnimState::Idle;
    int curAnim = -1;
    float animTime = 0;
    std::map<std::string, double> vars;
    // Etapa 4
    float life = 0;                 // projétil: tempo restante
    int ownerTeam = -1;             // projétil: time de quem atirou (Team) ou -1
    float shootCooldown = 0;
    // Armas: a atual, balas no pente e na reserva de cada uma, se tem a arma, e a recarga em andamento.
    int weapon = 0;
    std::vector<int> wMag, wReserve;
    std::vector<char> wOwned;
    float reloadT = 0;              // > 0: recarregando (segundos restantes)
    bool climbing = false;          // na escada
    float ox = 0, oy = 0;           // plataforma móvel: posição inicial
    float travel = 0;               // plataforma móvel: distância percorrida (vai e volta)
    float pdx = 0, pdy = 0;         // plataforma móvel: deslocamento no último passo
    std::vector<int> path;          // busca de caminho: células a visitar
    int pathTarget = -1, pathDir = 1;   // seguir caminho: ponto de destino e sentido
    float pathWait = 0;
    bool pathDone = false;
    float pathTimer = 0;
    bool animEndFired = false;
    float heading = 0;              // direção do movimento (graus; 0 = sul), para girar modelos 3D
    int bpWalk = 0;                 // Blueprint "Andar até": passos que a animação de andar ainda dura
    float stateTime = 0;            // tempo no estado de animação atual (animações dos modelos 3D)
    AnimState prevState = AnimState::Idle;   // estado anterior (transição suave)
    float prevStateTime = 0;        // tempo em que o estado anterior estava ao trocar
    float blendTime = 1e9f;         // tempo desde a troca de estado
    float vz = 0;                   // fases 3D: velocidade vertical (z para cima)
    // Deformações do modelo 3D (morph targets) pedidas pelas regras: valor atual, alvo e velocidade.
    struct Morph { float value = 0, target = 0, rate = 0; };
    std::map<std::string, Morph> morphs;
    // Animação manual (ação "Trocar animação manualmente"): toca por cima da automática enquanto ativa.
    bool wasGrounded = true;        // partículas "ao pular"/"ao aterrissar"
    float emitAcc[4] = {0, 0, 0, 0};   // partículas contínuas: fração acumulada (por emissor)
    bool manualActive = false;
    int manualAnim = -1;            // animação de sprite (índice em World::anims) ou -1
    std::string manualModelAnim;    // animação do modelo 3D (nome) ou vazio
    float manualTime = 0, manualDur = 0;   // duração 0 = uma vez inteira
    bool manualLoop = false;
    bool airborne = false;          // fases 3D: no ar (pulando ou caindo)
    // Aparência animável (ações de animação suave): tamanho, giro (graus) e opacidade. Não mudam a colisão.
    float look = 1, rot = 0, alpha = 1;
    // Física: giro (graus/s), velocidade que o objeto tentou ter antes de bater (empurrar caixas) e junta.
    float angVel = 0, wantVx = 0;
    // Efeito no desenho (piscar, tom, cinza, dissolver, holograma, negativo) e por quanto tempo (0 = sempre).
    int fx = 0;
    float fxAmount = 0, fxTime = 0, fxDur = 0;
    int parentUid = 0;               // preso em outro objeto (segue ele, como um filho); 0 = solto
    float parentDx = 0, parentDy = 0, parentDz = 0;
    int jointKind = 0, jointTo = 0;  // 0 nenhuma, 1 dobradiça, 2 haste, 3 corda, 4 mola; to = uid (0 = preso no lugar)
    float jointAx = 0, jointAy = 0, jointLen = 0, jointStiff = 30, jointWx = 0, jointWy = 0;
    // RPG: inimigo com atributos no nível da fase; combo do golpe.
    float rpgAtk = 0, rpgDef = 0, rpgExp = 0, rpgGold = 0;
    float dashTime = 0, dashVx = 0, dashVy = 0;   // investida de um poder
    int lookType = -1;                // aparência de outro tipo (ação "Usar a aparência de"); -1 = a própria
    // Habilidades: recarga de cada uma, a que está sendo preparada (aviso) e o tempo que falta.
    std::vector<float> abCd;
    int abActive = -1;
    float abWind = 0;
    bool enraged = false;
    int comboStep = 0;
    float comboTimer = 0;
    bool lastHitCrit = false;
    // Máquina de estados: estado atual, tempo nele, direção de "vagar", dano recebido neste passo.
    int smState = -1;
    float smTime = 0, smWanderT = 0, smWx = 0, smWy = 0;
    float smLastHp = -1;
    Rect box(const TypeRT& t) const { return Rect(x - t.w * 0.5f, y - t.h, t.w, t.h); }
};

// Objetos compostos (prefabs): cada peça de um composto colocado na fase vira um objeto com uid próprio,
// derivado do uid do composto. Tocar numa peça no editor seleciona o composto inteiro.
constexpr int kPrefabUidBase = 1 << 24, kPrefabMaxParts = 64;
inline int prefabPartUid(int parentUid, int part) { return kPrefabUidBase + parentUid * kPrefabMaxParts + part; }
inline int prefabParent(int uid) { return uid >= kPrefabUidBase ? (uid - kPrefabUidBase) / kPrefabMaxParts : uid; }

struct GameState {
    std::map<std::string, double> globals;
    std::map<std::string, int> items;
    std::map<std::string, int> quests;          // 0 = não iniciada, 1 = em andamento, 2 = concluída
    std::map<std::string, std::string> equipped; // encaixe -> item
    // RPG: classe, nível, EXP e MP do jogador (ficam entre fases e no progresso salvo).
    std::string cls;
    int level = 1;
    double exp = 0;
    float mp = -1;   // -1 = cheio ao começar
    // Menu de escolhas ao subir de nível: nível de cada poder aprendido e de cada passiva, e os botões Poder 1..6.
    std::map<std::string, int> skillLv, passiveLv;
    std::vector<std::string> slots;
    // Itens gerados (saque): id -> definição (como os itens do projeto, mais raridade/cor/nível).
    std::map<std::string, Json> loot;
    int lootSeq = 0;
    // FPS: munição de cada arma do jogador e a arma na mão.
    std::map<std::string, WeaponSave> weapons;
    std::string weapon;
    // Blueprint: listas globais (números, textos, sim/não ou objetos).
    std::map<std::string, Json> lists;
};

struct Message { std::string text; float timeLeft; };

struct Camera2D {
    float x = 0, y = 0;     // canto superior esquerdo, em pixels do mundo
    float scale = 1;        // pixels de tela por pixel do mundo
};

enum class TriggerKind { Start, EveryFrame, Collision, Button, Timer, Death, EnterArea, AnimationEnd, DialogChoice, UseItem, StateEnter, QuestDone, LevelUp,
                         ExitArea, InArea, Signal, Unknown };

struct RuleRT {
    const Json* json = nullptr;
    TriggerKind kind = TriggerKind::Unknown;
    int typeA = -1, typeB = -1;
    std::string groupA, groupB;     // "grupo:nome" no lugar de um tipo (vale para todos do grupo)
    int input = -1;
    float seconds = 1, timer = 0;
    std::string str;                // animationEnd: estado; dialogChoice: id do diálogo
    int number = 0;                 // dialogChoice: número da escolha (0 = qualquer)
};

// Diálogo em andamento (o jogo fica pausado enquanto ele aparece).
struct DialogState {
    bool active = false;
    std::string id;
    int line = 0;
    std::vector<int> choices;   // escolhas visíveis na fala atual (índices na lista da fala, ou da lista antiga)
    bool legacyChoices = false; // escolhas da lista antiga do diálogo (na última fala)
};

class ScriptHost;

// Blueprint compilado (ver Blueprint.h): blocos com as ligações já resolvidas em índices.
struct BpNodeRT {
    std::string type;
    const Json* def = nullptr;      // definição do bloco (blueprintNodes)
    Json params;
    Json act;                       // ação/condição do catálogo já montada (tipo + parâmetros com padrões)
    std::map<std::string, std::vector<int>> execOut;   // saída exec -> blocos seguintes
    struct DataIn { std::string pin; int src = -1; std::string srcPin, type, kind; };
    std::vector<DataIn> dataIn;     // entradas de dado ligadas
    bool once = false;              // "Só uma vez"
};
struct BpGraphRT { std::string name; std::vector<BpNodeRT> nodes; };
struct BpCtx {
    int g = 0, self = -1, other = -1, gen = 0;
    int budget = 20000, depth = 0;
    bool warned = false;
    std::map<int, Json> locals;     // repetir/para cada: (bloco*2) = vez, (bloco*2+1) = objeto/item
    std::map<std::string, Json> vars;   // variáveis locais (e listas locais) desta execução
};
struct BpDelay { int g = 0, n = 0, selfUid = -1, otherUid = -1; float t = 0; std::map<int, Json> locals; std::map<std::string, Json> vars; };

class World {
public:
    // Compila folhas, animações e tipos. Se copy=false, `project` precisa continuar vivo
    // (usado pelo editor para evitar cópias); em modo jogo o World mantém sua própria cópia.
    bool init(const Json& project, const std::string& dir, bool copy, std::string& err);
    bool loadScene(const std::string& sceneId, std::string& err);

    // Avança o jogo em passos fixos de 1/60 s.
    void update(float dt);
    void step(float dt);
    void setInput(int input, bool down);
    // Entrada analógica (joystick virtual, analógico do controle): x direita, y baixo, de -1 a 1; o comprimento é a
    // intensidade (velocidade proporcional). Abaixo de kAnalogDeadZone, conta como solto.
    void setAxis(float x, float y);
    float axisX() const { return axisX_; }
    float axisY() const { return axisY_; }
    static constexpr float kAnalogDeadZone = 0.15f;
    void setViewport(int w, int h) { viewW_ = w; viewH_ = h; }
    int viewW() const { return viewW_; }
    int viewH() const { return viewH_; }
    void snapCamera();

    // ---- Etapa 4: diálogos, salvar/carregar, fim de jogo
    DialogState dialog;
    // Avança o diálogo; choice = índice da escolha (0..n-1) na última fala, ou -1 para "continuar".
    void dialogAdvance(int choice);
    const Json* dialogJson() const;
    void startDialog(const std::string& id);
    // Fala atual (texto com {variáveis} trocadas) e escolhas visíveis.
    std::string dialogSpeaker() const;
    std::string dialogText() const;
    std::vector<std::string> dialogChoiceTexts() const;
    bool dialogLastLine() const;
    // Variáveis com nome: "x" = global, "item:x" = quantidade do item, "quest:x" = 0/1/2 da missão.
    double varValue(const std::string& name) const;
    bool varCheck(const Json& cond) const;     // {"var","op","value"}; sem "var" = verdadeiro
    void applySets(const Json& sets);          // [{"var","op":"set"|"add","value"}]
    std::string interpolate(const std::string& text) const;
    // Missões: concluir (recompensas + regras), progresso dos objetivos.
    void completeQuest(const std::string& id);
    void updateQuests();
    std::string endedText;          // não vazio = tela de fim
    bool paused = false;            // menu de pausa aberto (o jogo para)
    // ---- Cutscene: passos em ordem (esperar, diálogo, texto, câmera, mover, animação, escurecer, ações).
    struct CutsceneMove { int uid; float x0, y0, x1, y1, t, dur; };
    struct CutsceneRun {
        bool active = false, skippable = true, skipping = false;
        std::string id;
        const Json* steps = nullptr;
        int step = 0;
        float t = 0;
        bool started = false;
        std::vector<CutsceneMove> moves;
    } cutscene;
    float fade = 0;                  // tela escurecida (0 = normal, 1 = toda preta)
    Color fadeColor{0, 0, 0, 1};
    // Transição de tela ao trocar/reiniciar a fase: fecha (out), carrega, abre (in). O jogo fica parado.
    struct Transition {
        std::string type;      // "fade" (escurecer), "wipe" (cortina), "circle" (círculo no jogador)
        int phase = 0;         // 0 = nenhuma, 1 = fechando, 2 = abrindo
        float t = 0, half = 0.3f;
        float amount = 0;      // 0 = tela livre, 1 = toda coberta
        float cx = 0.5f, cy = 0.5f;   // centro do círculo (fração da tela)
        Color color{0, 0, 0, 1};
        std::string target;    // fase a carregar no meio
    } transition;
    bool transitioning() const { return transition.phase != 0; }
    bool startCutscene(const std::string& id);
    void skipCutscene();
    // Inventário: usar um item (cura, gatilho "Quando usar item", gasta 1 se for consumível) e equipar/desequipar.
    // Retornam false se não tiver o item ou ele não puder ser usado/equipado.
    bool useItem(const std::string& id);
    bool equipItem(const std::string& id, bool on);
    bool ended = false;
    std::string savePath;           // arquivo de progresso (definido pelo app)
    bool saveGame();
    bool loadGame();
    bool hasSave() const;
    // Recomeça do zero: estado limpo e fase inicial.
    void newGame();
    float shakeTime = 0, shakeMag = 0, shakeDur = 0;   // tremor (diminui até acabar)
    // Câmera lenta e congelar por um instante (tempo real): o jogo anda a timeScale da velocidade.
    float slowScale = 1, slowTime = 0, freezeTime = 0;
    float timeScale() const { return freezeTime > 0 ? 0.f : slowTime > 0 ? slowScale : 1.f; }
    std::vector<int> vibrateQueue;   // vibrações pedidas (ms) para o app

    // ---- Etapa 5: projeção isométrica e zoom
    // A lógica (colisão, física, caminhos) é sempre numa grade retangular; em fases isométricas só o
    // desenho (e o toque no editor) passa pela projeção: x' = x - y + rows*ts, y' = (x + y) / 2.
    bool iso = false;
    Vec2 project(float wx, float wy) const {
        if (!iso) return Vec2(wx, wy);
        return Vec2(wx - wy + (float)(rows * tileSize), (wx + wy) * 0.5f);
    }
    Vec2 unproject(float px, float py) const {
        if (!iso) return Vec2(px, py);
        float qx = px - (float)(rows * tileSize);
        return Vec2(py + qx * 0.5f, py - qx * 0.5f);
    }
    // Área do mapa no plano de desenho.
    Rect drawBounds() const {
        if (!iso) return Rect(0, 0, (float)(cols * tileSize), (float)(rows * tileSize));
        return Rect(0, 0, (float)((cols + rows) * tileSize), (float)((cols + rows) * tileSize) * 0.5f);
    }
    float zoom = 1, zoomTarget = 1, zoomRate = 0;

    // ---- Etapa 6: fases 3D feitas de blocos
    // A lógica continua no plano (x, y) + elevação z; o desenho é em perspectiva. Em 3D o eixo y do
    // mapa (que cresce para baixo/sul) vira -Y, para "cima na tela" ser "para frente".
    bool is3d = false;
    struct Cam3D {
        float yaw = 0;        // graus; 0 = câmera ao sul olhando para o norte
        float pitch = 50;     // graus acima do horizonte
        float distance = 224; // px do mundo
        float fov = 60;
        Vec3 target;          // ponto olhado (coordenadas 3D); em primeira pessoa = posição dos olhos
        Vec3 shake;           // deslocamento do tremor (somar ao alvo ao desenhar)
        // Primeira pessoa (FPS): a câmera fica nos olhos do jogador; yaw = para onde ele olha, look = cima/baixo.
        bool firstPerson = false;
        float look = 0;          // graus (+ = para cima), limitado a ±70
        float sensitivity = 1;   // multiplica o arrasto para olhar
        float eyeHeight = 0.6f;  // altura dos olhos, em tiles
        float bob = 0;           // fase do balanço da cabeça ao andar
    } cam3d;
    // Primeira pessoa: girar o olhar. dx/dy = fração da tela arrastada (1 = a largura toda).
    void lookBy(float dx, float dy);
    // Primeira pessoa: direção do olhar (3D, normalizada).
    Vec3 lookDir() const;
    // Iluminação da fase 3D (painel Fases): sol, ambiente, sombras.
    struct Light3D {
        float sunYaw = 135, sunPitch = 50;   // graus (yaw: 0 = sol ao norte, 90 = leste)
        float sunIntensity = 0.65f, ambient = 0.5f;
        Color sunColor{1, 0.96f, 0.88f, 1}, ambientColor{0.95f, 0.97f, 1, 1};
        bool shadows = true;
        bool pointShadows = true;           // luzes pontuais (comportamento Luz) projetam sombra
        bool reflections = true;            // metais refletem a cena (mapa de ambiente)
        float ao = 0.6f;                    // oclusão de ambiente dos blocos (0 = desligada, 1 = forte)
        // Céu e neblina
        bool sky = true;
        Color skyTop{0.35f, 0.6f, 0.95f, 1}, skyHorizon{0.75f, 0.87f, 0.98f, 1};
        float fogStart = 0, fogEnd = 0;  // em tiles; end <= start = sem neblina
        // Luz do céu e do chão (hemisférica): o que está virado para cima recebe a cor do céu; para baixo, a do chão.
        bool hemisphere = false;
        Color groundColor{0.55f, 0.45f, 0.35f, 1};
        float godRays = 0;               // 0..1: raios de sol atravessando a cena (pós-processamento)
        float drawDistance = 0;          // tiles; objetos mais longe da câmera não são desenhados (0 = sem limite)
    } light3d;
    static Vec3 to3D(float x, float y, float z) { return Vec3(x, -y, z); }
    // Alturas do chão em 3D (px): topo de cada célula (maior topo entre as camadas de tiles) e topo/base
    // dos blocos sólidos. Um bloco só impede a passagem de quem está abaixo do topo (menos o degrau).
    std::vector<float> cellTop3d, solidTop3d, solidBottom3d;
    float stepUp3d = 0;             // degrau que se sobe andando (px)
    // Chão sob a caixa de colisão de quem está à altura z: maior topo que não está acima de z + degrau.
    float groundUnder(const Rect& footprint, float z) const;
    float cellTopAt(float x, float y) const;
    // Relevo: alturas nos cantos dos tiles ((cols+1) × (rows+1), px; podem ser negativas = vales).
    std::vector<float> terrainH;
    std::vector<char> terrainCell, flatCell;   // células com relevo / com algum tile que não é relevo
    bool hasTerrain = false;
    float terrainCorner(int c, int r) const {
        c = std::max(0, std::min(cols, c)); r = std::max(0, std::min(rows, r));
        return terrainH.empty() ? 0.f : terrainH[(size_t)(r * (cols + 1) + c)];
    }
    // Altura do relevo no ponto (interpolação entre os 4 cantos); false se a célula não tem relevo.
    bool terrainAt(float x, float y, float& h) const;
    // Direções no chão (coordenadas do mapa) para a frente e para a direita da câmera.
    void groundAxes(float& fx, float& fy, float& rx, float& ry) const {
        float yr = cam3d.yaw * 3.14159265f / 180.f;
        fx = std::sin(yr); fy = -std::cos(yr);   // para a frente (yaw 0 = norte = -y)
        rx = std::cos(yr); ry = std::sin(yr);
    }
    // Pré-visualização do editor: modelos 3D animam "parado" pelo relógio do editor.
    bool previewClock = false;
    // Estatísticas do último passo (para o contador de desempenho).
    float lastStepMs = 0;
    // Medidor de desempenho do depurador: ms médios por passo em cada parte (regras/scripts, movimento/IA,
    // física, colisões/mortes, partículas/câmera).
    static constexpr int kProfParts = 5;
    float prof[kProfParts] = {};

    // ---- dados para renderização e editor
    const Json& project() const { return *proj_; }
    const std::string& dir() const { return dir_; }
    std::vector<SheetRT> sheets;
    std::vector<AnimRT> anims;
    std::vector<SkeletonRT> skeletons;
    // Pose do esqueleto de um objeto no instante dele (ossos na mesma ordem do esqueleto).
    void skeletonPose(const Instance& in, std::vector<BonePose>& out) const;
    std::vector<TypeRT> types;
    std::vector<LayerRT> layers;
    std::vector<Instance> instances;
    std::vector<Particle> particles;   // ativas (no máximo kMaxParticles)
    std::vector<PathRT> paths;         // caminhos de patrulha desta fase
    std::vector<Tween> tweens;         // animações suaves em andamento
    // Minimapa: grade da fase (um caractere por célula) e células já exploradas.
    // ' ' vazio, ',' chão, '#' parede/sólido, '=' plataforma de mão única, '~' água, '?' não explorado.
    std::string minimapGrid(bool onlyExplored) const;
    std::vector<uint8_t> explored;
    int exploredRev = 0;               // muda quando novas células são reveladas
    float revealRadius = 6;            // tiles em volta do jogador (elemento Minimapa do HUD)
    void updateExplored();
    void addTween(int uid, Tween::Prop prop, float from, float to, float seconds, int ease, int loop, float delay = 0);
    bool tweening(int uid) const;
    // Executa uma ação do catálogo (regras, cutscenes, scripts). self/other = índices em instances ou -1.
    void runAction(const Json& a, int self, int other);
    const PathRT* findPath(const std::string& id) const;
    // Velocidade para seguir o caminho do tipo (false = sem caminho válido). onlyX: com gravidade, só anda em x.
    bool pathVelocity(Instance& in, const TypeRT& t, float dt, bool onlyX, float& vx, float& vy);
    static constexpr size_t kMaxParticles = 2500;
    // Emite n partículas do modelo dado a partir de um objeto (ação "Emitir partículas", modos ao pular etc.).
    void emitParticles(const Instance& in, const ParticleSpec& s, int n);
    std::string sceneId, sceneName;
    int cols = 0, rows = 0, tileSize = 32;
    Color bgColor;
    float viewHeight = 288;
    std::string music;  // arquivo de música da fase (relativo ao projeto)
    // Som: canais (0 geral, 1 música, 2 efeitos) com transição, troca suave de música e efeito de ambiente na música.
    float bus[3] = {1, 1, 1};
    float musicFade = 0;               // segundos de troca suave (0 = corte)
    std::string audioEffect;           // "", "cave" (eco), "hall" (salão), "muffled" (abafado)
    void setBus(int b, float v, float seconds);
    // Idiomas: o texto passa pela tabela de traduções do projeto (language = "pt", "en"...).
    std::string language;
    // Variáveis de texto (nome do jogador, senha...): {nome} em diálogos e telas; preenchidas por campos de texto.
    std::map<std::string, std::string> textVars;
    std::string tr(const std::string& text) const;
    Camera2D camera;

    // ---- estado de jogo (persiste entre fases)
    GameState state;
    std::vector<Message> messages;
    // Sons para o app tocar: caminho absoluto, volume (0..1) e lado (-1 esquerda .. 1 direita).
    struct SoundCmd { std::string path; float vol = 1, pan = 0; };
    std::vector<SoundCmd> soundQueue;
    // Vídeo pedido por uma regra (caminho completo) — o app toca em tela cheia e despausa o jogo no fim.
    // Telas de interface abertas (ids de uiScreens), na ordem em que abriram.
    // Linhas do tempo (como o AnimationPlayer da Godot): animam posição, giro, tamanho, transparência do objeto e o
    // zoom da câmera por quadros-chave, e disparam ações em momentos marcados.
    struct TimelinePlay {
        int timeline = -1;          // índice em project.timelines
        int uid = 0;                // objeto animado (0 = só câmera/eventos)
        float t = 0, baseX = 0, baseY = 0, baseRot = 0;
        size_t nextEvent = 0;
        int self = -1;
    };
    std::vector<TimelinePlay> timelines;
    void playTimeline(const std::string& id, int target, int self);
    void updateTimelines(float dt);
    // Grupos, camadas de colisão, sinais, raios e objetos presos (filhos).
    bool inGroup(int typeIdx, const std::string& group) const;
    bool typeMatches(int typeIdx, int ref, const std::string& group) const {
        return group.empty() ? typeIdx == ref : inGroup(typeIdx, group);
    }
    bool collides(int typeA, int typeB) const;   // camadas: A colide com B?
    void emitSignal(const std::string& name, int from);
    // Raio de (x,y) na direção (dx,dy) até len px: o que acerta primeiro. what: "wall", "player", "object", "group:x".
    bool raycast(float x, float y, float dx, float dy, float len, const std::string& what, int self, int* hit = nullptr,
                 float* dist = nullptr) const;
    void attach(int child, int parent);
    void updateAttached();
    std::vector<std::string> openScreens;
    bool runUiButton(const std::string& screen, int widget);
    std::string uiText(const std::string& text) const;     // troca {variavel} pelo valor
    float uiBar(const Json& widget) const;                  // 0..1
    void showScreen(const std::string& id, bool on);
    // Depurador (só no editor): regras que dispararam (as últimas 40), velocidade do jogo e caixas de colisão.
    std::vector<std::string> ruleLog;
    float debugSpeed = 1;
    bool debugBoxes = false;
    std::string pendingVideo;
    bool pendingVideoSkip = true;
    // Som posicional: volume e lado de um som no ponto (x, y) ouvido pelo jogador (ou centro da câmera).
    void spatial(float x, float y, float range, float& vol, float& pan) const;
    // Som automático (poder, golpe, dano, morte, item): limitado para muitos iguais juntos não virarem um estouro.
    void queueSound(const std::string& path, float vol, float x = 0, float y = 0, bool positional = false);
    std::string soundFile(const std::string& soundId) const;
    std::map<std::string, float> soundLast_;
    // Sons ambiente em loop (objetos com "Som ambiente") audíveis agora: uid, caminho, volume, lado.
    struct LoopCmd { int uid; std::string path; float vol, pan; };
    std::vector<LoopCmd> ambientLoops() const;
    bool sceneChanged = false;             // ficou true após troca/reinício de fase
    int sceneSerial = 0;                   // +1 a cada fase carregada (o app pré-carrega as imagens dela)
    // Imagens (caminhos completos) e modelos 3D que a fase atual usa: tiles, sprites e animações dos objetos
    // presentes (e dos tiros/invocações deles). Para o carregamento em segundo plano.
    void sceneAssets(std::vector<std::string>& images, std::vector<std::string>& models) const;
    float time = 0;
    std::string lastError;

    int sheetIndex(const std::string& id) const;
    int animIndex(const std::string& id) const;
    int typeIndex(const std::string& id) const;
    // Para os scripts (Lua).
    size_t pendingCount() const { return pending_.size(); }
    Instance& pendingBack() { return pending_.back(); }
    bool inputHeld(int i) const { return i >= 0 && i < In_Count && held_[i]; }
    std::shared_ptr<ScriptHost> scripts;   // só no modo jogo, se o projeto tiver scripts
    int layerIndex(const std::string& id) const;
    Instance* findInstance(int uid);
    int playerIndex() const;
    int player2Index() const;   // jogador 2 vivo (-1 = nenhum)
    // Efeitos de tela (pós-processamento) e luzes 2D da fase atual; as regras mudam com transição.
    PostFx post;
    Lighting2D lighting2d;   // só "enabled" e "ambient"; as luzes vêm dos objetos com o comportamento Luz
    void setPostFx(const std::string& field, float value, float seconds);
    std::string shaderCode(const std::string& id) const;
    // Esquece o jogador guardado por playerIndex() (início de cada passo e troca de fase).
    void forgetPlayerIndex() const { pcSize_ = (size_t)-1; }
    // Linha de visão de a até b: nenhum bloco sólido no caminho (em 3D, só os mais altos que a linha dos olhos);
    // range em px (0 = sem limite); front = só se b estiver à frente de a (cone de 120° em 3D; lado em 2D).
    bool lineOfSight(const Instance& a, const Instance& b, float range, bool front) const;
    // Quadro atual (índice na folha) de uma instância para desenhar.
    int currentFrame(const Instance& in, int* sheetOut) const;
    bool tileSolidAt(int col, int row, bool* oneWay) const;
    float effectiveMaxHp(const Instance& in) const;
public:
    // ---- RPG
    RpgConfig rpg;
    int sceneLevel = 1;                       // nível dos monstros da fase atual
    RpgStats rpgStats() const;                // atributos do jogador (classe + nível + equipamento)
    const RpgClass* rpgClass() const;
    double expToNext(int level) const;
    float rpgDamage(float atk, float def, float mul, bool* crit = nullptr, float critChance = 0);
    void gainExp(double amount);
    // Dano de um ataque: sem RPG, o valor do comportamento; com RPG, a fórmula (ataque do atacante × mul contra a
    // defesa do alvo, crítico do jogador). attacker = índice ou -1 (projétil: atacante = time).
    float attackDamage(int attacker, int target, float base, float mul, bool playerSide);
    struct DmgPop { float x, y; int value; bool crit, onPlayer; };
    std::vector<DmgPop> popups;
    // ---- Poderes
    std::vector<SkillDef> skills;
    std::map<std::string, float> skillCd;     // recarga restante (s) por poder
    std::vector<SkillFx> skillFx;
    // Marcas no chão (decalques): manchas, queimados, pegadas, buracos de tiro. Ficam por baixo dos objetos.
    struct Decal { float x = 0, y = 0, size = 32, life = 0, maxLife = 0, rot = 0; Color color{1, 1, 1, 1}; int sheet = -1, frame = 0; };
    std::vector<Decal> decals;
    static constexpr size_t kMaxDecals = 128;
    void addDecal(float x, float y, float size, Color c, float seconds, int sheet = -1, int frame = 0);
    float shieldTime = 0, furyTime = 0, furyMul = 1;
    const SkillDef* skillInSlot(int slot) const;   // slot 0..5 (classe atual, ou os aprendidos no modo escolhas)
    const SkillDef* skillById(const std::string& id) const;
    int skillLevel(const SkillDef& s) const;       // 1 fora do modo escolhas; senão o nível aprendido (0 = não tem)
    bool castSkill(const SkillDef& s, bool manual);
    // ---- Bullet heaven: menu de subir de nível, passivas, hordas e gemas
    struct LevelUpState {
        bool active = false;
        int pending = 0;
        std::vector<LevelChoice> options;
    } levelUp;
    bool chooseLevelUp(int option);
    // ---- Saque (Loot.cpp)
    const Json* itemDef(const std::string& id) const;   // item do projeto ou gerado
    std::string makeLoot(int itemLevel, int rarityMin, float rarityBoost);   // cria um item e devolve o id
    void dropLoot(float x, float y, int layer, const std::string& itemId);
    bool sellItem(const std::string& id);              // vende (ouro) um item que não está equipado
    static float itemScore(const Json& def);           // "quanto vale" para comparar equipamentos                // aplica a opção e fecha (ou abre o próximo, se subiu vários)
    float passive(const std::string& stat) const;  // soma das passivas escolhidas neste atributo
    int kills = 0;                                 // inimigos derrotados nesta fase
    float hordeTime = 0;                           // segundos de horda (gerador ativo)
    // Tipo usado para desenhar a instância (aparência trocada) — animações, folha e escala.
    const TypeRT& lookOf(const Instance& in) const {
        return in.lookType >= 0 && in.lookType < (int)types.size() ? types[(size_t)in.lookType] : types[(size_t)in.type];
    }
    bool skillLocked(const SkillDef& s) const { return state.level < s.unlock; }
    bool useSkill(int slot);                       // gasta MP e começa o efeito; false se não pode
    void updateSkills(float dt);
    void updateAbilities(Instance& in, const TypeRT& t, int target, float dt);
    // Chefe mais perto do jogador (barra de vida no HUD), ou -1.
    int bossIndex() const;
private:
    // Bullet heaven (Horde.cpp)
    void buildLevelChoices();
    void updateHorde(float dt);
    void updateGems(float dt);
    void updateLootPickup();
    void buildCrowdGrid();
    void crowdPush(const Instance& in, const TypeRT& t, float& vx, float& vy) const;
    void onEnemyKilled(Instance& e, const TypeRT& t);
    Vec2 aimDir(const Instance& pl, float range, int* target = nullptr) const;
    int nearestEnemy(float x, float y, float range, const std::vector<int>* skip = nullptr) const;
    int nextSpawnUid();
    int spawnUid_ = 0;
    std::vector<int> crowdHead_, crowdNext_;   // grade de vizinhos (inimigos que andam), recalculada a cada passo
    int crowdCols_ = 0, crowdRows_ = 0;
    float crowdCell_ = 48;
    float hordeAcc_ = 0, eliteAcc_ = 0, regenAcc_ = 0;
    void smEnter(int idx, int state);
    bool smCond(const Instance& in, const TypeRT& t, const SMTrans& tr, int target, float dt);

private:
    Instance makeInstance(const Json& j);
    void compileType(const Json& t, TypeRT& out);
    void compileRules();
    void addRule(const Json& e);
    // Blueprint (Blueprint.cpp): os eventos viram regras; o resto roda no interpretador.
    void compileBlueprints();
    void bpExec(BpCtx& c, int n);
    void bpFollow(BpCtx& c, int n, const std::string& pin);
    Json bpEval(BpCtx& c, int n, const std::string& pin);
    Json bpInput(BpCtx& c, int n, const std::string& pin, const Json& def);
    int bpObject(BpCtx& c, int n, const std::string& pin, const char* def);
    Json bpObjVal(int idx) const;            // objeto como valor: {"uid", "i"} (null se não existe)
    int bpObjIdx(const Json& v) const;       // valor -> índice do objeto vivo (-1 se não é objeto ou sumiu)
    Json* bpList(BpCtx& c, int n);           // a lista do bloco (local ou global; criada vazia)
    int bpObjParam(const Json& params, const std::string& name, const char* def, const BpCtx& c) const;
    int bpValid(int idx) const;
    Json bpBuildBlock(BpCtx& c, int n, int& self);
    bool bpCondition(BpCtx& c, int n);
    void updateBlueprints(float dt);
    std::vector<BpGraphRT> bps_;
    std::deque<Json> bpRuleJson_;   // regras geradas pelos eventos dos blueprints (endereços estáveis)
    std::map<std::string, std::pair<int, int>> bpFunctions_;
    std::vector<BpDelay> bpDelays_;
    int bpGen_ = 0;                 // muda a cada recompilação (troca de fase): execuções antigas param
public:
    void runBlueprintEvent(int graph, int node, int self, int other);
    size_t blueprintDelays() const { return bpDelays_.size(); }
private:
    void runRules(TriggerKind kind, int input = -1);
    void runRule(RuleRT& r, int self, int other);
    // self/other podem ser preenchidos pela condição (ex.: linha de visão por tipo: quem enxergou vira "o próprio").
    bool evalCondition(const Json& c, int& self, int& other);
    void updateParticles(float dt);
    void updateTweens(float dt);
    void updateCutscene(float dt);
    bool camOverride_ = false;      // cutscene controla a câmera (ponto do mapa)
    float camOx_ = 0, camOy_ = 0, camFromX_ = 0, camFromY_ = 0, camToX_ = 0, camToY_ = 0, camT_ = 0, camDur_ = 0;
    float fadeFrom_ = 0, fadeTo_ = 0, fadeT_ = 0, fadeDur_ = 0;
    void spawnParticle(const ParticleSpec& s, float x, float y, float z, int layer);
    bool sideView_ = false;   // 2D de lado: partículas não se espalham em y (profundidade)
    int resolveTarget(const std::string& t, int self, int other) const;

    void controlPlatformer(Instance& in, const TypeRT& t, float dt);
    void controlTopdown(Instance& in, const TypeRT& t, float dt);
    void controlAI(Instance& in, const TypeRT& t, float dt);
    void updateMelee(Instance& in, const TypeRT& t, float dt);
    void moveAndCollide(Instance& in, const TypeRT& t, float dt);
    bool overlapsSolid(const Rect& r, bool movingDown, float prevBottom, const Instance* self) const;
    bool solidBelow(float x, float y) const;
    void damage(int target, float amount, float fromX);
    void kill(int idx);
    void updateAnim(Instance& in, const TypeRT& t, float dt);
    void updateCamera(float dt);
    void processDeaths();
    void detectCollisions();
    void applySceneChange();
    void startTransition(const std::string& type, float seconds, const std::string& target);
    void updateTransition(float dt);
    void transitionCenter();
    std::string pendingTransition_;   // tipo pedido pela ação ("" = o padrão do projeto)
    void updatePlatforms(float dt);
    void updateProjectile(int idx, float dt);
    void updateShooter(Instance& in, const TypeRT& t, float dt);
    void initWeapons(Instance& in, const TypeRT& t);
    void syncWeapons(const Instance& in, const TypeRT& t);
public:
    int weaponSlot(const Instance& in, const std::string& name) const;
private:
    std::map<std::string, WeaponSave> weaponsEntry_;   // munição ao entrar na fase (recomeçar volta a ela)
    std::string weaponEntry_;
    bool weaponsEntryValid_ = false;
    int findTarget(const Instance& in, int targetType) const;
public:
    bool findPath(const Instance& in, const TypeRT& t, float tx, float ty, std::vector<int>& out) const;
    // Malha de navegação 3D: em cada célula, as alturas onde dá para ficar em pé (chão, topo de blocos, pontes), com
    // espaço para a cabeça. Caminhos sobem até um degrau, descem até 3 tiles e seguem o relevo até ~55°.
    static constexpr int kNavLevels = 4;
    const std::vector<float>& navLevels(int cell) const;   // alturas (px) das superfícies da célula
    bool findPath3D(const Instance& in, float tx, float ty, float tz, std::vector<int>& out) const;
    // Caminho em (célula, altura) do último findPath3D (testes e editor).
    mutable std::vector<std::pair<int, float>> lastNavPath;
private:
    mutable std::vector<std::vector<float>> navLevels_;
    mutable uint64_t navKey_ = 0;
    void ensureNav() const;
    bool cellBlocked(int c, int r) const;
    void spawnProjectile(const Instance& shooter, const TypeRT& st, const ShooterP& weapon);
    Team teamOf(const Instance& in) const;
    void runAnimationEnd(int idx, AnimState s);

    const Json* proj_ = nullptr;
    Json owned_;
    std::string dir_;
    std::vector<RuleRT> rules_;
    std::set<uint64_t> contacts_;
    std::vector<Instance> pending_;
    std::vector<int> deathQueue_;
    bool held_[In_Count] = {};
    float axisX_ = 0, axisY_ = 0;
    // Jogador 2: entradas próprias (setInput com input + 100). Trocadas com as do jogador 1 enquanto o objeto dele anda.
    bool held2_[In_Count] = {}, pressed2_[In_Count] = {}, pressedLatch2_[In_Count] = {};
    float axis2X_ = 0, axis2Y_ = 0;
    void swapP2Inputs() {
        for (int i = 0; i < In_Count; ++i) { std::swap(held_[i], held2_[i]); std::swap(pressed_[i], pressed2_[i]); }
        std::swap(axisX_, axis2X_); std::swap(axisY_, axis2Y_);
    }
    // Direção apertada: botão digital ou analógico inclinado mais da metade naquela direção.
    bool dirHeld(int input) const;
    // Analógico ativo: intensidade já sem a zona morta (0..1) e direção normalizada.
    bool analog(float& dx, float& dy, float& mag) const;
    bool pressedLatch_[In_Count] = {};
    bool pressed_[In_Count] = {};
    float accumulator_ = 0;
    bool started_ = false;
    std::string pendingScene_;
    bool pendingRestart_ = false;
    int viewW_ = 960, viewH_ = 540;
    uint32_t rng_ = 0x9e3779b9u;
    std::vector<Rect> solidRects_;
    // Sólidos com modelo 3D: pegada convexa no chão (mapa) e alturas da base e do topo.
    struct SolidShape { std::vector<Vec2> poly; float minX, minY, maxX, maxY, bottom, top; int owner; };
    std::vector<SolidShape> solidShapes_;
    bool modelFootprint(const Instance& in, const TypeRT& t, SolidShape& out) const;
public:
    // Consultas (testes e editor): um retângulo do mapa bate em algo sólido para "self"? quantas pegadas de modelo?
    bool solidAt(const Rect& r, const Instance* self) const { return overlapsSolid(r, false, 0, self); }
    size_t modelShapeCount() const { return solidShapes_.size(); }
    bool modelShapeBounds(size_t i, Rect& bounds, float& top) const {
        if (i >= solidShapes_.size()) return false;
        const SolidShape& s = solidShapes_[i];
        bounds = Rect(s.minX, s.minY, s.maxX - s.minX, s.maxY - s.minY);
        top = s.top;
        return true;
    }
private:
    std::vector<int> solidOwners_;
    std::vector<Rect> oneWayRects_;   // plataformas móveis (sólidas só por cima)
    std::vector<std::pair<int, AnimState>> animEnds_;
    float camBaseX_ = 0, camBaseY_ = 0;
    bool pendingLoad_ = false;
    // playerIndex() é chamado por cada inimigo várias vezes por quadro: guarda a resposta enquanto a lista de objetos
    // não muda (mesmo endereço e tamanho) e o jogador guardado continua vivo. Antes: uma busca na lista inteira a cada
    // chamada (com centenas de inimigos, milhares de buscas por quadro).
    mutable const Instance* pcData_ = nullptr;
    mutable size_t pcSize_ = (size_t)-1;
    mutable int pcIdx_ = -1;
    struct NewParticle { ParticleSpec spec; float x, y, z; int layer; };
    std::vector<NewParticle> newParticles_;
    struct BusFade { int bus; float from, to, t, dur; };
    std::vector<BusFade> busFades_;
    std::vector<std::pair<std::string, int>> signalQueue_;
    std::set<uint64_t> areaInside_;   // (regra, jogador, área) que estavam se tocando no passo anterior
    phys::World phys_;                 // física (só existe se algum tipo da fase tem Corpo físico)
    bool anyPhysics_ = false;
    std::map<int, std::pair<phys::V2, float>> jointImpulse_;   // warm starting das juntas (por uid)
    void updatePhysics(float dt);
    void updatePhysics3D(float dt);
public:
    int physicsContacts() const { return phys_.contactCount(); }
private:
    struct PostFade { std::string field; float from, to, t, dur; };
    std::vector<PostFade> postFades_;
    void loadPostFx(const Json& scene);
    void addPrefabParts(const Json& placed);
    void updatePostFx(float dt);
    struct ContactVictim { int idx; Team team; };
    std::vector<ContactVictim> contactVictims_;   // reaproveitada a cada passo (dano por contato)
    mutable std::vector<signed char> pathWalls_;  // busca de caminho: parede por célula neste passo (-1 = não testada)
};

} // namespace mg
