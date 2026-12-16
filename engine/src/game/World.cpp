#include "World.h"
#include "../render/Model3D.h"
#include "../render/Scene3D.h"

#include <algorithm>
#include <cstdio>
#include <chrono>
#include <cmath>
#include <cstdlib>

#include "../../third_party/stb_image.h"
#include "../script/Script.h"
#include "Catalog.h"
#include "Project.h"

namespace mg {

static const float kStep = 1.0f / 60.0f;

int inputFromName(const std::string& n) {
    static const char* names[] = {"left", "right", "up", "down", "jump", "attack", "action1", "action2",
                                  "skill1", "skill2", "skill3", "skill4", "skill5", "skill6"};
    for (int i = 0; i < In_Count; ++i)
        if (n == names[i]) return i;
    return -1;
}
const char* inputName(int i) {
    static const char* names[] = {"left", "right", "up", "down", "jump", "attack", "action1", "action2",
                                  "skill1", "skill2", "skill3", "skill4", "skill5", "skill6"};
    return i >= 0 && i < In_Count ? names[i] : "";
}
const char* animStateName(AnimState s) {
    static const char* names[] = {"idle", "walk", "jump", "fall", "attack", "hurt", "climb"};
    return names[(int)s];
}

int SheetRT::animatedTile(int v, float t) const {
    if (tileAnims.empty()) return v;
    auto it = tileAnims.find(v);
    if (it == tileAnims.end() || it->second.frames.empty()) return v;
    const auto& a = it->second;
    size_t i = (size_t)std::floor(std::max(0.f, t) * a.fps) % a.frames.size();
    return a.frames[i];
}

Rect SheetRT::frameRect(int frame) const {
    int n = std::max(1, frameCount());
    frame = ((frame % n) + n) % n;
    return Rect((float)((frame % cols) * frameW), (float)((frame / cols) * frameH), (float)frameW, (float)frameH);
}

// ------------------------------------------------------------------ compilação

int World::sheetIndex(const std::string& id) const {
    for (size_t i = 0; i < sheets.size(); ++i) if (sheets[i].id == id) return (int)i;
    return -1;
}
int World::animIndex(const std::string& id) const {
    for (size_t i = 0; i < anims.size(); ++i) if (anims[i].id == id) return (int)i;
    return -1;
}
int World::typeIndex(const std::string& id) const {
    for (size_t i = 0; i < types.size(); ++i) if (types[i].id == id) return (int)i;
    return -1;
}
int World::layerIndex(const std::string& id) const {
    for (size_t i = 0; i < layers.size(); ++i) if (layers[i].id == id) return (int)i;
    return -1;
}

static float f(const Json& j, const char* k, float def) { return (float)j.getNum(k, def); }

void World::compileType(const Json& t, TypeRT& o) {
    o.id = t.getStr("id");
    o.name = t.getStr("name");
    o.sheet = sheetIndex(t.getStr("sheet"));
    o.frame = t.getInt("frame");
    o.w = std::max(1.f, f(t, "w", 24));
    o.h = std::max(1.f, f(t, "h", 24));
    o.scale = std::max(0.05f, f(t, "scale", 1));
    o.shadow = t.getBool("shadow", false);
    o.invisible = t.getBool("invisible", false);
    o.groups.clear();
    for (auto& g : t.get("groups").items()) if (!g.str().empty()) o.groups.push_back(g.str());
    o.player2 = t.getBool("player2", false);
    o.colLayer = t.has("collisionLayer") ? (1u << std::max(0, std::min(31, t.getInt("collisionLayer", 1) - 1))) : 1u;
    if (t.get("collisionMask").isArray()) {
        o.colMask = 0;
        for (auto& m : t.get("collisionMask").items()) o.colMask |= 1u << std::max(0, std::min(31, m.integer() - 1));
    } else {
        o.colMask = 0xFFFFFFFFu;
    }
    o.hurtSound = soundFile(t.getStr("hurtSound"));
    o.deathSound = soundFile(t.getStr("deathSound"));
    o.attackSound = soundFile(t.getStr("attackSound"));
    o.pickupSound = soundFile(t.getStr("pickupSound"));
    if (const Json* snd = findById(proj_->get("sounds"), t.getStr("ambientSound")))
        if (!snd->getStr("file").empty()) {
            o.ambientPath = joinPath(dir_, snd->getStr("file"));
            o.ambientRange = std::max(1.f, f(t, "ambientRange", 8));   // tiles
        }
    if (const Json* md = findById(proj_->get("models"), t.getStr("model")))
        if (!md->getStr("file").empty()) o.modelPath = joinPath(dir_, md->getStr("file"));
    o.modelCollision = t.getBool("modelCollision", true);   // só faz efeito quando há modelo
    o.modelScale = std::max(0.01f, f(t, "modelScale", 1));
    o.modelYaw = f(t, "modelYaw", 0);
    for (auto& m : t.get("modelAnims").members()) o.modelAnims[m.first] = m.second.str("");
    o.modelBlend = std::max(0.f, f(t, "modelBlend", 0.18f));
    o.wind = clampf(f(t, "wind", 0), 0.f, 2.f);
    o.detail = t.getBool("detail", false);
    o.shadowScale = std::max(0.1f, f(t, "shadowScale", 1));
    for (int s = 0; s < (int)AnimState::Count; ++s)
        o.anims[s] = animIndex(t.get("anims").getStr(animStateName((AnimState)s)));
    o.skeleton = -1;
    for (int k = 0; k < 16; ++k) o.skelAnims[k] = -1;
    for (size_t k = 0; k < skeletons.size(); ++k)
        if (!t.getStr("skeleton").empty() && skeletons[k].id == t.getStr("skeleton")) o.skeleton = (int)k;
    o.skelScale = std::max(0.05f, f(t, "skeletonScale", 1));
    o.animBySpeed = t.getBool("animBySpeed", false);
    o.flashOnHit = t.getBool("flashOnHit", true);
    {
        static const char* fxNames[] = {"", "flash", "tint", "gray", "dissolve", "hologram", "invert"};
        o.fxDefault = 0;
        for (int k = 1; k < 7; ++k) if (t.getStr("effect") == fxNames[k]) o.fxDefault = k;
        o.fxDefaultAmount = clampf(f(t, "effectAmount", 1), 0.f, 1.f);
    }
    if (o.skeleton >= 0) {
        const SkeletonRT& sk = skeletons[(size_t)o.skeleton];
        for (int st = 0; st < 16 && st <= (int)AnimState::Climb; ++st) {
            std::string id = t.get("skelAnims").getStr(animStateName((AnimState)st));
            for (size_t k = 0; k < sk.anims.size(); ++k) if (!id.empty() && sk.anims[k].id == id) o.skelAnims[st] = (int)k;
        }
    }
    o.comboAnims[0] = animIndex(t.get("anims").getStr("attack2"));
    o.comboAnims[1] = animIndex(t.get("anims").getStr("attack3"));
    for (auto& m : t.get("vars").members()) o.vars[m.first] = m.second.num();
    for (auto& b : t.get("behaviors").items()) {
        Json bb = b;
        applyCatalogDefaults("behaviors", bb);
        const std::string ty = bb.getStr("type");
        if (ty == "platformer") {
            o.platformer = true;
            o.plat = {f(bb, "speed", 160), f(bb, "accel", 1400), f(bb, "decel", 1800), f(bb, "gravity", 1100),
                      f(bb, "jumpSpeed", 480), f(bb, "maxFall", 700), clampf(f(bb, "airControl", 0.8f), 0, 1),
                      f(bb, "coyote", 0.08f), bb.getBool("controlled", true), std::max(0.f, f(bb, "stepUp", 0))};
        } else if (ty == "hordeSpawner") {
            o.horde = true;
            HordeP& h = o.hordeP;
            h.types[0] = bb.getStr("type1"); h.types[1] = bb.getStr("type2"); h.types[2] = bb.getStr("type3");
            h.t2 = f(bb, "after2", 60); h.t3 = f(bb, "after3", 150);
            h.rate0 = std::max(0.f, f(bb, "rateStart", 0.6f)); h.rate1 = std::max(0.f, f(bb, "rateEnd", 4));
            h.ramp = std::max(1.f, f(bb, "rampSeconds", 300)); h.maxAlive = std::max(1, bb.getInt("maxAlive", 120));
            h.minDist = std::max(1.f, f(bb, "minDistance", 9)); h.maxDist = std::max(h.minDist, f(bb, "maxDistance", 13));
            h.eliteType = bb.getStr("eliteType"); h.eliteEvery = std::max(0.f, f(bb, "eliteEvery", 60));
            h.stopVar = bb.getStr("stopVariable");
            h.growth = std::max(0.f, f(bb, "growthPerMinute", 0.3f));
        } else if (ty == "expGem") {
            o.gem = true;
            o.gemP = {std::max(0.f, f(bb, "value", 1)), std::max(0.f, f(bb, "magnet", 3)), std::max(10.f, f(bb, "speed", 260))};
        } else if (ty == "topdown") {
            o.topdown = true;
            o.td = {f(bb, "speed", 120), f(bb, "accel", 1000), bb.getBool("controlled", true),
                    f(bb, "jumpSpeed", 330), f(bb, "gravity3d", 900),
                    std::max(1.f, f(bb, "runSpeed", 1)), inputFromName(bb.getStr("runInput", "action2"))};
        } else if (ty == "enemyAI") {
            o.ai = true;
            std::string m = bb.getStr("mode", "patrolChase");
            AIMode mode = m == "patrol" ? AIMode::Patrol : m == "chase" ? AIMode::Chase : m == "idle" ? AIMode::Idle
                        : m == "states" ? AIMode::States : AIMode::PatrolChase;
            if (mode == AIMode::States) {
                // Estados e setas; as setas apontam por id (resolvidas para índice).
                const Json& sl = bb.get("states");
                for (auto& sj : sl.items()) {
                    SMState st;
                    st.id = sj.getStr("id");
                    st.name = sj.getStr("name", st.id);
                    std::string a = sj.getStr("act", "idle");
                    st.act = a == "patrol" ? SMAct::Patrol : a == "chase" ? SMAct::Chase : a == "flee" ? SMAct::Flee
                           : a == "wander" ? SMAct::Wander : a == "home" ? SMAct::Home : a == "followPath" ? SMAct::FollowPath
                           : SMAct::Idle;
                    st.speed = f(sj, "speed", 60);
                    st.onEnter = sj.get("onEnter");
                    o.states.push_back(st);
                }
                for (size_t k = 0; k < o.states.size(); ++k) {
                    for (auto& tj : sl[k].get("transitions").items()) {
                        SMTrans tr;
                        for (size_t q = 0; q < o.states.size(); ++q) if (o.states[q].id == tj.getStr("to")) tr.to = (int)q;
                        if (tr.to < 0) continue;
                        std::string c = tj.getStr("when", "time");
                        tr.cond = c == "sees" ? SMCond::Sees : c == "near" ? SMCond::Near : c == "far" ? SMCond::Far
                                : c == "notSees" ? SMCond::NotSees : c == "hpBelow" ? SMCond::HpBelow : c == "hurt" ? SMCond::Hurt
                                : c == "noTarget" ? SMCond::NoTarget : c == "atHome" ? SMCond::AtHome : c == "chance" ? SMCond::Chance
                                : c == "var" ? SMCond::Var : SMCond::Time;
                        tr.value = f(tj, "value", 0);
                        tr.var = tj.getStr("var");
                        o.states[k].trans.push_back(tr);
                    }
                }
                if (o.states.empty()) mode = AIMode::Idle;
            }
            o.aiP = {mode, f(bb, "speed", 60), f(bb, "chaseSpeed", 100), f(bb, "chaseRange", 160), f(bb, "gravity", 1100),
                     bb.getBool("turnAtLedges", true), -1, f(bb, "contactDamage", 1), f(bb, "knockback", 220),
                     bb.getBool("pathfinding", false), bb.getBool("needSight", false)};
            // targetType é resolvido depois que todos os tipos existem (ver init).
        } else if (ty == "health") {
            o.health = true;
            std::string tm = bb.getStr("team", "player");
            o.hp = {std::max(1.f, f(bb, "max", 3)), tm == "enemy" ? Team::Enemy : tm == "neutral" ? Team::Neutral : Team::Player,
                    f(bb, "invulnTime", 0.8f), bb.getBool("destroyOnDeath", true)};
        } else if (ty == "meleeAttack") {
            o.melee = true;
            o.mel = {f(bb, "damage", 1), f(bb, "range", 26), std::max(0.02f, f(bb, "duration", 0.18f)), f(bb, "cooldown", 0.35f),
                     std::max(1, std::min(3, bb.getInt("combo", 1))), std::max(0.05f, f(bb, "comboWindow", 0.6f)),
                     std::max(0.f, f(bb, "finisherMul", 1.6f))};
        } else if (ty == "rpgEnemy") {
            o.rpgEnemy = true;
            o.rpgE = {std::max(1.f, f(bb, "hp", 30)), f(bb, "atk", 6), f(bb, "def", 1), f(bb, "exp", 8), f(bb, "gold", 4),
                      bb.getBool("boss", false), bb.getBool("enrage", false), std::max(0.f, f(bb, "loot", 1))};
        } else if (ty == "enemyAbility") {
            AbilityP a;
            std::string k = bb.getStr("kind", "slam");
            a.kind = k == "charge" ? AbilityKind::Charge : k == "shoot" ? AbilityKind::Shoot : k == "summon" ? AbilityKind::Summon
                   : AbilityKind::Slam;
            a.cooldown = std::max(0.2f, f(bb, "cooldown", 6)); a.windup = std::max(0.f, f(bb, "windup", 0.8f));
            a.dmgMul = f(bb, "damageMul", 1.5f); a.radius = f(bb, "radius", 80); a.speed = f(bb, "speed", 400);
            a.spread = f(bb, "spread", 0.3f); a.range = f(bb, "range", 300); a.count = std::max(1, bb.getInt("count", 3));
            a.fxAnim = animIndex(bb.getStr("fx")); a.fxScale = f(bb, "fxScale", 1);
            o.abilities.push_back(a);
            o.abSummonIds.push_back(bb.getStr("summon"));
        } else if (ty == "cameraFollow") {
            o.camera = true;
            o.cam = {std::max(0.5f, f(bb, "smoothing", 8)), f(bb, "offsetY", -16)};
        } else if (ty == "solid") {
            o.solid = true;
        } else if (ty == "projectile") {
            o.projectile = true;
            std::string tm = bb.getStr("team", "auto");
            int team = tm == "player" ? (int)Team::Player : tm == "enemy" ? (int)Team::Enemy : tm == "neutral" ? (int)Team::Neutral : -1;
            o.proj = {f(bb, "speed", 320), f(bb, "gravity", 0), std::max(0.05f, f(bb, "lifetime", 2)), f(bb, "damage", 1), team,
                      bb.getBool("destroyOnHit", true), bb.getBool("destroyOnWall", true)};
        } else if (ty == "shooter") {
            o.shooter = true;
            ShooterP w;
            w.cooldown = std::max(0.05f, f(bb, "cooldown", 0.5f));
            w.offsetY = f(bb, "offsetY", 14);
            w.range = f(bb, "range", 240);
            w.input = inputFromName(bb.getStr("input", "action1"));
            w.projectileId = bb.getStr("projectile");
            w.name = bb.getStr("weapon");
            if (w.name.empty()) w.name = o.weapons.empty() ? "Arma" : "Arma " + std::to_string(o.weapons.size() + 1);
            w.magazine = std::max(0, bb.getInt("magazine", 0));
            w.reserve = std::max(-1, bb.getInt("reserve", -1));
            w.reloadTime = clampf(f(bb, "reloadTime", 1.2f), 0.f, 10.f);
            w.reloadInput = inputFromName(bb.getStr("reloadInput", "action1"));
            w.switchInput = inputFromName(bb.getStr("switchInput", "skill6"));
            w.owned = bb.getBool("owned", true);
            w.automatic = bb.getBool("automatic", false);
            o.weapons.push_back(w);
            o.shoot = o.weapons[0];
            // projectileType é resolvido em init (depende de todos os tipos).
        } else if (ty == "movingPlatform") {
            o.movingPlatform = true;
            o.plt = {f(bb, "dx", 96), f(bb, "dy", 0), std::max(1.f, f(bb, "speed", 50))};
        } else if (ty == "physics") {
            o.physics = true;
            o.phy.circle = bb.getStr("shape", "box") == "circle";
            o.phy.density = clampf(f(bb, "density", 1), 0.05f, 100.f);
            o.phy.friction = clampf(f(bb, "friction", 0.5f), 0.f, 2.f);
            o.phy.bounce = clampf(f(bb, "bounce", 0.1f), 0.f, 1.f);
            o.phy.gravity = clampf(f(bb, "gravity", 1), -5.f, 5.f);
            o.phy.damping = clampf(f(bb, "damping", 0.1f), 0.f, 20.f);
            o.phy.fixedRotation = bb.getBool("fixedRotation", false);
        } else if (ty == "light") {
            o.light = true;
            o.lightColor = Color::fromHex(bb.getStr("color", "#ffc070").c_str(), Color(1, 0.75f, 0.45f));
            o.lightRadius = std::max(8.f, f(bb, "radius", 5) * (float)tileSize);
            o.lightIntensity = std::max(0.f, f(bb, "intensity", 1.2f));
            o.lightFlicker = bb.getBool("flicker", false);
            o.lightShadows = bb.getBool("shadows", true);
        } else if (ty == "followPath") {
            o.followPath = true;
            o.fpath.path = bb.getStr("path");
            o.fpath.speed = std::max(1.f, f(bb, "speed", 60));
            o.fpath.wait = std::max(0.f, f(bb, "wait", 0));
            std::string md = bb.getStr("mode", "loop");
            o.fpath.mode = md == "pingpong" ? 1 : md == "once" ? 2 : 0;
        } else if (ty == "particles") {
            TypeRT::Emitter em;
            std::string pr = bb.getStr("preset", "fire");
            em.preset = pr == "smoke" ? ParticlePreset::Smoke : pr == "dust" ? ParticlePreset::Dust
                         : pr == "sparks" ? ParticlePreset::Sparks : pr == "rain" ? ParticlePreset::Rain
                         : pr == "snow" ? ParticlePreset::Snow : pr == "custom" ? ParticlePreset::Custom : ParticlePreset::Fire;
            std::string md = bb.getStr("mode", "continuous");
            em.mode = md == "onJump" ? EmitMode::OnJump : md == "onLand" ? EmitMode::OnLand
                       : md == "onWalk" ? EmitMode::OnWalk : EmitMode::Continuous;
            ParticleSpec s = particlePreset(em.preset);
            auto presetOf = [](const std::string& n) {
                return n == "smoke" ? (int)ParticlePreset::Smoke : n == "dust" ? (int)ParticlePreset::Dust
                       : n == "sparks" ? (int)ParticlePreset::Sparks : n == "fire" ? (int)ParticlePreset::Fire : -1;
            };
            float amount = std::max(0.f, f(bb, "amount", 1));
            s.rate *= amount;
            s.burst = std::max(1, (int)std::lround(s.burst * amount));
            float sz = std::max(0.05f, f(bb, "size", 1));
            s.size0 *= sz;
            s.size1 *= sz;
            if (em.preset == ParticlePreset::Custom) {
                s.c0 = Color::fromHex(bb.getStr("color", "#ffffff").c_str(), s.c0);
                s.c1 = Color::fromHex(bb.getStr("colorEnd", "#ffffff").c_str(), s.c1);
                s.c0.a = f(bb, "alpha", 1);
                s.c1.a = f(bb, "alphaEnd", 0);
                s.speedMin = f(bb, "speed", 40) * 0.6f;
                s.speedMax = f(bb, "speed", 40) * 1.4f;
                s.spread = f(bb, "spread", 30);
                s.lifeMin = std::max(0.05f, f(bb, "lifetime", 1) * 0.7f);
                s.lifeMax = std::max(0.05f, f(bb, "lifetime", 1) * 1.3f);
                s.az = -f(bb, "gravity", 0);
                s.size0 = f(bb, "sizeStart", 6) * sz;
                s.size1 = f(bb, "sizeEnd", 2) * sz;
                s.additive = bb.getBool("glow", false);
                s.rate = f(bb, "rate", 20) * amount;
            }
            // Comuns a todos: quicar no chão e paredes, atração para o jogador, efeito ao sumir, rastro.
            if (bb.getBool("collide", false)) s.bounce = clampf(f(bb, "bounce", 0.4f), 0.f, 1.f);
            s.attract = std::max(0.f, f(bb, "attract", 0));
            s.subPreset = presetOf(bb.getStr("onDeath"));
            if (bb.getBool("trail", false)) s.streak = true;
            if (em.preset == ParticlePreset::Custom) {
            } else if (!bb.getStr("color").empty()) {
                Color c = Color::fromHex(bb.getStr("color").c_str(), s.c0);
                s.c0 = Color(c.r, c.g, c.b, s.c0.a);
                s.c1 = Color(c.r * 0.8f, c.g * 0.8f, c.b * 0.8f, s.c1.a);
            }
            em.spec = s;
            o.emitters.push_back(em);
        } else if (ty == "ladder") {
            o.ladder = true;
            o.lad = {std::max(10.f, f(bb, "climbSpeed", 100))};
        }
        // Comportamentos "planejados" são ignorados pelo runtime.
    }
}

bool World::init(const Json& project, const std::string& dir, bool copy, std::string& err) {
    if (copy) {
        owned_ = project;
        proj_ = &owned_;
    } else {
        proj_ = &project;
    }
    dir_ = dir;
    const Json& p = *proj_;
    sheets.clear(); anims.clear(); types.clear();
    for (auto& s : p.get("sheets").items()) {
        SheetRT r;
        r.id = s.getStr("id");
        r.file = s.getStr("file");
        r.imgW = s.getInt("imgW");
        r.imgH = s.getInt("imgH");
        int w = 0, h = 0, n = 0;
        if (!r.file.empty() && stbi_info(joinPath(dir_, r.file).c_str(), &w, &h, &n)) { r.imgW = w; r.imgH = h; }
        r.frameW = std::max(1, s.getInt("frameW", 32));
        r.frameH = std::max(1, s.getInt("frameH", 32));
        if (r.imgW <= 0) r.imgW = r.frameW;
        if (r.imgH <= 0) r.imgH = r.frameH;
        r.cols = std::max(1, r.imgW / r.frameW);
        r.rows = std::max(1, r.imgH / r.frameH);
        r.tileCollision.assign((size_t)r.frameCount(), -1);
        for (auto& m : s.get("tileCollision").members()) {
            int idx = std::atoi(m.first.c_str());
            if (idx < 0 || idx >= r.frameCount()) continue;
            const std::string v = m.second.str("");
            r.tileCollision[(size_t)idx] = v == "solid" ? 1 : v == "oneWay" ? 2 : v == "none" ? 0 : -1;
        }
        for (auto& m : s.get("tileAnims").members()) {
            SheetRT::TileAnim ta;
            for (auto& fr : m.second.get("frames").items()) ta.frames.push_back(fr.integer());
            ta.fps = std::max(0.1f, (float)m.second.getNum("fps", 4));
            if (!ta.frames.empty()) r.tileAnims[std::atoi(m.first.c_str())] = ta;
        }
        sheets.push_back(r);
    }
    for (auto& a : p.get("animations").items()) {
        AnimRT r;
        r.id = a.getStr("id");
        r.sheet = sheetIndex(a.getStr("sheet"));
        for (auto& fr : a.get("frames").items()) r.frames.push_back(fr.integer());
        r.fps = std::max(0.1f, f(a, "fps", 8));
        r.loop = a.getBool("loop", true);
        anims.push_back(r);
    }
    skeletons.clear();
    for (auto& sk : p.get("skeletons").items()) {
        SkeletonRT r;
        r.id = sk.getStr("id");
        r.sheet = sheetIndex(sk.getStr("sheet"));
        const Json& bs = sk.get("bones");
        for (size_t i = 0; i < bs.size(); ++i) {
            const Json& b = bs[i];
            BoneRT o;
            o.name = b.getStr("name");
            o.parent = b.getInt("parent", -1);
            if (o.parent >= (int)i) o.parent = -1;   // pai precisa vir antes
            o.x = f(b, "x", 0); o.y = f(b, "y", 0); o.rot = f(b, "rot", 0);
            o.frame = b.getInt("frame", 0);
            o.px = f(b, "px", 0); o.py = f(b, "py", 0);
            o.z = b.getInt("z", (int)i);
            r.bones.push_back(o);
        }
        for (auto& a : sk.get("anims").items()) {
            SkelAnimRT an;
            an.id = a.getStr("id");
            an.name = a.getStr("name");
            an.length = std::max(0.05f, f(a, "length", 1));
            an.loop = a.getBool("loop", true);
            an.tracks.assign(r.bones.size(), {});
            for (auto& tr : a.get("tracks").items()) {
                int bi = tr.getInt("bone", -1);
                if (bi < 0 || bi >= (int)r.bones.size()) continue;
                for (auto& k : tr.get("keys").items())
                    an.tracks[(size_t)bi].push_back(BoneKey{f(k, "t", 0), f(k, "rot", 0), f(k, "x", 0), f(k, "y", 0)});
                std::sort(an.tracks[(size_t)bi].begin(), an.tracks[(size_t)bi].end(),
                          [](const BoneKey& x, const BoneKey& y) { return x.t < y.t; });
            }
            r.anims.push_back(an);
        }
        skeletons.push_back(r);
    }
    const Json& tl = p.get("objectTypes");
    types.resize(tl.size());
    for (size_t i = 0; i < tl.size(); ++i) compileType(tl[i], types[i]);
    for (size_t i = 0; i < tl.size(); ++i) {
        for (auto& b : tl[i].get("behaviors").items()) {
            if (b.getStr("type") == "enemyAI") types[i].aiP.targetType = typeIndex(b.getStr("targetType"));
        }
        for (auto& w : types[i].weapons) w.projectileType = typeIndex(w.projectileId);
        if (!types[i].weapons.empty()) types[i].shoot = types[i].weapons[0];
        for (size_t k = 0; k < types[i].abilities.size(); ++k)
            types[i].abilities[k].summonType = typeIndex(types[i].abSummonIds[k]);
        // Marca no minimapa: "auto" = jogador e inimigos; ou escolhida no tipo.
        std::string mm = tl[i].getStr("minimap", "auto");
        TypeRT& ty = types[i];
        ty.mapMark = mm == "player" ? 1 : mm == "enemy" ? 2 : mm == "item" ? 3 : mm == "goal" ? 4 : mm == "npc" ? 5
                   : mm == "hide" ? 0 : ty.isPlayer() ? 1 : ty.ai ? 2 : 0;
    }
    // RPG (opcional).
    {
        const Json& rj = p.get("rpg");
        rpg = RpgConfig();
        rpg.enabled = rj.getBool("enabled", false);
        for (auto& cj : rj.get("classes").items()) {
            RpgClass c;
            c.id = cj.getStr("id"); c.name = cj.getStr("name", c.id);
            c.hp = f(cj, "hp", 100); c.mp = f(cj, "mp", 40); c.atk = f(cj, "atk", 10); c.def = f(cj, "def", 3);
            c.crit = f(cj, "crit", 0.05f); c.hpLv = f(cj, "hpLv", 11); c.mpLv = f(cj, "mpLv", 4);
            c.atkLv = f(cj, "atkLv", 1.5f); c.defLv = f(cj, "defLv", 0.5f);
            for (auto& sl : cj.get("slots").items()) {
                std::vector<std::string> chain;
                if (sl.isArray()) for (auto& x : sl.items()) chain.push_back(x.str());
                else if (!sl.str().empty()) chain.push_back(sl.str());
                c.slots.push_back(chain);
            }
            rpg.classes.push_back(c);
        }
        if (rpg.classes.empty()) rpg.classes.push_back(RpgClass{"padrao", "Aventureiro"});
        rpg.expBase = f(rj, "expBase", 34); rpg.expPow = f(rj, "expPow", 1.27f);
        rpg.maxLevel = std::max(1, rj.getInt("maxLevel", 99));
        rpg.defWeight = f(rj, "defWeight", 0.9f); rpg.critMul = f(rj, "critMul", 2);
        rpg.lvPower = f(rj, "enemyPerLevel", 0.105f); rpg.hpPow = f(rj, "enemyHpPow", 1.42f);
        rpg.atkPow = f(rj, "enemyAtkPow", 1.32f); rpg.expPow2 = f(rj, "enemyExpPow", 1.15f);
        rpg.goldPow = f(rj, "enemyGoldPow", 1); rpg.goldItem = rj.getStr("goldItem", "ouro");
        rpg.mpRegen = f(rj, "mpRegen", 0.02f);
        rpg.choices = rj.getBool("levelChoices", false);
        rpg.choiceCount = std::max(1, std::min(4, rj.getInt("choiceCount", 3)));
        rpg.gemType = rj.getStr("gemType");
        {
            const Json& lj = rj.get("loot");
            rpg.loot.enabled = lj.getBool("enabled", false);
            rpg.loot.chance = clampf(f(lj, "chance", 0.03f), 0, 1);
            rpg.loot.dropType = lj.getStr("dropType");
            rpg.loot.autoEquip = lj.getBool("autoEquip", true);
            rpg.loot.rareSound = soundFile(lj.getStr("rareSound"));
        }
        rpg.levelUpSound = soundFile(rj.getStr("levelUpSound"));
        {
        }
        rpg.startSkills.clear();
        for (auto& s : rj.get("startSkills").items()) rpg.startSkills.push_back(s.str(""));
        rpg.passives.clear();
        for (auto& pj : rj.get("passives").items()) {
            PassiveDef pd;
            pd.id = pj.getStr("id"); pd.name = pj.getStr("name", pd.id); pd.desc = pj.getStr("description");
            pd.stat = pj.getStr("stat", "damage"); pd.icon = pj.getStr("icon");
            pd.amount = f(pj, "amount", 0.1f); pd.maxLevel = std::max(1, pj.getInt("maxLevel", 5));
            if (!pj.getStr("color").empty()) pd.color = Color::fromHex(pj.getStr("color").c_str(), pd.color);
            if (!pd.id.empty()) rpg.passives.push_back(pd);
        }
        if (state.cls.empty()) state.cls = rj.getStr("startClass", rpg.classes[0].id);
    }
    // Poderes.
    skills.clear();
    for (auto& sj : p.get("skills").items()) {
        SkillDef s;
        s.id = sj.getStr("id"); s.name = sj.getStr("name", s.id); s.cls = sj.getStr("class");
        std::string k = sj.getStr("kind", "slash");
        s.kind = k == "dash" ? SkillKind::Dash : k == "projectile" ? SkillKind::Projectile : k == "area" ? SkillKind::Area
               : k == "rain" ? SkillKind::Rain : k == "heal" ? SkillKind::Heal : k == "shield" ? SkillKind::Shield
               : k == "fury" ? SkillKind::Fury : k == "orbit" ? SkillKind::Orbit : k == "aura" ? SkillKind::Aura
               : k == "chain" ? SkillKind::Chain : SkillKind::Slash;
        s.mp = f(sj, "mp", 10); s.cooldown = f(sj, "cooldown", 3); s.dmgMul = f(sj, "damageMul", 1.5f);
        s.range = f(sj, "range", 60); s.radius = f(sj, "radius", 30); s.speed = f(sj, "speed", 300);
        s.duration = f(sj, "duration", 0.4f); s.heal = f(sj, "heal", 0.3f); s.knock = f(sj, "knockback", 160);
        s.spread = f(sj, "spread", 0.3f); s.fxScale = f(sj, "fxScale", 1);
        s.unlock = std::max(1, sj.getInt("unlockLevel", 1)); s.count = std::max(1, sj.getInt("count", 1));
        s.hits = std::max(1, sj.getInt("hits", 1)); s.pierce = sj.getBool("pierce", false);
        s.fxAnim = animIndex(sj.getStr("fx"));
        s.autoCast = sj.getBool("auto", false);
        s.maxLevel = std::max(1, sj.getInt("maxLevel", 5));
        s.lvDmg = f(sj, "levelDamage", 0.25f); s.lvCd = clampf(f(sj, "levelCooldown", 0.07f), 0, 0.5f);
        s.lvArea = f(sj, "levelArea", 0.1f); s.lvCount = std::max(0, sj.getInt("levelCount", 0));
        s.desc = sj.getStr("description"); s.icon = sj.getStr("icon");
        s.soundPath = soundFile(sj.getStr("sound"));
        if (!sj.getStr("color").empty()) s.color = Color::fromHex(sj.getStr("color").c_str(), s.color);
        skills.push_back(s);
    }
    // Modo escolhas: começa com os poderes iniciais (os manuais ocupam os primeiros botões).
    if (rpg.enabled && rpg.choices && state.skillLv.empty() && state.slots.empty())
        for (auto& id : rpg.startSkills)
            if (const SkillDef* s = skillById(id)) {
                state.skillLv[id] = 1;
                if (!s->autoCast && state.slots.size() < (size_t)kSkillSlots) state.slots.push_back(id);
            }
    // Raio revelado pelo minimapa "só o explorado" (elemento do HUD).
    for (auto& e : p.get("hud").get("elements").items())
        if (e.getStr("kind") == "minimap") revealRadius = clampf((float)e.getNum("reveal", 6), 1.f, 50.f);
    compileRules();
    // Scripts Lua (opcionais): só jogando (no editor o projeto muda a cada toque).
    scripts.reset();
    if (copy) {
        bool any = false;
        for (auto& s : proj_->get("scripts").items()) if (!s.getStr("code").empty()) any = true;
        if (any) {
            scripts = std::make_shared<ScriptHost>(*this);
            scripts->load(proj_->get("scripts"));
        }
    }
    err.clear();
    return true;
}

void World::compileRules() {
    rules_.clear();
    bpRuleJson_.clear();
    ++bpGen_;
    for (auto& e : proj_->get("events").items()) {
        if (!e.getBool("enabled", true)) continue;
        const std::string sc = e.getStr("scene");
        if (!sc.empty() && !sceneId.empty() && sc != sceneId) continue;
        addRule(e);
    }
    compileBlueprints();
}

void World::addRule(const Json& e) {
    {
        RuleRT r;
        r.json = &e;
        const Json& tr = e.get("trigger");
        const std::string ty = tr.getStr("type");
        if (ty == "start") r.kind = TriggerKind::Start;
        else if (ty == "everyFrame") r.kind = TriggerKind::EveryFrame;
        else if (ty == "collision") {
            r.kind = TriggerKind::Collision;
            auto ref = [&](const std::string& v, int& type, std::string& group) {
                if (v.compare(0, 6, "grupo:") == 0) group = v.substr(6);
                else type = typeIndex(v);
            };
            ref(tr.getStr("a"), r.typeA, r.groupA);
            ref(tr.getStr("b"), r.typeB, r.groupB);
        } else if (ty == "exitArea" || ty == "inArea") {
            r.kind = ty == "exitArea" ? TriggerKind::ExitArea : TriggerKind::InArea;
            std::string a = tr.getStr("area");
            if (a.compare(0, 6, "grupo:") == 0) r.groupB = a.substr(6);
            else r.typeB = typeIndex(a);
        } else if (ty == "signal") {
            r.kind = TriggerKind::Signal;
            r.str = tr.getStr("signal");
        } else if (ty == "button") {
            r.kind = TriggerKind::Button;
            r.input = inputFromName(tr.getStr("input"));
        } else if (ty == "timer") {
            r.kind = TriggerKind::Timer;
            r.seconds = std::max(0.05f, f(tr, "seconds", 1));
        } else if (ty == "death") {
            r.kind = TriggerKind::Death;
            r.typeA = typeIndex(tr.getStr("object"));
        } else if (ty == "enterArea") {
            r.kind = TriggerKind::EnterArea;
            std::string a = tr.getStr("area");
            if (a.compare(0, 6, "grupo:") == 0) r.groupB = a.substr(6);
            else r.typeB = typeIndex(a);
        } else if (ty == "animationEnd") {
            r.kind = TriggerKind::AnimationEnd;
            r.typeA = typeIndex(tr.getStr("object"));
            r.str = tr.getStr("state", "");
        } else if (ty == "useItem") {
            r.kind = TriggerKind::UseItem;
            r.str = tr.getStr("item");
        } else if (ty == "levelUp") {
            r.kind = TriggerKind::LevelUp;
        } else if (ty == "questDone") {
            r.kind = TriggerKind::QuestDone;
            r.str = tr.getStr("quest");
        } else if (ty == "stateEnter") {
            r.kind = TriggerKind::StateEnter;
            r.typeA = typeIndex(tr.getStr("object"));
            r.str = tr.getStr("state");
        } else if (ty == "dialogChoice") {
            r.kind = TriggerKind::DialogChoice;
            r.str = tr.getStr("dialog");
            r.number = tr.getInt("choice", 0);
        }
        if (r.kind != TriggerKind::Unknown) rules_.push_back(r);
    }
}

Instance World::makeInstance(const Json& j) {
    Instance in;
    in.uid = j.getInt("uid");
    in.type = typeIndex(j.getStr("type"));
    in.layer = std::max(0, layerIndex(j.getStr("layer")));
    in.x = f(j, "x", 0);
    in.y = f(j, "y", 0);
    in.z = f(j, "z", 0);
    in.facingLeft = j.getBool("flip", false);
    in.heading = f(j, "yaw", 0);   // 3D: para onde o objeto está virado (graus; 0 = frente do modelo para o sul)
    if (in.type >= 0) {
        const TypeRT& t = types[(size_t)in.type];
        in.vars = t.vars;
        if (t.health) in.hp = in.maxHp = t.hp.max;
        initWeapons(in, t);
        if (rpg.enabled && t.rpgEnemy) {
            // Atributos no nível da fase (ou no nível da instância, se tiver a variável "nivel").
            int lv = sceneLevel;
            for (auto& m : j.get("vars").members()) if (m.first == "nivel") lv = std::max(1, (int)m.second.num());
            float pw = 1.f + (lv - 1) * rpg.lvPower;
            in.hp = in.maxHp = t.rpgE.hp * std::pow(pw, rpg.hpPow);
            in.rpgAtk = t.rpgE.atk * std::pow(pw, rpg.atkPow);
            in.rpgDef = t.rpgE.def * std::sqrt(pw);
            in.rpgExp = t.rpgE.exp * std::pow(pw, rpg.expPow2);
            in.rpgGold = t.rpgE.gold * std::pow(pw, rpg.goldPow);
        } else if (rpg.enabled && t.isPlayer()) {
            in.hp = in.maxHp = rpgStats().maxHp;
        }
    }
    for (auto& m : j.get("vars").members()) in.vars[m.first] = m.second.num();
    in.rot = f(j, "rot", 0);
    in.parentUid = j.getInt("parent", 0);   // offset calculado ao carregar a fase (attach)
    if (const Json& jt = j.get("joint"); jt.isObject()) {
        std::string k = jt.getStr("kind");
        in.jointKind = k == "hinge" ? 1 : k == "rod" ? 2 : k == "rope" ? 3 : k == "spring" ? 4 : 0;
        in.jointTo = jt.getInt("to", 0);
        in.jointAx = f(jt, "ax", 0);
        in.jointAy = f(jt, "ay", 0);
        in.jointLen = std::max(0.f, f(jt, "length", 0));
        in.jointStiff = clampf(f(jt, "stiffness", 30), 1.f, 400.f);
        // Preso no lugar: o ponto fixo é onde a âncora começa (dobradiça) ou "comprimento" acima dela.
        float cx = in.x + in.jointAx, cy = in.y - (in.type >= 0 ? types[(size_t)in.type].h * 0.5f : 0) + in.jointAy;
        in.jointWx = cx;
        in.jointWy = in.jointKind == 1 ? cy : cy - in.jointLen;
    }
    in.aiDir = in.facingLeft ? -1 : 1;
    in.ox = in.x;
    in.oy = in.y;
    // Espalha o recálculo de caminho dos inimigos em quadros diferentes (evita picos).
    in.pathTimer = (float)(in.uid % 24) * (0.4f / 24.f);
    return in;
}

bool World::loadScene(const std::string& id, std::string& err) {
    // Munição do jogador: recomeçar a mesma fase volta à que tinha ao entrar nela.
    if (weaponsEntryValid_ && id == sceneId) {
        state.weapons = weaponsEntry_;
        state.weapon = weaponEntry_;
    } else {
        weaponsEntry_ = state.weapons;
        weaponEntry_ = state.weapon;
    }
    weaponsEntryValid_ = true;
    ++sceneSerial;
    particles.clear();
    paths.clear();
    tweens.clear();
    explored.clear();
    ++exploredRev;
    skillFx.clear();
    decals.clear();
    hordeTime = 0; hordeAcc_ = 0; eliteAcc_ = 0; kills = 0; spawnUid_ = 0;
    crowdHead_.clear();
    crowdNext_.clear();
    for (auto& pa : proj_->get("paths").items()) {
        if (!pa.getStr("scene").empty() && pa.getStr("scene") != id) continue;
        PathRT pr;
        pr.id = pa.getStr("id");
        pr.name = pa.getStr("name");
        pr.loop = pa.getBool("loop", false);
        for (auto& pt : pa.get("points").items())
            if (pt.size() >= 2) pr.points.push_back(Vec2{(float)pt[0].num(), (float)pt[1].num()});
        pr.ctrl = pr.points;
        pr.curve = pa.getBool("curve", false);
        // Curva: Catmull-Rom passando por todos os pontos, 10 pedacinhos por trecho.
        if (pr.curve && pr.ctrl.size() >= 3) {
            const std::vector<Vec2>& c = pr.ctrl;
            size_t n = c.size(), segs = pr.loop ? n : n - 1;
            auto P = [&](long i) {
                if (pr.loop) return c[(size_t)((i % (long)n + (long)n) % (long)n)];
                return c[(size_t)std::max(0L, std::min((long)n - 1, i))];
            };
            std::vector<Vec2> out;
            for (size_t i = 0; i < segs; ++i) {
                Vec2 p0 = P((long)i - 1), p1 = P((long)i), p2 = P((long)i + 1), p3 = P((long)i + 2);
                for (int k = 0; k < 10; ++k) {
                    float t = k / 10.f, t2 = t * t, t3 = t2 * t;
                    auto cr = [&](float a, float b, float cc, float d) {
                        return 0.5f * (2 * b + (-a + cc) * t + (2 * a - 5 * b + 4 * cc - d) * t2 + (-a + 3 * b - 3 * cc + d) * t3);
                    };
                    out.push_back(Vec2{cr(p0.x, p1.x, p2.x, p3.x), cr(p0.y, p1.y, p2.y, p3.y)});
                }
            }
            if (!pr.loop) out.push_back(c.back());
            pr.points = out;
        }
        paths.push_back(std::move(pr));
    }
    const Json* s = findById(proj_->get("scenes"), id);
    if (!s) { err = "Fase não encontrada: " + id; return false; }
    sceneId = id;
    sceneName = s->getStr("name");
    cols = std::max(1, s->getInt("cols", 40));
    rows = std::max(1, s->getInt("rows", 12));
    tileSize = std::max(4, s->getInt("tileSize", 32));
    bgColor = Color::fromHex(s->getStr("bgColor", "#6ec6ff").c_str(), Color(0.43f, 0.78f, 1.f));
    viewHeight = std::max(32.f, f(*s, "viewHeight", (float)tileSize * 9));
    iso = s->getStr("projection", "ortho") == "iso";
    is3d = s->getStr("projection", "ortho") == "3d";
    loadPostFx(*s);
    {
        const Json& c3 = s->get("camera3d");
        cam3d.yaw = f(c3, "yaw", 0);
        cam3d.pitch = clampf(f(c3, "pitch", 50), 5, 89);
        cam3d.distance = std::max(16.f, f(c3, "distance", 7) * tileSize);
        cam3d.fov = clampf(f(c3, "fov", 60), 20, 110);
        cam3d.target = to3D(cols * tileSize * 0.5f, rows * tileSize * 0.5f, 0);
        cam3d.firstPerson = is3d && c3.getStr("mode", "orbit") == "firstPerson";
        cam3d.look = 0;
        cam3d.bob = 0;
        cam3d.sensitivity = clampf(f(c3, "sensitivity", 1), 0.1f, 5);
        cam3d.eyeHeight = clampf(f(c3, "eyeHeight", 0.6f), 0.1f, 4);
        const Json& lj = s->get("lighting");
        light3d = Light3D();
        light3d.sunYaw = f(lj, "sunYaw", 135);
        light3d.sunPitch = clampf(f(lj, "sunPitch", 50), 5, 90);
        light3d.sunIntensity = std::max(0.f, f(lj, "sunIntensity", 0.65f));
        light3d.ambient = std::max(0.f, f(lj, "ambient", 0.5f));
        light3d.sunColor = Color::fromHex(lj.getStr("sunColor", "#fff5e0").c_str(), light3d.sunColor);
        light3d.ambientColor = Color::fromHex(lj.getStr("ambientColor", "#f2f7ff").c_str(), light3d.ambientColor);
        light3d.shadows = lj.getBool("shadows", true);
        light3d.pointShadows = lj.getBool("pointShadows", true);
        light3d.reflections = lj.getBool("reflections", true);
        light3d.ao = clampf(f(lj, "ao", 0.6f), 0.f, 1.f);
        light3d.sky = lj.getBool("sky", true);
        light3d.skyTop = Color::fromHex(lj.getStr("skyTop", "#5a9af2").c_str(), light3d.skyTop);
        light3d.skyHorizon = Color::fromHex(lj.getStr("skyHorizon", "#c0def9").c_str(), light3d.skyHorizon);
        light3d.fogStart = std::max(0.f, f(lj, "fogStart", 0));
        light3d.fogEnd = std::max(0.f, f(lj, "fogEnd", 0));
        light3d.hemisphere = lj.getBool("hemisphere", false);
        light3d.groundColor = Color::fromHex(lj.getStr("groundColor", "#8c7359").c_str(), light3d.groundColor);
        light3d.godRays = clampf(f(lj, "godRays", 0), 0.f, 1.f);
        light3d.drawDistance = std::max(0.f, f(lj, "drawDistance", 0));
    }
    zoom = zoomTarget = 1;
    zoomRate = 0;
    sceneLevel = std::max(1, s->getInt("level", 1));
    music.clear();
    const Json* m = findById(proj_->get("sounds"), s->getStr("music"));
    if (m && !m->getStr("file").empty()) music = joinPath(dir_, m->getStr("file"));

    layers.clear();
    for (auto& l : s->get("layers").items()) {
        LayerRT r;
        r.id = l.getStr("id");
        r.name = l.getStr("name");
        const std::string k = l.getStr("kind", "tiles");
        r.kind = k == "objects" ? LayerKind::Objects : k == "image" ? LayerKind::Image : LayerKind::Tiles;
        r.visible = l.getBool("visible", true);
        r.parallaxX = f(l, "parallaxX", 1);
        r.parallaxY = f(l, "parallaxY", 1);
        r.opacity = clampf(f(l, "opacity", 1), 0, 1);
        if (r.kind == LayerKind::Tiles) {
            r.sheet = sheetIndex(l.getStr("tileset"));
            r.solid = l.getBool("solid", false);
            r.oneWay = l.getBool("oneWay", false);
            r.height3d = f(l, "height3d", r.solid ? 1.f : 0.f) * tileSize;
            r.elevation3d = f(l, "elevation3d", 0) * tileSize;
            r.water = l.getBool("water", false);
            r.waterSlow = clampf((float)l.getNum("waterSlow", 0.7), 0.1f, 1.f);
            r.terrain = l.getBool("terrain", false);
            r.waterDepth = std::max(0.f, f(l, "waterDepth", 1.5f));
            r.waterColor = Color::fromHex(l.getStr("waterColor", "#10384f").c_str(), r.waterColor);
            r.caustics = l.getBool("caustics", true);
            r.tiles.assign((size_t)(cols * rows), -1);
            // Tabela de colisão por tile: padrão da camada, sobrescrito pelo tileset.
            int8_t def = !r.solid ? 0 : (r.oneWay ? 2 : 1);
            size_t n = r.sheet >= 0 ? (size_t)sheets[(size_t)r.sheet].frameCount() : 0;
            r.collision.assign(n, def);
            for (size_t i = 0; i < n; ++i) {
                int8_t o = sheets[(size_t)r.sheet].tileCollision[i];
                if (o >= 0) r.collision[i] = o;
            }
            const Json& t = l.get("tiles");
            for (size_t i = 0; i < t.size() && i < r.tiles.size(); ++i) r.tiles[i] = t[i].integer(-1);
        } else if (r.kind == LayerKind::Image) {
            r.sheet = sheetIndex(l.getStr("sheet"));
            r.repeatX = l.getBool("repeatX", true);
            r.repeatY = l.getBool("repeatY", false);
            r.offsetX = f(l, "offsetX", 0);
            r.offsetY = f(l, "offsetY", 0);
            r.imageScale = std::max(0.01f, f(l, "scale", 1));
        } else {
            r.ySort = l.getBool("ySort", false);
        }
        layers.push_back(r);
    }
    // Alturas do chão para fases 3D.
    cellTop3d.assign((size_t)(cols * rows), 0.f);
    solidTop3d.assign((size_t)(cols * rows), 0.f);
    solidBottom3d.assign((size_t)(cols * rows), 0.f);
    stepUp3d = tileSize * 0.34f;
    // Relevo: alturas dos cantos (em tiles no projeto) e células cobertas por camadas de relevo.
    terrainH.assign((size_t)((cols + 1) * (rows + 1)), 0.f);
    terrainCell.assign((size_t)(cols * rows), 0);
    flatCell.assign((size_t)(cols * rows), 0);
    hasTerrain = false;
    {
        const Json& th = s->get("terrain").get("heights");
        if (th.size() == terrainH.size())
            for (size_t i = 0; i < terrainH.size(); ++i) terrainH[i] = (float)th[i].num() * tileSize;
    }
    if (is3d) {
        for (auto& l : layers) {
            if (l.kind != LayerKind::Tiles || !l.terrain) continue;
            for (size_t i = 0; i < l.tiles.size(); ++i) if (l.tiles[i] >= 0) { terrainCell[i] = 1; hasTerrain = true; }
        }
        for (auto& l : layers) {
            if (l.kind != LayerKind::Tiles || l.water || l.terrain) continue;   // água: quem anda passa por dentro (molha os pés)
            for (size_t i = 0; i < l.tiles.size(); ++i) {
                if (l.tiles[i] < 0) continue;
                float top = l.elevation3d + std::max(0.f, l.height3d);
                cellTop3d[i] = flatCell[i] ? std::max(cellTop3d[i], top) : top;
                flatCell[i] = 1;
                if (l.solid && l.height3d > 0 && top > solidTop3d[i]) { solidTop3d[i] = top; solidBottom3d[i] = l.elevation3d; }
            }
        }
    }
    instances.clear();
    forgetPlayerIndex();
    pathWalls_.clear();
    phys_ = phys::World();
    jointImpulse_.clear();
    for (auto& j : s->get("instances").items()) {
        if (j.has("prefab") && !j.has("type")) { addPrefabParts(j); continue; }
        Instance in = makeInstance(j);
        if (in.type >= 0) instances.push_back(in);
    }
    // Objetos presos em outro (filhos): guardam a distância até o pai como está no editor.
    for (size_t k = 0; k < instances.size(); ++k)
        if (instances[k].parentUid) {
            int pu = instances[k].parentUid;
            instances[k].parentUid = 0;
            for (size_t q = 0; q < instances.size(); ++q) if (instances[q].uid == pu && q != k) { attach((int)k, (int)q); break; }
        }
    // Instâncias apontando para camadas que não são de objetos vão para a primeira camada de objetos.
    int firstObj = -1;
    for (size_t i = 0; i < layers.size(); ++i) if (layers[i].kind == LayerKind::Objects) { firstObj = (int)i; break; }
    for (auto& in : instances)
        if (in.layer >= (int)layers.size() || layers[(size_t)in.layer].kind != LayerKind::Objects)
            in.layer = firstObj >= 0 ? firstObj : 0;

    // Em 3D, quem se move começa apoiado no chão sob ele (ex.: herói colocado em cima de um bloco).
    if (is3d) {
        for (auto& in : instances) {
            const TypeRT& t = types[(size_t)in.type];
            if (t.moves() && !t.projectile) in.z = std::max(in.z, groundUnder(in.box(t), 1e9f));
            else if (t.physics) in.z += groundUnder(in.box(t), 1e9f);   // física 3D: altura própria a partir do chão
        }
    }
    compileRules();
    contacts_.clear();
    areaInside_.clear();
    timelines.clear();
    signalQueue_.clear();
    animEnds_.clear();
    oneWayRects_.clear();
    pending_.clear();
    deathQueue_.clear();
    started_ = false;
    accumulator_ = 0;
    slowTime = freezeTime = 0;
    shakeTime = 0;
    pendingScene_.clear();
    pendingRestart_ = false;
    pendingTransition_.clear();
    snapCamera();
    err.clear();
    return true;
}

void World::sceneAssets(std::vector<std::string>& images, std::vector<std::string>& models) const {
    std::vector<char> useSheet(sheets.size(), 0), useType(types.size(), 0);
    auto sheet = [&](int s) { if (s >= 0 && s < (int)sheets.size()) useSheet[(size_t)s] = 1; };
    for (auto& l : layers) sheet(l.sheet);
    std::vector<int> todo;
    auto type = [&](int t) { if (t >= 0 && t < (int)types.size() && !useType[(size_t)t]) { useType[(size_t)t] = 1; todo.push_back(t); } };
    for (auto& in : instances) type(in.type);
    for (auto& in : pending_) type(in.type);
    while (!todo.empty()) {
        const TypeRT& t = types[(size_t)todo.back()];
        todo.pop_back();
        sheet(t.sheet);
        for (int a : t.anims) if (a >= 0 && a < (int)anims.size()) sheet(anims[(size_t)a].sheet);
        for (auto& w : t.weapons) type(w.projectileType);
        for (auto& ab : t.abilities) type(ab.summonType);
        if (!t.modelPath.empty()) models.push_back(t.modelPath);
    }
    for (size_t i = 0; i < sheets.size(); ++i)
        if (useSheet[i] && !sheets[i].file.empty()) images.push_back(joinPath(dir_, sheets[i].file));
}

// ------------------------------------------------------------------ animação por ossos

// Giro e deslocamento locais de cada osso numa animação e instante (sem os pais).
static void skelLocal(const SkeletonRT& sk, const SkelAnimRT* an, float time, std::vector<BoneKey>& out) {
    out.resize(sk.bones.size());
    float tt = 0;
    if (an) tt = an->loop ? std::fmod(time, an->length) : std::min(time, an->length);
    for (size_t i = 0; i < sk.bones.size(); ++i) {
        const BoneRT& b = sk.bones[i];
        BoneKey r{0, b.rot, b.x, b.y};
        if (an && !an->tracks[i].empty()) {
            const std::vector<BoneKey>& ks = an->tracks[i];
            BoneKey k;
            if (tt <= ks.front().t) k = ks.front();
            else if (tt >= ks.back().t) {
                if (an->loop && ks.size() > 1) {
                    float span = an->length - ks.back().t + ks.front().t, u = span > 1e-4f ? (tt - ks.back().t) / span : 0;
                    k = BoneKey{0, ks.back().rot + (ks.front().rot - ks.back().rot) * u, ks.back().x + (ks.front().x - ks.back().x) * u,
                                ks.back().y + (ks.front().y - ks.back().y) * u};
                } else k = ks.back();
            } else {
                size_t j = 1;
                while (j < ks.size() && ks[j].t < tt) ++j;
                const BoneKey& a = ks[j - 1];
                const BoneKey& c = ks[j];
                float u = (tt - a.t) / std::max(1e-4f, c.t - a.t);
                u = u * u * (3 - 2 * u);
                k = BoneKey{0, a.rot + (c.rot - a.rot) * u, a.x + (c.x - a.x) * u, a.y + (c.y - a.y) * u};
            }
            r.rot += k.rot; r.x += k.x; r.y += k.y;
        }
        out[i] = r;
    }
}

static int skelAnimFor(const TypeRT& t, const SkeletonRT& sk, AnimState s) {
    int ai = t.skelAnims[(int)s];
    if (ai < 0 && s == AnimState::Fall) ai = t.skelAnims[(int)AnimState::Jump];
    if (ai < 0) ai = t.skelAnims[(int)AnimState::Idle];
    if (ai < 0 && !sk.anims.empty()) ai = 0;   // sem escolha: a primeira animação
    return ai;
}

void World::skeletonPose(const Instance& in, std::vector<BonePose>& out) const {
    out.clear();
    const TypeRT& t = types[(size_t)in.type];
    if (t.skeleton < 0) return;
    const SkeletonRT& sk = skeletons[(size_t)t.skeleton];
    int ai = skelAnimFor(t, sk, in.state);
    float time = previewClock ? this->time : in.stateTime;
    static thread_local std::vector<BoneKey> cur, prev;
    skelLocal(sk, ai >= 0 ? &sk.anims[(size_t)ai] : nullptr, time, cur);
    // Mistura: nos primeiros 0,15 s de um estado novo, a pose sai suave da anterior (sem "pulo" de pose).
    const float kBlend = 0.15f;
    if (!previewClock && in.blendTime < kBlend && in.prevState != in.state) {
        int pa = skelAnimFor(t, sk, in.prevState);
        if (pa != ai) {
            skelLocal(sk, pa >= 0 ? &sk.anims[(size_t)pa] : nullptr, in.prevStateTime + in.blendTime, prev);
            float w = in.blendTime / kBlend;
            w = w * w * (3 - 2 * w);
            for (size_t i = 0; i < cur.size(); ++i) {
                cur[i].rot = prev[i].rot + (cur[i].rot - prev[i].rot) * w;
                cur[i].x = prev[i].x + (cur[i].x - prev[i].x) * w;
                cur[i].y = prev[i].y + (cur[i].y - prev[i].y) * w;
            }
        }
    }
    const float d2r = 3.14159265f / 180.f;
    const float sc = t.skelScale;
    const float dir = in.facingLeft ? -1.f : 1.f;
    out.resize(sk.bones.size());
    for (size_t i = 0; i < sk.bones.size(); ++i) {
        const BoneRT& b = sk.bones[i];
        float r = cur[i].rot * d2r * dir, bx = cur[i].x, by = cur[i].y;
        BonePose p;
        if (b.parent < 0) {
            p.x = bx * sc * dir;
            p.y = by * sc;
            p.rot = r;
        } else {
            const BonePose& pp = out[(size_t)b.parent];
            float c = std::cos(pp.rot), s = std::sin(pp.rot), lx = bx * sc * dir, ly = by * sc;
            p.x = pp.x + c * lx - s * ly;
            p.y = pp.y + s * lx + c * ly;
            p.rot = pp.rot + r;
        }
        out[i] = p;
    }
}

// ------------------------------------------------------------------ som e idiomas

void World::setBus(int b, float v, float seconds) {
    if (b < 0 || b > 2) return;
    v = clampf(v, 0.f, 1.f);
    busFades_.erase(std::remove_if(busFades_.begin(), busFades_.end(), [&](const BusFade& f) { return f.bus == b; }),
                    busFades_.end());
    if (seconds <= 0.001f) { bus[b] = v; return; }
    busFades_.push_back(BusFade{b, bus[b], v, 0, seconds});
}

std::string World::tr(const std::string& text) const {
    if (text.empty() || language.empty() || !proj_) return text;
    const Json& t = proj_->get("translations");
    if (!t.isObject()) return text;
    // Pela chave (texto "@chave") ou pelo próprio texto no idioma de origem.
    std::string key = text[0] == '@' ? text.substr(1) : text;
    const Json& e = t.get(key);
    if (!e.isObject()) return text;
    std::string v = e.getStr(language);
    return v.empty() ? (text[0] == '@' ? e.getStr(proj_->get("settings").getStr("sourceLanguage", "pt"), key) : text) : v;
}

// ------------------------------------------------------------------ linhas do tempo

int easeFromName(const std::string& n);
float easeValue(int ease, float t);

void World::playTimeline(const std::string& id, int target, int self) {
    const Json& tls = proj_->get("timelines");
    int ti = indexById(tls, id);
    if (ti < 0) return;
    TimelinePlay p;
    p.timeline = ti;
    p.self = self;
    if (target >= 0) {
        const Instance& in = instances[(size_t)target];
        p.uid = in.uid;
        p.baseX = in.x; p.baseY = in.y; p.baseRot = in.rot;
        // A mesma linha do tempo no mesmo objeto recomeça (não acumula).
        timelines.erase(std::remove_if(timelines.begin(), timelines.end(),
                                       [&](const TimelinePlay& o) { return o.timeline == ti && o.uid == p.uid; }), timelines.end());
    }
    timelines.push_back(p);
}

void World::updateTimelines(float dt) {
    const Json& tls = proj_->get("timelines");
    for (size_t k = 0; k < timelines.size();) {
        TimelinePlay& p = timelines[k];
        if (p.timeline < 0 || (size_t)p.timeline >= tls.size()) { timelines.erase(timelines.begin() + (long)k); continue; }
        const Json& tl = tls[(size_t)p.timeline];
        float len = std::max(0.01f, (float)tl.getNum("length", 1));
        bool loop = tl.getBool("loop", false);
        p.t += dt;
        Instance* in = p.uid ? findInstance(p.uid) : nullptr;
        if (p.uid && (!in || in->dead)) { timelines.erase(timelines.begin() + (long)k); continue; }
        int selfIdx = in ? (int)(in - instances.data()) : p.self;
        // Eventos (ações) no tempo marcado.
        const Json& evs = tl.get("events");
        while (p.nextEvent < evs.size() && evs[p.nextEvent].getNum("t", 0) <= p.t) {
            for (auto& a : evs[p.nextEvent].get("actions").items()) runAction(a, selfIdx, -1);
            ++p.nextEvent;
            in = p.uid ? findInstance(p.uid) : nullptr;   // a ação pode ter criado objetos (lista realocada)
        }
        float t = std::min(p.t, len);
        for (auto& tr : tl.get("tracks").items()) {
            const Json& keys = tr.get("keys");
            if (keys.size() == 0) continue;
            // Valor no tempo t: entre dois quadros-chave, com a curva (ease) do quadro de chegada.
            float v;
            if (t <= keys[0].getNum("t", 0)) v = (float)keys[0].getNum("v", 0);
            else if (t >= keys[keys.size() - 1].getNum("t", 0)) v = (float)keys[keys.size() - 1].getNum("v", 0);
            else {
                size_t j = 1;
                while (j < keys.size() && keys[j].getNum("t", 0) < t) ++j;
                const Json& a = keys[j - 1];
                const Json& b = keys[j];
                float u = (t - (float)a.getNum("t")) / std::max(1e-4f, (float)(b.getNum("t") - a.getNum("t")));
                u = easeValue(easeFromName(b.getStr("ease", "inOut")), u);
                v = (float)a.getNum("v") + ((float)b.getNum("v") - (float)a.getNum("v")) * u;
            }
            std::string prop = tr.getStr("prop");
            if (prop == "zoom") { zoom = zoomTarget = clampf(v, 0.25f, 4.f); zoomRate = 0; continue; }
            if (!in) continue;
            if (prop == "x") in->x = p.baseX + v * tileSize;                // tiles a partir de onde começou
            else if (prop == "y") in->y = p.baseY + v * tileSize;
            else if (prop == "rot") in->rot = p.baseRot + v;                // graus somados
            else if (prop == "scale") in->look = std::max(0.f, v);          // 1 = normal
            else if (prop == "alpha") in->alpha = clampf(v, 0.f, 1.f);
            else if (prop == "z") in->z = v * tileSize;
        }
        if (p.t >= len) {
            if (loop) { p.t = std::fmod(p.t, len); p.nextEvent = 0; }
            else { timelines.erase(timelines.begin() + (long)k); continue; }
        }
        ++k;
    }
}

// ------------------------------------------------------------------ grupos, camadas, sinais, raios, filhos

bool World::inGroup(int typeIdx, const std::string& group) const {
    if (typeIdx < 0 || group.empty()) return false;
    for (const std::string& g : types[(size_t)typeIdx].groups) if (g == group) return true;
    return false;
}

bool World::collides(int a, int b) const {
    if (a < 0 || b < 0) return true;
    const TypeRT& A = types[(size_t)a];
    const TypeRT& B = types[(size_t)b];
    return (A.colMask & B.colLayer) && (B.colMask & A.colLayer);
}

void World::emitSignal(const std::string& name, int from) {
    if (signalQueue_.size() < 256) signalQueue_.push_back({name, from});
}

bool World::raycast(float x, float y, float dx, float dy, float len, const std::string& what, int self, int* hit,
                    float* dist) const {
    float l = std::sqrt(dx * dx + dy * dy);
    if (l < 1e-6f || len <= 0) return false;
    dx /= l; dy /= l;
    const float stepLen = std::max(2.f, tileSize * 0.125f);
    std::string group = what.compare(0, 6, "group:") == 0 ? what.substr(6) : "";
    for (float s = 0; s <= len; s += stepLen) {
        float px = x + dx * s, py = y + dy * s;
        int c = (int)std::floor(px / tileSize), r = (int)std::floor(py / tileSize);
        bool ow = false;
        bool wall = tileSolidAt(c, r, &ow) && !ow;
        if (!wall)
            for (size_t i = 0; i < solidRects_.size(); ++i)
                if ((int)solidOwners_[i] != self && solidRects_[i].contains(px, py)) { wall = true; break; }
        if (wall) {
            if (dist) *dist = s;
            return what == "wall" || what == "ground";   // bateu numa parede antes de achar o que procurava
        }
        if (what == "wall" || what == "ground") continue;
        for (size_t i = 0; i < instances.size(); ++i) {
            const Instance& in = instances[i];
            if ((int)i == self || in.dead) continue;
            const TypeRT& t = types[(size_t)in.type];
            bool want = what == "object" || (what == "player" && t.isPlayer()) || (!group.empty() && inGroup(in.type, group));
            if (!want || !in.box(t).contains(px, py)) continue;
            if (hit) *hit = (int)i;
            if (dist) *dist = s;
            return true;
        }
    }
    return false;
}

void World::attach(int child, int parent) {
    Instance& c = instances[(size_t)child];
    const Instance& p = instances[(size_t)parent];
    c.parentUid = p.uid;
    c.parentDx = (c.x - p.x) * (p.facingLeft ? -1.f : 1.f);
    c.parentDy = c.y - p.y;
    c.parentDz = c.z - p.z;
}

void World::updateAttached() {
    for (Instance& c : instances) {
        if (!c.parentUid || c.dead) continue;
        const Instance* p = nullptr;
        for (const Instance& q : instances) if (q.uid == c.parentUid) { p = &q; break; }
        if (!p || p->dead) {   // o pai sumiu: o filho some junto (como na Godot)
            c.dead = true;
            continue;
        }
        float dir = p->facingLeft ? -1.f : 1.f;
        c.x = p->x + c.parentDx * dir;
        c.y = p->y + c.parentDy;
        c.z = p->z + c.parentDz;
        c.facingLeft = p->facingLeft;
        c.vx = p->vx;
        c.vy = p->vy;
    }
}

// ------------------------------------------------------------------ telas de interface

void World::showScreen(const std::string& id, bool on) {
    const Json* sc = findById(proj_->get("uiScreens"), id);
    if (!sc) return;
    auto it = std::find(openScreens.begin(), openScreens.end(), id);
    if (on && it == openScreens.end()) openScreens.push_back(id);
    if (!on && it != openScreens.end()) openScreens.erase(it);
    // Tela que pausa (menu, loja, mapa): o jogo para enquanto alguma delas estiver aberta.
    if (sc->getBool("modal", false)) {
        bool anyModal = false;
        for (auto& o : openScreens)
            if (const Json* s2 = findById(proj_->get("uiScreens"), o)) anyModal = anyModal || s2->getBool("modal", false);
        paused = anyModal;
    }
}

bool World::runUiButton(const std::string& screen, int widget) {
    if (std::find(openScreens.begin(), openScreens.end(), screen) == openScreens.end()) return false;
    const Json* sc = findById(proj_->get("uiScreens"), screen);
    if (!sc || widget < 0 || (size_t)widget >= sc->get("widgets").size()) return false;
    const Json& w = sc->get("widgets")[(size_t)widget];
    // Condição do botão (ex.: comprar só com 5 moedas): não deu, avisa e não faz nada.
    std::string need = w.getStr("requireVar");
    if (!need.empty() && varValue(need) < w.getNum("requireMin", 1)) {
        std::string msg = w.getStr("requireText");
        messages.push_back({msg.empty() ? "Ainda não dá." : uiText(msg), 2.f});
        return true;
    }
    int self = playerIndex();
    for (auto& a : w.get("actions").items()) runAction(a, self, -1);
    if (!w.get("actions").items().empty()) {
        if (ruleLog.size() >= 40) ruleLog.erase(ruleLog.begin());
        ruleLog.push_back("botão \"" + w.getStr("text") + "\" da tela " + sc->getStr("name"));
    }
    return true;
}

std::string World::uiText(const std::string& raw) const {
    const std::string text = tr(raw);
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        size_t close = text[i] == '{' ? text.find('}', i) : std::string::npos;
        if (close == std::string::npos) { out += text[i]; continue; }
        std::string name = text.substr(i + 1, close - i - 1);
        auto tv = textVars.find(name);
        if (tv != textVars.end()) { out += tv->second; i = close; continue; }
        double v;
        int p = playerIndex();
        if (name == "vida") v = p >= 0 ? instances[(size_t)p].hp : 0;
        else if (name == "vidaMax") v = p >= 0 ? effectiveMaxHp(instances[(size_t)p]) : 0;
        else if (name == "fase") { out += sceneName; i = close; continue; }
        else v = varValue(name);
        char buf[32];
        if (v == std::floor(v) && std::fabs(v) < 1e12) std::snprintf(buf, sizeof buf, "%lld", (long long)v);
        else std::snprintf(buf, sizeof buf, "%.1f", v);
        out += buf;
        i = close;
    }
    return out;
}

float World::uiBar(const Json& w) const {
    std::string var = w.getStr("var", "vida");
    double v, mx = w.getNum("max", 0);
    int p = playerIndex();
    if (var == "vida") {
        v = p >= 0 ? instances[(size_t)p].hp : 0;
        if (mx <= 0) mx = p >= 0 ? effectiveMaxHp(instances[(size_t)p]) : 1;
    } else {
        v = varValue(var);
    }
    if (mx <= 0) mx = 1;
    return clampf((float)(v / mx), 0.f, 1.f);
}

// ------------------------------------------------------------------ objetos compostos

void World::addPrefabParts(const Json& placed) {
    const Json* pf = findById(proj_->get("prefabs"), placed.getStr("prefab"));
    if (!pf) return;
    const int parent = placed.getInt("uid");
    const bool flip = placed.getBool("flip", false);
    const float px = f(placed, "x", 0), py = f(placed, "y", 0), pz = f(placed, "z", 0);
    const Json& parts = pf->get("parts");
    for (size_t k = 0; k < parts.size() && k < (size_t)kPrefabMaxParts; ++k) {
        Json j = parts[k];
        float dx = f(j, "dx", 0), dy = f(j, "dy", 0);
        j["uid"] = prefabPartUid(parent, (int)k);
        j["layer"] = placed.getStr("layer");
        j["x"] = px + (flip ? -dx : dx);
        j["y"] = py + dy;
        j["z"] = pz + f(j, "z", 0);
        if (flip) j["flip"] = !j.getBool("flip", false);
        // Juntas entre peças: "toPart" (número da peça) vira o uid da peça nesta cópia.
        if (j.get("joint").isObject() && j.get("joint").has("toPart")) {
            int tp = j.get("joint").getInt("toPart", -1);
            j["joint"]["to"] = tp >= 0 ? prefabPartUid(parent, tp) : 0;
        }
        // Variáveis próprias desta cópia (ex.: a porta 2 abre com a chave 2) valem para todas as peças.
        for (auto& m : placed.get("vars").members()) j["vars"][m.first] = m.second;
        Instance in = makeInstance(j);
        if (in.type >= 0) instances.push_back(in);
    }
}

// ------------------------------------------------------------------ física

// Física 3D simples: caixas e bolas caem, quicam no chão e nos blocos, batem umas nas outras (esferas) e são
// empurradas por quem anda (herói, inimigos). Sem giro em 3 eixos: bolas "rolam" girando no sentido do movimento.
void World::updatePhysics3D(float dt) {
    const float ts = (float)tileSize, grav = 900.f * ts / 32.f;
    std::vector<int> bodies, movers;
    for (size_t i = 0; i < instances.size(); ++i) {
        const Instance& in = instances[i];
        if (in.dead) continue;
        const TypeRT& t = types[(size_t)in.type];
        if (t.physics) bodies.push_back((int)i);
        else if ((t.moves() || t.movingPlatform) && !t.projectile) movers.push_back((int)i);
    }
    if (bodies.empty()) return;
    auto radius = [&](const TypeRT& t) { return std::max(2.f, (t.phy.circle ? std::min(t.w, t.h) : std::max(t.w, t.h)) * 0.5f); };
    for (int bi : bodies) {
        Instance& in = instances[(size_t)bi];
        const TypeRT& t = types[(size_t)in.type];
        float damp = std::max(0.f, 1.f - t.phy.damping * dt);
        in.vx *= damp; in.vy *= damp;
        in.vz -= grav * t.phy.gravity * dt;
        // Andar em x e y separados: bateu num bloco, quica (perde força conforme o "quique").
        float ox = in.x;
        in.x += in.vx * dt;
        if (overlapsSolid(in.box(t), false, 0, &in)) { in.x = ox; in.vx = -in.vx * t.phy.bounce; }
        float oy = in.y;
        in.y += in.vy * dt;
        if (overlapsSolid(in.box(t), false, 0, &in)) { in.y = oy; in.vy = -in.vy * t.phy.bounce; }
        in.z += in.vz * dt;
        float g = groundUnder(in.box(t), in.z + 0.5f);
        if (in.z <= g) {
            in.z = g;
            in.vz = in.vz < -60.f * ts / 32.f ? -in.vz * t.phy.bounce : 0.f;
            in.airborne = in.vz > 0;
            float fr = std::max(0.f, 1.f - t.phy.friction * (t.phy.circle ? 0.6f : 6.f) * dt);
            in.vx *= fr; in.vy *= fr;
        } else in.airborne = true;
        float sp = std::sqrt(in.vx * in.vx + in.vy * in.vy);
        if (t.phy.circle && !t.phy.fixedRotation) in.rot += sp * dt / radius(t) * 57.2957795f;
        if (sp > 5) in.heading = std::atan2(in.vx, in.vy) * 57.2957795f;
        if (in.z < -ts * 20) in.dead = true;   // caiu do mapa
    }
    // Corpo com corpo: esferas (centro no meio da altura); separa pela massa e troca velocidade com o "quique".
    for (size_t a = 0; a < bodies.size(); ++a)
        for (size_t b = a + 1; b < bodies.size(); ++b) {
            Instance& A = instances[(size_t)bodies[a]];
            Instance& Bn = instances[(size_t)bodies[b]];
            const TypeRT& ta = types[(size_t)A.type];
            const TypeRT& tb = types[(size_t)Bn.type];
            if (!collides(A.type, Bn.type)) continue;
            float ra = radius(ta), rb = radius(tb);
            float dx = Bn.x - A.x, dy = Bn.y - A.y, dz = (Bn.z + tb.h * 0.5f) - (A.z + ta.h * 0.5f);
            float d2 = dx * dx + dy * dy + dz * dz, rr = ra + rb;
            if (d2 >= rr * rr) continue;
            float d = std::sqrt(d2);
            float nx = d > 1e-4f ? dx / d : 1, ny = d > 1e-4f ? dy / d : 0, nz = d > 1e-4f ? dz / d : 0;
            float ma = std::max(0.01f, ta.phy.density * ta.w * ta.h), mb = std::max(0.01f, tb.phy.density * tb.w * tb.h);
            float ia = 1 / ma, ib = 1 / mb, pen = rr - d;
            A.x -= nx * pen * ia / (ia + ib); A.y -= ny * pen * ia / (ia + ib);
            Bn.x += nx * pen * ib / (ia + ib); Bn.y += ny * pen * ib / (ia + ib);
            if (nz > 0.3f) Bn.z = std::max(Bn.z, Bn.z + nz * pen * 0.5f);
            else if (nz < -0.3f) A.z = std::max(A.z, A.z - nz * pen * 0.5f);
            float vn = (Bn.vx - A.vx) * nx + (Bn.vy - A.vy) * ny + (Bn.vz - A.vz) * nz;
            if (vn >= 0) continue;
            float e = std::max(ta.phy.bounce, tb.phy.bounce);
            float j = -(1 + e) * vn / (ia + ib);
            A.vx -= j * ia * nx; A.vy -= j * ia * ny; A.vz -= j * ia * nz;
            Bn.vx += j * ib * nx; Bn.vy += j * ib * ny; Bn.vz += j * ib * nz;
        }
    // Quem anda empurra (círculo no chão, se as alturas se cruzam): mais leve = vai mais longe.
    for (int mi : movers) {
        const Instance& m = instances[(size_t)mi];
        const TypeRT& tm = types[(size_t)m.type];
        float rm = std::max(tm.w, tm.h) * 0.4f;
        for (int bi : bodies) {
            Instance& in = instances[(size_t)bi];
            const TypeRT& t = types[(size_t)in.type];
            if (!collides(m.type, in.type) || in.z > m.z + tm.h || in.z + t.h < m.z) continue;
            float dx = in.x - m.x, dy = in.y - m.y, d = std::sqrt(dx * dx + dy * dy), rr = rm + radius(t) * 0.9f;
            if (d >= rr) continue;
            float nx = d > 1e-4f ? dx / d : 1, ny = d > 1e-4f ? dy / d : 0;
            float ox = in.x, oy = in.y;
            in.x += nx * (rr - d); in.y += ny * (rr - d);
            if (overlapsSolid(in.box(t), false, 0, &in)) { in.x = ox; in.y = oy; }
            float k = clampf(1.5f / std::max(0.05f, t.phy.density), 0.15f, 1.2f);
            float vm = m.vx * nx + m.vy * ny, vb = in.vx * nx + in.vy * ny;
            if (vm * k > vb) { in.vx += (vm * k - vb) * nx; in.vy += (vm * k - vb) * ny; }
        }
    }
}

void World::updatePhysics(float dt) {
    anyPhysics_ = false;
    for (const TypeRT& t : types) anyPhysics_ = anyPhysics_ || t.physics;
    if (!anyPhysics_) return;
    if (is3d) { updatePhysics3D(dt); return; }
    using phys::Body;
    using phys::V2;
    const float ts = (float)tileSize;
    std::vector<Body>& B = phys_.bodies;
    B.clear();
    phys_.joints.clear();
    phys_.gravity = V2(0, 900.f * ts / 32.f);
    std::map<int, int> bodyOfUid;
    std::vector<int> owner;   // instância de cada corpo dinâmico
    // 1) Corpos dinâmicos: os objetos com Corpo físico.
    for (size_t i = 0; i < instances.size(); ++i) {
        const Instance& in = instances[i];
        const TypeRT& t = types[(size_t)in.type];
        if (in.dead || !t.physics) continue;
        Body b;
        b.key = (uint64_t)(uint32_t)in.uid;
        b.shape = t.phy.circle ? phys::Shape::Circle : phys::Shape::Box;
        b.half = t.phy.circle ? V2(std::min(t.w, t.h) * 0.5f, std::min(t.w, t.h) * 0.5f) : V2(t.w * 0.5f, t.h * 0.5f);
        b.pos = V2(in.x, in.y - t.h * 0.5f);
        b.vel = V2(in.vx, in.vy);
        b.angle = in.rot * 3.14159265f / 180.f;
        b.angVel = in.angVel * 3.14159265f / 180.f;
        b.friction = t.phy.friction;
        b.bounce = t.phy.bounce;
        b.gravityScale = t.phy.gravity;
        b.linearDamping = t.phy.damping;
        b.fixedRotation = t.phy.fixedRotation;
        b.setMass(t.phy.density, ts);
        b.layer = t.colLayer; b.mask = t.colMask;
        bodyOfUid[in.uid] = (int)B.size();
        owner.push_back((int)i);
        B.push_back(b);
    }
    const size_t nDyn = B.size();
    if (nDyn == 0) return;
    std::vector<Rect> area(nDyn);
    for (size_t k = 0; k < nDyn; ++k) {
        float r = std::max(B[k].half.x, B[k].half.y) * 1.5f + std::fabs(B[k].vel.x * dt) + std::fabs(B[k].vel.y * dt) + 8;
        area[k] = Rect(B[k].pos.x - r, B[k].pos.y - r, r * 2, r * 2);
    }
    auto nearAny = [&](const Rect& r) {
        for (const Rect& a : area) if (a.overlaps(r)) return true;
        return false;
    };
    // 2) Quem anda sozinho (herói, inimigos, plataformas): empurra sem ser empurrado. Batendo numa caixa, empurra
    //    com a velocidade que queria ter, menor para caixas pesadas.
    for (size_t i = 0; i < instances.size(); ++i) {
        const Instance& in = instances[i];
        const TypeRT& t = types[(size_t)in.type];
        if (in.dead || t.physics || !(t.moves() || t.movingPlatform) || t.projectile) continue;
        Rect r = in.box(t);
        if (!nearAny(r)) continue;
        Body k;
        k.key = (3ull << 40) | (uint32_t)in.uid;
        k.kinematic = true;
        k.layer = t.colLayer; k.mask = t.colMask;
        k.half = V2(t.w * 0.5f, t.h * 0.5f);
        k.pos = V2(in.x, in.y - t.h * 0.5f);
        k.vel = V2(in.vx, in.vy);
        if (in.hitWall && std::fabs(in.wantVx) > 1) {
            float heaviest = 0;
            Rect probe(r.x + (in.wantVx > 0 ? 2.f : -2.f), r.y, r.w, r.h);
            for (size_t d = 0; d < nDyn; ++d) {
                V2 lo = B[d].pos - B[d].half, hi = B[d].pos + B[d].half;
                if (probe.overlaps(Rect(lo.x, lo.y, hi.x - lo.x, hi.y - lo.y))) heaviest = std::max(heaviest, B[d].mass);
            }
            if (heaviest > 0) {
                float push = clampf(1.5f / heaviest, 0.12f, 1.f);
                k.vel.x = in.wantVx * push;
                k.pos.x += in.wantVx > 0 ? 1.f : -1.f;   // encosta de verdade para o contato existir
            }
        }
        k.setMass(0, ts);
        B.push_back(k);
    }
    // 3) Objetos sólidos (paredes, portas, blocos) perto das caixas.
    for (size_t s = 0; s < solidRects_.size(); ++s) {
        const Instance& in = instances[(size_t)solidOwners_[s]];
        const TypeRT& t = types[(size_t)in.type];
        if (t.physics || t.moves() || t.movingPlatform || !nearAny(solidRects_[s])) continue;
        const Rect& r = solidRects_[s];
        Body k;
        k.key = (2ull << 40) | (uint32_t)in.uid;
        k.layer = t.colLayer; k.mask = t.colMask;
        k.half = V2(r.w * 0.5f, r.h * 0.5f);
        k.pos = V2(r.x + r.w * 0.5f, r.y + r.h * 0.5f);
        k.friction = 0.8f;
        k.setMass(0, ts);
        B.push_back(k);
    }
    // 4) Tiles sólidos perto das caixas, em faixas horizontais (uma faixa = um corpo: as caixas não "tropeçam" nas
    //    emendas). Mão única: só conta quando a caixa está em cima.
    std::set<uint64_t> added;
    for (size_t d = 0; d < nDyn; ++d) {
        const Rect& a = area[d];
        float bodyBottom = B[d].pos.y + std::max(B[d].half.x, B[d].half.y);
        int c0 = std::max(0, (int)std::floor(a.x / ts)), c1 = std::min(cols - 1, (int)std::floor(a.right() / ts));
        int r0 = std::max(0, (int)std::floor(a.y / ts)), r1 = std::min(rows - 1, (int)std::floor(a.bottom() / ts));
        for (int r = r0; r <= r1; ++r) {
            auto solidAt = [&](int c) {
                bool ow = false;
                if (!tileSolidAt(c, r, &ow)) return false;
                return !ow || bodyBottom <= r * ts + 6;
            };
            for (int c = c0; c <= c1; ++c) {
                if (!solidAt(c)) continue;
                int s0 = c, s1 = c;
                while (s0 > 0 && s0 > c - 64 && solidAt(s0 - 1)) --s0;
                while (s1 < cols - 1 && s1 < c + 64 && solidAt(s1 + 1)) ++s1;
                c = s1;
                uint64_t key = (1ull << 40) | ((uint64_t)(uint32_t)r << 20) | (uint32_t)s0;
                if (!added.insert(key).second) continue;
                Body k;
                k.key = key;
                k.half = V2((s1 - s0 + 1) * ts * 0.5f, ts * 0.5f);
                k.pos = V2((s0 + s1 + 1) * ts * 0.5f, (r + 0.5f) * ts);
                k.friction = 0.8f;
                k.setMass(0, ts);
                B.push_back(k);
            }
        }
    }
    // 5) Juntas (guardam o impulso entre passos: correntes e pêndulos firmes).
    std::vector<int> jointOwner;
    for (size_t k = 0; k < nDyn; ++k) {
        const Instance& in = instances[(size_t)owner[k]];
        if (in.jointKind == 0) continue;
        phys::Joint j;
        j.kind = in.jointKind == 1 ? phys::JointKind::Hinge : in.jointKind == 2 ? phys::JointKind::Rod
                 : in.jointKind == 3 ? phys::JointKind::Rope : phys::JointKind::Spring;
        j.a = (int)k;
        j.localA = V2(in.jointAx, in.jointAy);
        auto other = bodyOfUid.find(in.jointTo);
        if (in.jointTo != 0 && other != bodyOfUid.end()) {
            j.b = other->second;
            j.localB = V2(0, 0);
        } else {
            j.b = -1;
            j.localB = V2(in.jointWx, in.jointWy);
        }
        if (j.kind != phys::JointKind::Hinge) {
            V2 pa = B[k].pos + j.localA, pb = j.b >= 0 ? B[(size_t)j.b].pos : j.localB;
            j.length = in.jointLen > 0 ? in.jointLen : phys::len(pb - pa);
        }
        j.stiffness = in.jointStiff;
        j.damping = 0.5f;
        auto imp = jointImpulse_.find(in.uid);
        if (imp != jointImpulse_.end()) {
            j.P = imp->second.first;
            j.P1d = imp->second.second;
        }
        phys_.joints.push_back(j);
        jointOwner.push_back(in.uid);
    }
    phys_.step(dt);
    for (size_t j = 0; j < phys_.joints.size(); ++j)
        jointImpulse_[jointOwner[j]] = {phys_.joints[j].P, phys_.joints[j].P1d};
    // 6) Devolve posição, giro e velocidade aos objetos.
    for (size_t k = 0; k < nDyn; ++k) {
        Instance& in = instances[(size_t)owner[k]];
        const TypeRT& t = types[(size_t)in.type];
        const Body& b = B[k];
        in.x = b.pos.x;
        in.y = b.pos.y + t.h * 0.5f;
        in.vx = b.vel.x;
        in.vy = b.vel.y;
        in.rot = b.angle * 57.2957795f;
        in.angVel = b.angVel * 57.2957795f;
        // Caiu para fora do mapa: some (como os outros objetos).
        if (in.y > (rows + 4) * ts) in.dead = true;
    }
}

// ------------------------------------------------------------------ efeitos de tela e luzes 2D

namespace {
// Campos numéricos dos efeitos de tela, pelo nome usado no projeto e nas regras.
float* postField(PostFx& p, const std::string& n) {
    if (n == "bloom") return &p.bloom;
    if (n == "bloomThreshold") return &p.bloomThreshold;
    if (n == "vignette") return &p.vignette;
    if (n == "brightness") return &p.brightness;
    if (n == "contrast") return &p.contrast;
    if (n == "saturation") return &p.saturation;
    if (n == "pixelate") return &p.pixelate;
    if (n == "crt") return &p.crt;
    if (n == "aberration") return &p.aberration;
    if (n == "grayscale") return &p.grayscale;
    if (n == "sepia") return &p.sepia;
    if (n == "wave") return &p.wave;
    return nullptr;
}
const char* kPostFields[] = {"bloom", "bloomThreshold", "vignette", "brightness", "contrast", "saturation",
                             "pixelate", "crt", "aberration", "grayscale", "sepia", "wave"};
} // namespace

std::string World::shaderCode(const std::string& id) const {
    if (id.empty()) return "";
    const Json* sh = findById(proj_->get("shaders"), id);
    return sh ? sh->getStr("code") : std::string();
}

void World::loadPostFx(const Json& scene) {
    post = PostFx();
    postFades_.clear();
    const Json& j = scene.get("postfx");
    if (j.isObject()) {
        for (const char* n : kPostFields)
            if (j.has(n)) *postField(post, n) = (float)j.getNum(n, *postField(post, n));
        post.tint = Color::fromHex(j.getStr("tint", "#ffffff").c_str(), Color(1, 1, 1));
        post.shaderId = j.getStr("shader");
        post.shaderCode = shaderCode(post.shaderId);
    }
    const Json& l = scene.get("lighting2d");
    lighting2d = Lighting2D();
    if (l.isObject() && l.getBool("enabled", false) && !is3d) {
        lighting2d.enabled = true;
        lighting2d.ambient = Color::fromHex(l.getStr("ambient", "#3a3a55").c_str(), lighting2d.ambient);
        lighting2d.shadows = l.getBool("shadows", false);
    }
}

void World::updatePostFx(float dt) {
    post.time = time;
    for (size_t i = 0; i < postFades_.size();) {
        PostFade& f = postFades_[i];
        float* v = postField(post, f.field);
        f.t += dt;
        float k = f.dur > 0 ? clampf(f.t / f.dur, 0.f, 1.f) : 1.f;
        if (v) *v = f.from + (f.to - f.from) * k;
        if (k >= 1.f) postFades_.erase(postFades_.begin() + (long)i);
        else ++i;
    }
}

void World::setPostFx(const std::string& field, float value, float seconds) {
    float* v = postField(post, field);
    if (!v) return;
    for (size_t i = 0; i < postFades_.size(); ++i)
        if (postFades_[i].field == field) { postFades_.erase(postFades_.begin() + (long)i); break; }
    if (seconds <= 0.001f) { *v = value; return; }
    postFades_.push_back(PostFade{field, *v, value, 0, seconds});
}

// ------------------------------------------------------------------ consultas

Instance* World::findInstance(int uid) {
    for (auto& in : instances) if (in.uid == uid) return &in;
    return nullptr;
}

int World::playerIndex() const {
    // Os tipos não mudam e quem morre não volta: com a lista igual, "sem jogador" continua sem jogador, e o
    // jogador guardado continua sendo o primeiro enquanto estiver vivo.
    if (pcData_ == instances.data() && pcSize_ == instances.size() && pcIdx_ < (int)instances.size()) {
        if (pcIdx_ < 0) return -1;
        const Instance& in = instances[(size_t)pcIdx_];
        if (!in.dead && types[(size_t)in.type].isPlayer() && !types[(size_t)in.type].player2) return pcIdx_;
    }
    int found = -1;
    for (size_t i = 0; i < instances.size(); ++i) {
        const Instance& in = instances[i];
        if (!in.dead && types[(size_t)in.type].isPlayer() && !types[(size_t)in.type].player2) { found = (int)i; break; }
    }
    pcData_ = instances.data();
    pcSize_ = instances.size();
    pcIdx_ = found;
    return found;
}

// ------------------------------------------------------------------ RPG

const RpgClass* World::rpgClass() const {
    for (auto& c : rpg.classes) if (c.id == state.cls) return &c;
    return rpg.classes.empty() ? nullptr : &rpg.classes[0];
}

double World::expToNext(int level) const {
    return std::floor(rpg.expBase * std::pow((double)std::max(1, level), (double)rpg.expPow));
}

RpgStats World::rpgStats() const {
    RpgStats s;
    const RpgClass* c = rpgClass();
    if (!c) return s;
    int lv = std::max(1, state.level);
    s.maxHp = c->hp + c->hpLv * lv;
    s.maxMp = c->mp + c->mpLv * lv;
    s.atk = c->atk + c->atkLv * lv;
    s.def = c->def + c->defLv * lv;
    s.crit = c->crit;
    // Equipamento: ataque ("damage" ou "atk"), defesa, vida, MP e crítico.
    for (auto& e : state.equipped) {
        const Json* it = itemDef(e.second);
        if (!it) continue;
        s.atk += (float)(it->getNum("damage") + it->getNum("atk"));
        s.def += (float)it->getNum("def");
        s.maxHp += (float)it->getNum("maxHp");
        s.maxMp += (float)it->getNum("mp");
        s.crit += (float)it->getNum("crit");
    }
    // Passivas escolhidas ao subir de nível.
    s.maxHp *= 1.f + passive("maxHp");
    s.def += passive("armor");
    return s;
}

float World::rpgDamage(float atk, float def, float mul, bool* crit, float critChance) {
    float a = std::max(0.f, atk * mul);
    float base = std::max(1.f, a * a / std::max(0.001f, a + std::max(0.f, def) * rpg.defWeight));
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    base *= 0.9f + (rng_ % 1000) / 1000.f * 0.2f;   // ±10%
    bool c = false;
    if (critChance > 0) {
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        c = (rng_ % 10000) / 10000.f < critChance;
        if (c) base *= rpg.critMul;
    }
    if (crit) *crit = c;
    return std::max(1.f, std::round(base));
}

float World::attackDamage(int attacker, int target, float base, float mul, bool playerSide) {
    if (!rpg.enabled || target < 0) return base * mul;
    Instance& tg = instances[(size_t)target];
    const TypeRT& tt = types[(size_t)tg.type];
    bool crit = false;
    float dmg;
    if (playerSide) {
        RpgStats s = rpgStats();
        dmg = rpgDamage(s.atk, tt.rpgEnemy ? tg.rpgDef : 0.f, mul * (1.f + passive("damage")), &crit, s.crit);
    } else if (attacker >= 0 && types[(size_t)instances[(size_t)attacker].type].rpgEnemy) {
        float def = tt.isPlayer() ? rpgStats().def : 0.f;
        dmg = rpgDamage(instances[(size_t)attacker].rpgAtk, def, mul);
    } else {
        return base * mul;
    }
    if (popups.size() < 40) popups.push_back({tg.x, tg.y - tt.h, (int)dmg, crit, tt.isPlayer()});
    return dmg;
}

void World::gainExp(double amount) {
    if (amount <= 0) return;
    state.exp += amount;
    int p = playerIndex();
    while (state.level < rpg.maxLevel && state.exp >= expToNext(state.level)) {
        state.exp -= expToNext(state.level);
        ++state.level;
        RpgStats s = rpgStats();
        if (p >= 0) { instances[(size_t)p].maxHp = s.maxHp; instances[(size_t)p].hp = s.maxHp; }
        state.mp = s.maxMp;
        messages.push_back({"Nível " + std::to_string(state.level) + "!", 2.5f});
        if (messages.size() > 4) messages.erase(messages.begin());
        for (auto& r : rules_) if (r.kind == TriggerKind::LevelUp) runRule(r, p, -1);
        queueSound(rpg.levelUpSound, 1.f);
        if (rpg.choices) {   // abre o menu (o jogo pausa); subiu vários níveis de uma vez: um menu por nível
            ++levelUp.pending;
            if (!levelUp.active) { levelUp.active = true; buildLevelChoices(); }
        }
    }
}

// ------------------------------------------------------------------ habilidades de chefe

int World::bossIndex() const {
    int p = playerIndex(), best = -1;
    float bd = 1e30f;
    for (size_t i = 0; i < instances.size(); ++i) {
        const Instance& in = instances[i];
        if (in.dead || in.type < 0) continue;
        const TypeRT& t = types[(size_t)in.type];
        if (!t.rpgEnemy || !t.rpgE.boss) continue;
        float d = p >= 0 ? std::fabs(in.x - instances[(size_t)p].x) : 0.f;
        if (d < bd && d < 700) { bd = d; best = (int)i; }
    }
    return best;
}

void World::updateAbilities(Instance& in, const TypeRT& t, int target, float dt) {
    if (t.abilities.empty()) return;
    if (in.abCd.size() != t.abilities.size()) {
        in.abCd.assign(t.abilities.size(), 0.f);
        for (size_t k = 0; k < in.abCd.size(); ++k) in.abCd[k] = t.abilities[k].cooldown * (0.4f + 0.2f * k);   // não tudo junto
    }
    // Fúria: abaixo de metade da vida (chefes marcados) as habilidades voltam mais rápido.
    if (t.rpgE.enrage && !in.enraged && in.maxHp > 0 && in.hp < in.maxHp * 0.5f) {
        in.enraged = true;
        messages.push_back({"Fúria: " + t.name + "!", 2.f});
    }
    float cdRate = in.enraged ? 1.55f : 1.f;
    for (float& c : in.abCd) c = std::max(0.f, c - dt * cdRate);
    if (target < 0 || in.hurtTimer > 0.2f) return;
    const Instance& tg = instances[(size_t)target];
    float dx = tg.x - in.x, dy = (tg.y - types[(size_t)tg.type].h * 0.5f) - (in.y - t.h * 0.5f);
    float dist = std::sqrt(dx * dx + dy * dy);
    float atk = t.rpgEnemy && rpg.enabled ? in.rpgAtk : (t.ai ? t.aiP.contactDamage : 1.f);
    float cy = in.y - t.h * 0.5f;
    auto newFx = [&](const AbilityP& a, float x, float y) {
        SkillFx f;
        f.x = x; f.y = y; f.hostile = true; f.atk = atk; f.mul = a.dmgMul; f.knock = 220; f.anim = a.fxAnim;
        f.scale = a.fxScale; f.flip = dx < 0; f.radius = a.radius; f.life = f.maxLife = 0.45f; f.hitsLeft = 1;
        return f;
    };
    if (in.abActive >= 0) {
        // Preparando (aviso): parado, olhando para o alvo; no fim do aviso o golpe acontece.
        in.vx = 0;
        in.facingLeft = dx < 0;
        in.abWind -= dt;
        if (in.abWind > 0) return;
        const AbilityP& a = t.abilities[(size_t)in.abActive];
        switch (a.kind) {
            case AbilityKind::Slam: {
                SkillFx f = newFx(a, in.x, in.y - 4);
                skillFx.push_back(f);
                shakeMag = std::max(shakeMag, 5.f); shakeTime = shakeDur = 0.3f;
                break;
            }
            case AbilityKind::Charge: {
                float dir = dx >= 0 ? 1.f : -1.f;
                in.dashTime = a.range / std::max(1.f, a.speed);
                in.dashVx = dir * a.speed;
                SkillFx f = newFx(a, in.x, cy);
                f.ownerUid = in.uid; f.radius = std::max(t.w * 0.6f, 14.f); f.anim = -1;
                f.life = f.maxLife = in.dashTime; f.tick = 0;
                skillFx.push_back(f);
                break;
            }
            case AbilityKind::Shoot: {
                float base = std::atan2(dy, dx);
                for (int k = 0; k < a.count; ++k) {
                    float ang = base + (a.count > 1 ? (k / (float)(a.count - 1) - 0.5f) * 2 * a.spread : 0.f);
                    SkillFx f = newFx(a, in.x + (dx >= 0 ? 1 : -1) * t.w * 0.5f, cy);
                    f.projectile = true;
                    f.vx = std::cos(ang) * a.speed; f.vy = std::sin(ang) * a.speed;
                    f.radius = std::max(6.f, a.radius);
                    f.life = f.maxLife = a.range / std::max(1.f, a.speed);
                    skillFx.push_back(f);
                }
                break;
            }
            case AbilityKind::Summon: {
                if (a.summonType >= 0) {
                    int maxUid = 0;
                    for (auto& o : instances) maxUid = std::max(maxUid, o.uid);
                    for (auto& o : pending_) maxUid = std::max(maxUid, o.uid);
                    for (int k = 0; k < a.count; ++k) {
                        Json j = Json::object();
                        j["uid"] = maxUid + 1 + k;
                        j["type"] = types[(size_t)a.summonType].id;
                        j["x"] = in.x + (k % 2 ? 1 : -1) * (30 + 18 * k);
                        j["y"] = in.y - 2;
                        Instance s = makeInstance(j);
                        s.layer = in.layer;
                        pending_.push_back(s);
                    }
                }
                break;
            }
        }
        in.abCd[(size_t)in.abActive] = t.abilities[(size_t)in.abActive].cooldown;
        in.abActive = -1;
        return;
    }
    // Escolhe a primeira habilidade pronta cujo alcance serve.
    for (size_t k = 0; k < t.abilities.size(); ++k) {
        const AbilityP& a = t.abilities[k];
        if (in.abCd[k] > 0) continue;
        float reach = a.kind == AbilityKind::Slam ? a.radius * 1.1f : a.kind == AbilityKind::Summon ? 400.f : a.range;
        if (dist > reach) continue;
        in.abActive = (int)k;
        in.abWind = a.windup * (in.enraged ? 0.8f : 1.f);
        in.attackTimer = std::max(in.attackTimer, in.abWind + 0.25f);   // animação de ataque durante o aviso
        in.comboStep = (int)(k % 3);
        in.vx = 0;
        // Aviso: círculo vermelho onde vai acertar.
        SkillFx w;
        w.warn = true; w.damaging = false; w.hostile = true; w.radius = a.kind == AbilityKind::Slam ? a.radius : t.w;
        w.x = in.x; w.y = a.kind == AbilityKind::Slam ? in.y - 4 : cy;
        w.life = w.maxLife = std::max(0.1f, in.abWind);
        w.ownerUid = in.uid;
        skillFx.push_back(w);
        break;
    }
}

// ------------------------------------------------------------------ poderes

const SkillDef* World::skillInSlot(int slot) const {
    if (rpg.choices) {
        if (slot < 0 || slot >= (int)state.slots.size() || state.slots[(size_t)slot].empty()) return nullptr;
        return skillById(state.slots[(size_t)slot]);
    }
    const RpgClass* c = rpgClass();
    if (!c || slot < 0 || slot >= (int)c->slots.size()) return nullptr;
    const SkillDef* pick = nullptr;
    for (const std::string& id : c->slots[(size_t)slot])
        for (auto& s : skills)
            if (s.id == id && (!pick || !skillLocked(s))) pick = &s;   // o último liberado (ou o 1º, bloqueado)
    return pick;
}

bool World::useSkill(int slot) {
    const SkillDef* sk = skillInSlot(slot);
    if (!sk || skillLocked(*sk)) return false;
    return castSkill(*sk, true);
}

void World::updateSkills(float dt) {
    for (auto& kv : skillCd) kv.second = std::max(0.f, kv.second - dt);
    shieldTime = std::max(0.f, shieldTime - dt);
    furyTime = std::max(0.f, furyTime - dt);
    if (furyTime <= 0) furyMul = 1;
    int p = playerIndex();
    for (int s = 0; s < kSkillSlots; ++s)
        if (pressed_[In_Skill1 + s]) useSkill(s);
    // Poderes automáticos ("armas"): lançam sozinhos quando a recarga acaba.
    if (p >= 0 && !cutscene.active)
        for (auto& sk : skills)
            if (sk.autoCast && skillLevel(sk) > 0 && !skillLocked(sk) && skillCd[sk.id] <= 0) castSkill(sk, false);
    float base = 1;
    if (p >= 0) {
        const TypeRT& pt = types[(size_t)instances[(size_t)p].type];
        if (pt.melee) base = pt.mel.damage;
    }
    for (SkillFx& f : skillFx) {
        if (f.delay > 0) { f.delay -= dt; continue; }
        f.life -= dt;
        if ((f.follow || f.orbit) && p >= 0) {
            const Instance& pl = instances[(size_t)p];
            f.x = pl.x;
            f.y = pl.y - types[(size_t)pl.type].h * 0.5f;
            if (f.orbit) {
                f.orbitA += f.orbitW * dt;
                f.x += std::cos(f.orbitA) * f.orbitR;
                f.y += std::sin(f.orbitA) * f.orbitR;
            }
        }
        if (f.ownerUid >= 0) {
            const Instance* ow = nullptr;
            for (auto& o : instances) if (o.uid == f.ownerUid && !o.dead) ow = &o;
            if (!ow) { f.life = 0; continue; }
            f.x = ow->x;
            if (!f.warn) f.y = ow->y - types[(size_t)ow->type].h * 0.5f;
        }
        f.x += f.vx * dt;
        f.y += f.vy * dt;
        if (f.projectile && tileSolidAt((int)std::floor(f.x / tileSize), (int)std::floor(f.y / tileSize), nullptr)) f.life = 0;
        if (!f.damaging || f.life <= 0 || f.hitsLeft <= 0) continue;
        if (f.hostile) {
            // Golpe de inimigo: acerta o jogador uma vez.
            if (p < 0) continue;
            Instance& pl = instances[(size_t)p];
            const TypeRT& pt = types[(size_t)pl.type];
            if (std::find(f.hit.begin(), f.hit.end(), pl.uid) != f.hit.end()) continue;
            Rect b = pl.box(pt);
            float nx = clampf(f.x, b.x, b.right()), ny = clampf(f.y, b.y, b.bottom());
            if ((nx - f.x) * (nx - f.x) + (ny - f.y) * (ny - f.y) > f.radius * f.radius) {
                if (!f.projectile && f.ownerUid < 0 && f.life < f.maxLife * 0.6f) f.hitsLeft = 0;   // passou o momento
                continue;
            }
            f.hit.push_back(pl.uid);
            if (pl.invuln <= 0) {
                float dmg = rpg.enabled ? rpgDamage(f.atk, rpgStats().def, f.mul) : f.atk * f.mul;
                if (rpg.enabled && popups.size() < 40) popups.push_back({pl.x, pl.y - pt.h, (int)dmg, false, true});
                damage(p, dmg, f.x);
                if (f.knock > 0 && pl.hp > 0) pl.vx = (pl.x >= f.x ? 1.f : -1.f) * f.knock;
            }
            if (f.projectile) f.life = 0;
            else if (f.ownerUid < 0) f.hitsLeft = 0;
            continue;
        }
        // Vários acertos ao longo do efeito (ex.: redemoinho): a cada "tick" o mesmo inimigo pode levar de novo.
        if (f.tick > 0) {
            f.tickT -= dt;
            if (f.tickT > 0) {
                if (!f.orbit) continue;   // órbita: encosta a qualquer momento (cada inimigo 1 vez por "tick")
            } else {
                f.tickT = f.tick;
                f.hit.clear();
                --f.hitsLeft;
            }
        }
        bool any = false;
        for (size_t i = 0; i < instances.size(); ++i) {
            Instance& o = instances[i];
            const TypeRT& ot = types[(size_t)o.type];
            if (o.dead || !ot.health || ot.hp.team == Team::Player || ot.hp.team == Team::Neutral) continue;
            if (std::find(f.hit.begin(), f.hit.end(), o.uid) != f.hit.end()) continue;
            Rect b = o.box(ot);
            bool in;
            if (f.w > 0) in = b.overlaps(Rect(f.x - f.w * 0.5f, f.y - f.h * 0.5f, f.w, f.h));
            else {
                float nx = clampf(f.x, b.x, b.right()), ny = clampf(f.y, b.y, b.bottom());
                in = (nx - f.x) * (nx - f.x) + (ny - f.y) * (ny - f.y) <= f.radius * f.radius;
            }
            if (!in) continue;
            f.hit.push_back(o.uid);
            any = true;
            o.invuln = 0;   // poderes acertam mesmo durante a piscada do golpe anterior
            damage((int)i, attackDamage(-1, (int)i, base, f.mul * furyMul, true), f.x - (f.flip ? -1.f : 1.f) * 8);
            if (f.knock > 0 && !o.dead) {
                float knock = ot.rpgEnemy && ot.rpgE.boss ? f.knock * 0.15f : f.knock;
                if (ot.topdown || (ot.ai && ot.aiP.gravity <= 0)) {   // no plano: empurra para longe do golpe
                    float kx = o.x - f.x, ky = (o.y - ot.h * 0.5f) - f.y, kl = std::sqrt(kx * kx + ky * ky);
                    if (kl > 0.5f) { o.vx = kx / kl * knock; o.vy = ky / kl * knock; }
                } else {
                    o.vx = (o.x >= f.x ? 1.f : -1.f) * knock;
                }
            }
            if (f.projectile && !f.pierce) { f.life = 0; break; }
        }
        if (f.tick <= 0 && !f.projectile && any) f.hitsLeft = 0;   // golpe único: acerta todos de uma vez
        if (f.tick <= 0 && !f.projectile && !any && f.life < f.maxLife * 0.5f) f.hitsLeft = 0;
    }
    skillFx.erase(std::remove_if(skillFx.begin(), skillFx.end(), [](const SkillFx& f) { return f.life <= 0 && f.delay <= 0; }),
                  skillFx.end());
    // Marcas no chão com tempo: somem no fim (as sem tempo ficam até sair a mais antiga).
    for (Decal& d : decals) if (d.maxLife > 0) d.life -= dt;
    decals.erase(std::remove_if(decals.begin(), decals.end(), [](const Decal& d) { return d.maxLife > 0 && d.life <= 0; }), decals.end());
}

void World::addDecal(float x, float y, float size, Color c, float seconds, int sheet, int frame) {
    if (decals.size() >= kMaxDecals) decals.erase(decals.begin());
    Decal d;
    d.x = x; d.y = y; d.size = std::max(2.f, size); d.color = c;
    d.maxLife = d.life = std::max(0.f, seconds);
    d.sheet = sheet; d.frame = frame;
    d.rot = (float)((decals.size() * 137 + (size_t)(x * 7 + y * 13)) % 360);   // giro "aleatório" estável
    decals.push_back(d);
}

float World::effectiveMaxHp(const Instance& in) const {
    if (rpg.enabled && in.type >= 0 && types[(size_t)in.type].isPlayer()) return rpgStats().maxHp;
    float m = in.maxHp;
    if (types[(size_t)in.type].isPlayer()) {
        for (auto& e : state.equipped) {
            const Json* it = itemDef(e.second);
            if (it) m += (float)it->getNum("maxHp");
        }
    }
    return m;
}

int World::currentFrame(const Instance& in, int* sheetOut) const {
    const TypeRT& t = types[(size_t)in.type];
    if (in.manualActive && in.manualAnim >= 0) {
        const AnimRT& a = anims[(size_t)in.manualAnim];
        if (!a.frames.empty() && a.sheet >= 0) {
            int n = (int)a.frames.size();
            int i = (int)std::floor(in.manualTime * a.fps);
            i = in.manualLoop ? (i % n) : std::min(i, n - 1);
            *sheetOut = a.sheet;
            return a.frames[(size_t)i];
        }
    }
    if (in.curAnim >= 0) {
        const AnimRT& a = anims[(size_t)in.curAnim];
        if (!a.frames.empty() && a.sheet >= 0) {
            int n = (int)a.frames.size();
            int i = (int)std::floor(in.animTime * a.fps);
            i = a.loop ? (i % n) : std::min(i, n - 1);
            *sheetOut = a.sheet;
            return a.frames[(size_t)i];
        }
    }
    const TypeRT& lk = lookOf(in);
    *sheetOut = lk.sheet;
    return lk.frame;
    (void)t;
}

bool World::lineOfSight(const Instance& a, const Instance& b, float range, bool front) const {
    if (a.dead || b.dead) return false;
    const TypeRT& ta = types[(size_t)a.type];
    const TypeRT& tb = types[(size_t)b.type];
    // Olhos: centro da caixa (em 3D, a 60% da altura); alvo: centro da caixa (em 3D, meia altura).
    float ax = a.x, ay = a.y - ta.h * 0.5f, bx = b.x, by = b.y - tb.h * 0.5f;
    float az = 0, bz = 0;
    if (is3d) {
        ay = a.y; by = b.y;   // em 3D a caixa é a pegada no chão; a altura é z
        az = a.z + ta.h * 0.6f;
        bz = b.z + tb.h * 0.5f;
    }
    float dx = bx - ax, dy = by - ay;
    float dist = std::sqrt(dx * dx + dy * dy);
    if (range > 0 && dist > range) return false;
    if (front && dist > 1e-3f) {
        if (is3d) {
            float h = a.heading / 57.2957795f;
            if (std::sin(h) * dx / dist + std::cos(h) * dy / dist < 0.5f) return false;   // fora do cone de 120°
        } else if (a.facingLeft ? dx > 0 : dx < 0) {
            return false;
        }
    }
    // Percorre o segmento em passos de 1/4 de tile; ignora a célula de partida e a de chegada.
    int c0 = (int)std::floor(ax / tileSize), r0 = (int)std::floor(ay / tileSize);
    int c1 = (int)std::floor(bx / tileSize), r1 = (int)std::floor(by / tileSize);
    int steps = std::max(1, (int)std::ceil(dist / (tileSize * 0.25f)));
    for (int i = 1; i < steps; ++i) {
        float k = (float)i / (float)steps;
        float x = ax + dx * k, y = ay + dy * k;
        int c = (int)std::floor(x / tileSize), r = (int)std::floor(y / tileSize);
        if ((c == c0 && r == r0) || (c == c1 && r == r1)) continue;
        if (c < 0 || r < 0 || c >= cols || r >= rows) continue;
        if (is3d) {
            size_t ci = (size_t)(r * cols + c);
            float z = az + (bz - az) * k;
            if (ci < solidTop3d.size() && solidTop3d[ci] > z && solidBottom3d[ci] <= z) return false;
        } else {
            bool oneWay = false;
            if (tileSolidAt(c, r, &oneWay) && !oneWay) return false;   // plataforma de mão única não tapa a vista
        }
    }
    return true;
}

bool World::tileSolidAt(int c, int r, bool* oneWay) const {
    if (c < 0 || c >= cols || r < 0 || r >= rows) return false;
    bool found = false, ow = true;
    for (auto& l : layers) {
        if (l.kind != LayerKind::Tiles) continue;
        int v = l.tiles[(size_t)(r * cols + c)];
        if (v < 0) continue;
        int kind = v < (int)l.collision.size() ? l.collision[(size_t)v] : (!l.solid ? 0 : (l.oneWay ? 2 : 1));
        if (kind == 0) continue;
        found = true;
        if (kind == 1) ow = false;
    }
    if (oneWay) *oneWay = found && ow;
    return found;
}

// Retorna true se o retângulo encosta em algo sólido. Plataformas de mão única só contam
// quando o objeto desce e estava acima do topo do tile no passo anterior.
bool World::terrainAt(float x, float y, float& h) const {
    if (!hasTerrain) return false;
    int c = (int)std::floor(x / tileSize), r = (int)std::floor(y / tileSize);
    if (c < 0 || r < 0 || c >= cols || r >= rows || !terrainCell[(size_t)(r * cols + c)]) return false;
    float fx = x / tileSize - (float)c, fy = y / tileSize - (float)r;
    float a = terrainCorner(c, r), b = terrainCorner(c + 1, r), cc = terrainCorner(c, r + 1), d = terrainCorner(c + 1, r + 1);
    h = (a * (1 - fx) + b * fx) * (1 - fy) + (cc * (1 - fx) + d * fx) * fy;
    return true;
}

float World::cellTopAt(float x, float y) const {
    int c = (int)std::floor(x / tileSize), r = (int)std::floor(y / tileSize);
    if (c < 0 || r < 0 || c >= cols || r >= rows || cellTop3d.empty()) return 0;
    size_t i = (size_t)(r * cols + c);
    float th;
    if (terrainAt(x, y, th)) return flatCell[i] ? std::max(th, cellTop3d[i]) : th;
    return cellTop3d[i];
}

float World::groundUnder(const Rect& fp, float z) const {
    if (cellTop3d.empty()) return 0;
    int c0 = std::max(0, (int)std::floor(fp.x / tileSize)), c1 = std::min(cols - 1, (int)std::floor((fp.right() - 0.001f) / tileSize));
    int r0 = std::max(0, (int)std::floor(fp.y / tileSize)), r1 = std::min(rows - 1, (int)std::floor((fp.bottom() - 0.001f) / tileSize));
    float g = 0;
    // Em cima de um sólido com a forma do modelo (pedra, baú): o topo dele vira chão.
    float shapeTop = -1e30f;
    {
        float px = fp.x + fp.w * 0.5f, py = fp.y + fp.h * 0.5f;
        for (const SolidShape& sh : solidShapes_) {
            if (px < sh.minX || px > sh.maxX || py < sh.minY || py > sh.maxY || sh.top > z + stepUp3d) continue;
            bool inside = true, pos = false, neg = false;
            size_t n = sh.poly.size();
            for (size_t k = 0; k < n; ++k) {
                Vec2 a = sh.poly[k], b = sh.poly[(k + 1) % n];
                float cr = (b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x);
                if (cr > 0) pos = true;
                if (cr < 0) neg = true;
            }
            inside = !(pos && neg);
            if (inside) shapeTop = std::max(shapeTop, sh.top);
        }
    }
    struct ShapeFloor {
        float top;
        float apply(float v) const { return std::max(v, top); }
    } floorFix{shapeTop};
    // Relevo: o chão é a altura do terreno no centro da pegada (pode ser abaixo de 0, num vale).
    float th;
    if (terrainAt(fp.x + fp.w * 0.5f, fp.y + fp.h * 0.5f, th)) {
        g = th;
        for (int r = r0; r <= r1; ++r)
            for (int c = c0; c <= c1; ++c) {
                size_t i = (size_t)(r * cols + c);
                if (flatCell[i] && cellTop3d[i] <= z + stepUp3d && cellTop3d[i] > g) g = cellTop3d[i];
            }
        return floorFix.apply(g);
    }
    for (int r = r0; r <= r1; ++r)
        for (int c = c0; c <= c1; ++c) {
            float top = cellTop3d[(size_t)(r * cols + c)];
            if (top <= z + stepUp3d && top > g) g = top;
        }
    return floorFix.apply(g);
}

bool World::overlapsSolid(const Rect& r, bool movingDown, float prevBottom, const Instance* self) const {
    int c0 = (int)std::floor(r.x / tileSize), c1 = (int)std::floor((r.right() - 0.001f) / tileSize);
    int r0 = (int)std::floor(r.y / tileSize), r1 = (int)std::floor((r.bottom() - 0.001f) / tileSize);
    // 3D: um bloco só barra quem está abaixo do topo (menos o degrau) e acima da base (passar por baixo de pontes).
    float z = self ? self->z : 0, h = self ? types[(size_t)self->type].h : 0;
    // Relevo: mais alto que um degrau acima dos pés, ou íngreme demais (mais de ~55°) para subir, barra como parede.
    if (is3d && hasTerrain && self) {
        float cx = r.x + r.w * 0.5f, cy = r.y + r.h * 0.5f, th;
        if (terrainAt(cx, cy, th)) {
            if (th > z + stepUp3d) return true;
            float hx0, hx1, hy0, hy1;
            const float e = 4;
            if (th > z + 0.05f && terrainAt(cx - e, cy, hx0) && terrainAt(cx + e, cy, hx1) && terrainAt(cx, cy - e, hy0) &&
                terrainAt(cx, cy + e, hy1)) {
                float gx = (hx1 - hx0) / (2 * e), gy = (hy1 - hy0) / (2 * e);
                if (std::sqrt(gx * gx + gy * gy) > 1.45f) return true;
            }
        }
    }
    for (int row = std::max(0, r0); row <= std::min(rows - 1, r1); ++row) {
        for (int c = std::max(0, c0); c <= std::min(cols - 1, c1); ++c) {
            if (is3d && !solidTop3d.empty()) {
                size_t i = (size_t)(row * cols + c);
                if (solidTop3d[i] > z + stepUp3d && solidBottom3d[i] < z + std::max(h, 1.f)) return true;
                continue;
            }
            bool ow = false;
            if (!tileSolidAt(c, row, &ow)) continue;
            if (!ow) return true;
            float top = (float)(row * tileSize);
            if (movingDown && prevBottom <= top + 0.5f) return true;
        }
    }
    for (size_t i = 0; i < solidRects_.size(); ++i) {
        if (self && &instances[(size_t)solidOwners_[i]] == self) continue;
        if (self && !collides(self->type, instances[(size_t)solidOwners_[i]].type)) continue;   // camadas de colisão
        if (solidRects_[i].overlaps(r)) return true;
    }
    // Sólidos com a forma do modelo: só barram quem está abaixo do topo (menos o degrau) e acima da base;
    // teste de eixos separadores (caixa x polígono convexo).
    for (const SolidShape& sh : solidShapes_) {
        if (self && &instances[(size_t)sh.owner] == self) continue;
        if (self && (sh.top <= z + stepUp3d || sh.bottom >= z + h)) continue;
        if (r.right() <= sh.minX || r.x >= sh.maxX || r.bottom() <= sh.minY || r.y >= sh.maxY) continue;
        const Vec2 corners[4] = {{r.x, r.y}, {r.right(), r.y}, {r.right(), r.bottom()}, {r.x, r.bottom()}};
        bool separated = false;
        size_t n = sh.poly.size();
        for (size_t k = 0; k < n && !separated; ++k) {
            Vec2 a = sh.poly[k], b = sh.poly[(k + 1) % n];
            Vec2 ax{-(b.y - a.y), b.x - a.x};
            float p0 = 1e30f, p1 = -1e30f, q0 = 1e30f, q1 = -1e30f;
            for (auto& p : sh.poly) { float d = p.x * ax.x + p.y * ax.y; p0 = std::min(p0, d); p1 = std::max(p1, d); }
            for (auto& c : corners) { float d = c.x * ax.x + c.y * ax.y; q0 = std::min(q0, d); q1 = std::max(q1, d); }
            if (q1 <= p0 + 1e-4f || q0 >= p1 - 1e-4f) separated = true;
        }
        if (!separated) return true;
    }
    if (movingDown) {
        for (auto& p : oneWayRects_)
            if (prevBottom <= p.y + 0.5f && p.overlaps(r)) return true;
    }
    return false;
}

bool World::solidBelow(float x, float y) const {
    Rect probe(x - 0.5f, y + 0.5f, 1.f, 2.f);
    return overlapsSolid(probe, true, y, nullptr);
}

// ------------------------------------------------------------------ entrada

void World::setAxis(float x, float y) {
    float len = std::sqrt(x * x + y * y);
    if (len > 1) { x /= len; y /= len; }
    if (!std::isfinite(x) || !std::isfinite(y)) x = y = 0;
    axisX_ = x;
    axisY_ = y;
}

bool World::analog(float& dx, float& dy, float& mag) const {
    float len = std::sqrt(axisX_ * axisX_ + axisY_ * axisY_);
    if (len <= kAnalogDeadZone || cutscene.active) return false;
    dx = axisX_ / len;
    dy = axisY_ / len;
    mag = std::min(1.f, (len - kAnalogDeadZone) / (1 - kAnalogDeadZone));
    return true;
}

bool World::dirHeld(int input) const {
    if (input >= 0 && input < In_Count && held_[input]) return true;
    if (cutscene.active) return false;
    switch (input) {
        case In_Left: return axisX_ < -0.5f;
        case In_Right: return axisX_ > 0.5f;
        case In_Up: return axisY_ < -0.5f;
        case In_Down: return axisY_ > 0.5f;
        default: return false;
    }
}

int World::player2Index() const {
    for (size_t i = 0; i < instances.size(); ++i) {
        const Instance& in = instances[i];
        if (!in.dead && types[(size_t)in.type].isPlayer() && types[(size_t)in.type].player2) return (int)i;
    }
    return -1;
}

void World::setInput(int input, bool down) {
    if (input >= 100 && input < 100 + In_Count) {   // jogador 2
        input -= 100;
        if (down && !held2_[input]) pressedLatch2_[input] = true;
        held2_[input] = down;
        return;
    }
    if (input < 0 || input >= In_Count) return;
    if (down && !held_[input]) pressedLatch_[input] = true;
    held_[input] = down;
}

// ------------------------------------------------------------------ comportamentos

void World::controlPlatformer(Instance& in, const TypeRT& t, float dt) {
    const PlatformerP& p = t.plat;
    // Escada: tocando numa escada e apertando cima/baixo, sobe/desce sem gravidade.
    float ladderSpeed = 0;
    if (p.controlled) {
        Rect b = in.box(t);
        for (auto& o : instances) {
            const TypeRT& ot = types[(size_t)o.type];
            if (!o.dead && ot.ladder && o.box(ot).overlaps(b)) { ladderSpeed = ot.lad.climbSpeed; break; }
        }
    }
    if (ladderSpeed <= 0) in.climbing = false;
    else if (dirHeld(In_Up) || dirHeld(In_Down)) in.climbing = true;
    if (in.climbing) {
        if (pressed_[In_Jump]) {
            in.climbing = false;
            in.vy = -p.jumpSpeed * 0.7f;
            in.jumpCut = true;
        } else {
            float dir = (dirHeld(In_Right) ? 1.f : 0.f) - (dirHeld(In_Left) ? 1.f : 0.f);
            in.vx = dir * p.speed * 0.5f;
            in.vy = ((dirHeld(In_Down) ? 1.f : 0.f) - (dirHeld(In_Up) ? 1.f : 0.f)) * ladderSpeed;
            if (dir < 0) in.facingLeft = true;
            else if (dir > 0) in.facingLeft = false;
            in.coyoteTimer = p.coyote;
            return;
        }
    }
    if (in.onGround) in.coyoteTimer = p.coyote;
    else in.coyoteTimer -= dt;
    bool canControl = p.controlled && in.hurtTimer <= 0;
    float dir = 0;
    if (canControl) {
        dir = (held_[In_Right] ? 1.f : 0.f) - (held_[In_Left] ? 1.f : 0.f);
        // Analógico: velocidade proporcional à inclinação horizontal (andar devagar ou correr).
        float ax, ay, am;
        if (dir == 0 && analog(ax, ay, am) && std::fabs(ax) > 0.2f) dir = (ax > 0 ? 1.f : -1.f) * std::min(1.f, std::fabs(ax) * am * 1.15f);
    }
    float accel = dir != 0 ? p.accel : p.decel;
    if (!in.onGround) accel *= p.airControl;
    if (in.hurtTimer <= 0) in.vx = approach(in.vx, dir * p.speed, accel * dt);
    if (dir < 0) in.facingLeft = true;
    else if (dir > 0) in.facingLeft = false;

    if (canControl && pressed_[In_Jump]) in.jumpBuffer = 0.1f;
    else in.jumpBuffer -= dt;
    if (in.jumpBuffer > 0 && in.coyoteTimer > 0) {
        in.vy = -p.jumpSpeed;
        in.jumpBuffer = 0;
        in.coyoteTimer = 0;
        in.onGround = false;
        in.jumpCut = false;
    }
    // Pulo variável: soltar o botão cedo corta a subida.
    if (p.controlled && !held_[In_Jump] && in.vy < 0 && !in.jumpCut) {
        in.vy = std::max(in.vy, -p.jumpSpeed * 0.45f);
        in.jumpCut = true;
    }
    in.vy = std::min(in.vy + p.gravity * dt, p.maxFall);
}

void World::controlTopdown(Instance& in, const TypeRT& t, float dt) {
    const TopdownP& p = t.td;
    if (is3d && p.controlled && p.jumpSpeed > 0 && !in.airborne && in.hurtTimer <= 0 && pressed_[In_Jump]) {
        in.vz = p.jumpSpeed;   // pulo em 3D
        in.airborne = true;
    }
    float dx = 0, dy = 0, mag = 1;
    if (p.controlled && in.hurtTimer <= 0) {
        dx = (held_[In_Right] ? 1.f : 0.f) - (held_[In_Left] ? 1.f : 0.f);
        dy = (held_[In_Down] ? 1.f : 0.f) - (held_[In_Up] ? 1.f : 0.f);
        // Analógico: qualquer ângulo (360°), velocidade proporcional à inclinação.
        float ax, ay, am;
        if (dx == 0 && dy == 0 && analog(ax, ay, am)) { dx = ax; dy = ay; mag = am; }
    }
    float screenDx = dx;
    if (is3d && (dx != 0 || dy != 0)) {
        // 3D: "cima" é para a frente da câmera, "direita" é a direita da câmera.
        float fx, fy, rx, ry;
        groundAxes(fx, fy, rx, ry);
        float wx = rx * dx - fx * dy, wy = ry * dx - fy * dy;
        dx = wx;
        dy = wy;
    } else if (iso && (dx != 0 || dy != 0)) {
        // No isométrico, "cima" na tela é a diagonal do mapa: gira a direção dos botões.
        float wx = dy + dx * 0.5f, wy = dy - dx * 0.5f;
        dx = wx;
        dy = wy;
    }
    float len = std::sqrt(dx * dx + dy * dy);
    if (len > 0) { dx /= len; dy /= len; }
    float speed = p.speed * (p.controlled ? 1.f + passive("speed") : 1.f);
    if (p.controlled && p.runMult > 1 && p.runInput >= 0 && p.runInput < In_Count && held_[p.runInput]) speed *= p.runMult;
    if (is3d && p.controlled) {   // dentro da água (camada visível com tile aqui): mais devagar
        int c = (int)std::floor(in.x / tileSize), r = (int)std::floor((in.y - 2) / tileSize);
        if (c >= 0 && r >= 0 && c < cols && r < rows)
            for (const LayerRT& l : layers)
                if (l.water && l.visible && l.tiles[(size_t)(r * cols + c)] >= 0) { speed *= l.waterSlow; break; }
    }
    if (in.hurtTimer <= 0) {
        in.vx = approach(in.vx, dx * speed * mag, p.accel * dt);
        in.vy = approach(in.vy, dy * speed * mag, p.accel * dt);
    } else {
        in.vx = approach(in.vx, 0, p.accel * dt);
        in.vy = approach(in.vy, 0, p.accel * dt);
    }
    if (screenDx < 0) in.facingLeft = true;
    else if (screenDx > 0) in.facingLeft = false;
}

void World::controlAI(Instance& in, const TypeRT& t, float dt) {
    const EnemyAIP& p = t.aiP;
    // Alvo: tipo configurado ou o jogador.
    int target = -1;
    if (p.targetType >= 0) {
        float best = 1e30f;
        for (size_t i = 0; i < instances.size(); ++i) {
            const Instance& o = instances[i];
            if (o.dead || o.type != p.targetType) continue;
            float d = std::fabs(o.x - in.x) + std::fabs(o.y - in.y);
            if (d < best) { best = d; target = (int)i; }
        }
    } else {
        target = playerIndex();
    }
    // Modo efetivo e velocidades: na máquina de estados, vêm do estado atual.
    AIMode mode = p.mode;
    float patrolSpd = p.speed, chaseSpd = p.chaseSpeed;
    if (in.enraged) { patrolSpd *= 1.3f; chaseSpd *= 1.3f; }
    SMAct smAct = SMAct::Idle;
    if (p.mode == AIMode::States) {
        int idx = (int)(&in - instances.data());
        if (in.smState < 0 || in.smState >= (int)t.states.size()) { smEnter(idx, 0); }
        // Setas do estado atual: a primeira cuja condição vale troca de estado (no máximo uma troca por passo).
        in.smTime += dt;
        for (const SMTrans& tr : t.states[(size_t)in.smState].trans) {
            if (tr.to != in.smState && smCond(in, t, tr, target, dt)) { smEnter(idx, tr.to); break; }
        }
        in.smLastHp = in.hp;
        const SMState& st = t.states[(size_t)in.smState];
        smAct = st.act;
        patrolSpd = chaseSpd = st.speed;
        mode = smAct == SMAct::Patrol || smAct == SMAct::FollowPath ? AIMode::Patrol
             : smAct == SMAct::Chase ? AIMode::Chase : AIMode::Idle;
    }
    bool chasing = false;
    float dxT = 0, dyT = 0;
    if (target >= 0 && (mode == AIMode::Chase || mode == AIMode::PatrolChase)) {
        const Instance& tg = instances[(size_t)target];
        dxT = tg.x - in.x;
        dyT = (tg.y - types[(size_t)tg.type].h * 0.5f) - (in.y - t.h * 0.5f);
        float range = p.mode == AIMode::States ? 1e9f : p.chaseRange;   // no estado "perseguir", sempre persegue
        float vertTol = p.gravity > 0 ? std::max(48.f, t.h * 2.f) : range;
        chasing = std::fabs(dxT) <= range && std::fabs(dyT) <= vertTol;
        // "Só persegue se enxergar": parede no meio = continua patrulhando.
        if (chasing && p.needSight && p.mode != AIMode::States) chasing = lineOfSight(in, tg, 0, false);
    }
    float targetVx = 0, targetVy = 0;
    bool hurt = in.hurtTimer > 0;
    bool usedPath = false;
    if (chasing && p.pathfinding && p.gravity <= 0) {
        // Busca de caminho (A*) na grade de tiles, recalculada a cada 0,4 s.
        const Instance& tg = instances[(size_t)target];
        in.pathTimer -= dt;
        if (in.pathTimer <= 0) {
            in.pathTimer = 0.4f;
            in.path.clear();
            if (is3d) findPath3D(in, tg.x, tg.y - types[(size_t)tg.type].h * 0.5f, tg.z, in.path);   // malha 3D
            else findPath(in, t, tg.x, tg.y - types[(size_t)tg.type].h * 0.5f, in.path);
        }
        if (!in.path.empty()) {
            int cell = in.path.front();
            float cx = (cell % cols + 0.5f) * tileSize, cy = (cell / cols + 0.5f) * tileSize;
            float mx = cx - in.x, my = cy - (in.y - t.h * 0.5f);
            float d = std::sqrt(mx * mx + my * my);
            if (d < 3) {
                in.path.erase(in.path.begin());
            } else {
                targetVx = mx / d * chaseSpd;
                targetVy = my / d * chaseSpd;
                usedPath = true;
            }
        }
    }
    if (usedPath) {
        if (targetVx != 0) in.aiDir = targetVx > 0 ? 1 : -1;
    } else if (chasing && p.gravity <= 0) {
        // No plano: vai reto até o alvo (velocidade igual em qualquer direção).
        float dl = std::sqrt(dxT * dxT + dyT * dyT);
        if (dl > 2) { targetVx = dxT / dl * chaseSpd; targetVy = dyT / dl * chaseSpd; }
        if (std::fabs(targetVx) > 1) in.aiDir = targetVx > 0 ? 1 : -1;
    } else if (chasing) {
        if (std::fabs(dxT) > 2) targetVx = (dxT > 0 ? 1.f : -1.f) * chaseSpd;
        if (p.gravity <= 0 && std::fabs(dyT) > 2) targetVy = (dyT > 0 ? 1.f : -1.f) * chaseSpd;
        if (targetVx != 0) in.aiDir = targetVx > 0 ? 1 : -1;
        // Não se joga da plataforma perseguindo.
        if (p.gravity > 0 && p.turnAtLedges && in.onGround && targetVx != 0) {
            float frontX = in.x + in.aiDir * (t.w * 0.5f + 2);
            if (!solidBelow(frontX, in.y)) targetVx = 0;
        }
    } else if ((mode == AIMode::Patrol || mode == AIMode::PatrolChase) && t.followPath &&
               pathVelocity(in, t, dt, p.gravity > 0, targetVx, targetVy)) {
        // Patrulha pelo caminho desenhado no editor (com gravidade, só a posição x dos pontos importa).
        if (targetVx != 0) in.aiDir = targetVx > 0 ? 1 : -1;
    } else if (mode == AIMode::Patrol || mode == AIMode::PatrolChase) {
        if (in.hitWall) in.aiDir = -in.aiDir;
        if (p.gravity > 0 && p.turnAtLedges && in.onGround) {
            float frontX = in.x + in.aiDir * (t.w * 0.5f + 2);
            if (!solidBelow(frontX, in.y)) in.aiDir = -in.aiDir;
        }
        float left = t.w * 0.5f, right = cols * tileSize - t.w * 0.5f;
        if (in.x <= left + 0.5f) in.aiDir = 1;
        if (in.x >= right - 0.5f) in.aiDir = -1;
        targetVx = in.aiDir * patrolSpd;
    }
    // Estados que não existem nos modos simples: fugir, vagar e voltar para casa.
    if (p.mode == AIMode::States) {
        float spd = t.states[(size_t)in.smState].speed;
        auto toward = [&](float dx, float dy, float sign) {
            float d = std::sqrt(dx * dx + (p.gravity > 0 ? 0 : dy * dy));
            if (d < 2) return;
            targetVx = sign * dx / d * spd;
            if (p.gravity <= 0) targetVy = sign * dy / d * spd;
            if (targetVx != 0) in.aiDir = targetVx > 0 ? 1 : -1;
        };
        if (smAct == SMAct::Flee && target >= 0) {
            const Instance& tg = instances[(size_t)target];
            toward(tg.x - in.x, tg.y - in.y, -1.f);
            // Com gravidade, não se joga da plataforma fugindo.
            if (p.gravity > 0 && p.turnAtLedges && in.onGround && !solidBelow(in.x + in.aiDir * (t.w * 0.5f + 2), in.y)) targetVx = 0;
        } else if (smAct == SMAct::Home) {
            toward(in.ox - in.x, in.oy - in.y, 1.f);
        } else if (smAct == SMAct::Wander) {
            // Anda numa direção qualquer e troca a cada 1 a 2,5 s (ou ao bater na parede).
            in.smWanderT -= dt;
            if (in.smWanderT <= 0 || in.hitWall) {
                rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
                float ang = (rng_ % 6283) / 1000.f;
                in.smWx = std::cos(ang); in.smWy = p.gravity > 0 ? 0.f : std::sin(ang);
                if (p.gravity > 0) in.smWx = in.smWx >= 0 ? 1.f : -1.f;
                in.smWanderT = 1.f + (rng_ % 1500) / 1000.f;
            }
            if (p.gravity > 0 && p.turnAtLedges && in.onGround && !solidBelow(in.x + (in.smWx > 0 ? 1 : -1) * (t.w * 0.5f + 2), in.y))
                in.smWx = -in.smWx;
            targetVx = in.smWx * spd;
            if (p.gravity <= 0) targetVy = in.smWy * spd;
            if (targetVx != 0) in.aiDir = targetVx > 0 ? 1 : -1;
        }
    }
    if (in.attackTimer > 0) { targetVx = 0; targetVy = 0; }
    if (p.gravity <= 0 && !crowdHead_.empty()) crowdPush(in, t, targetVx, targetVy);
    if (!hurt) {
        in.vx = targetVx;
        if (p.gravity <= 0) in.vy = targetVy;
    } else {
        in.vx = approach(in.vx, 0, 600 * dt);
        if (p.gravity <= 0) in.vy = approach(in.vy, 0, 600 * dt);
    }
    if (in.vx < -1) in.facingLeft = true;
    else if (in.vx > 1) in.facingLeft = false;
    if (p.gravity > 0) in.vy = std::min(in.vy + p.gravity * dt, 900.f);

    // Ataque corpo a corpo automático quando o alvo está no alcance.
    if (t.melee && target >= 0 && in.attackCooldown <= 0 && in.attackTimer <= 0 && !hurt) {
        const Instance& tg = instances[(size_t)target];
        const TypeRT& tt = types[(size_t)tg.type];
        Rect me = in.box(t), other = tg.box(tt);
        float gap = std::max(other.x - me.right(), me.x - other.right());
        bool vertical = me.y < other.bottom() && other.y < me.bottom();
        if (gap <= t.mel.range && vertical) {
            in.facingLeft = tg.x < in.x;
            in.attackTimer = t.mel.duration;
            queueSound(t.attackSound, 0.5f, in.x, in.y, true);
            in.attackCooldown = t.mel.cooldown + t.mel.duration;
            in.hitThisSwing.clear();
        }
    }
    if (!t.abilities.empty()) updateAbilities(in, t, target, dt);
}

void World::updateMelee(Instance& in, const TypeRT& t, float dt) {
    in.attackCooldown -= dt;
    in.comboTimer -= dt;
    if (t.isPlayer() && pressed_[In_Attack] && in.attackCooldown <= 0 && in.hurtTimer <= 0) {
        if (t.topdown) {   // no plano: vira para o inimigo mais perto antes do golpe
            int e = nearestEnemy(in.x, in.y - t.h * 0.5f, t.mel.range * 2.5f + t.w);
            if (e >= 0) {
                const Instance& o = instances[(size_t)e];
                float dx = o.x - in.x, dy = o.y - in.y;
                if (std::fabs(dx) + std::fabs(dy) > 0.5f) in.heading = std::atan2(dx, dy) * 57.2957795f;
                if (dx < -1) in.facingLeft = true;
                else if (dx > 1) in.facingLeft = false;
            }
        }
        // Combo: apertar de novo logo depois do golpe passa para o próximo (o último bate mais forte).
        in.comboStep = (t.mel.combo > 1 && in.comboTimer > 0) ? (in.comboStep + 1) % t.mel.combo : 0;
        in.attackTimer = t.mel.duration;
        queueSound(t.attackSound, 0.8f);
        in.attackCooldown = t.mel.cooldown + t.mel.duration;
        in.comboTimer = t.mel.cooldown + t.mel.duration + t.mel.comboWindow;
        in.hitThisSwing.clear();
    }
    if (in.attackTimer <= 0) return;
    in.attackTimer -= dt;
    Rect b = in.box(t);
    Rect hit = in.facingLeft ? Rect(b.x - t.mel.range, b.y, t.mel.range + b.w * 0.5f, b.h)
                             : Rect(b.cx(), b.y, t.mel.range + b.w * 0.5f, b.h);
    if (t.topdown && (is3d || iso)) {
        // No plano (3D/isométrico): o golpe é na direção em que o personagem olha (qualquer ângulo).
        float h = in.heading * 3.14159265f / 180.f;
        float reach = t.mel.range * 0.5f + b.w * 0.5f, half = t.mel.range * 0.6f + b.w * 0.3f;
        float cx = in.x + std::sin(h) * reach, cy = b.cy() + std::cos(h) * reach;
        hit = Rect(cx - half, cy - half, half * 2, half * 2);
    }
    Team myTeam = t.health ? t.hp.team : (t.isPlayer() ? Team::Player : Team::Enemy);
    float dmg = t.mel.damage;
    if (t.isPlayer() && !rpg.enabled) {
        for (auto& e : state.equipped) {
            const Json* it = itemDef(e.second);
            if (it) dmg += (float)it->getNum("damage");
        }
    }
    // Multiplicador do golpe do combo (1º, 2º = 1,1×, último = finalizador).
    float mul = 1.f;
    if (t.mel.combo > 1) mul = in.comboStep == t.mel.combo - 1 ? t.mel.finisherMul : 1.f + 0.1f * in.comboStep;
    int selfIdx = (int)(&in - instances.data());
    for (size_t i = 0; i < instances.size(); ++i) {
        Instance& o = instances[i];
        if (&o == &in || o.dead) continue;
        const TypeRT& ot = types[(size_t)o.type];
        if (!ot.health || ot.hp.team == myTeam) continue;
        if (std::find(in.hitThisSwing.begin(), in.hitThisSwing.end(), o.uid) != in.hitThisSwing.end()) continue;
        if (!hit.overlaps(o.box(ot))) continue;
        in.hitThisSwing.push_back(o.uid);
        if (o.invuln > 0) continue;
        damage((int)i, attackDamage(selfIdx, (int)i, dmg, t.isPlayer() ? mul * furyMul : mul, t.isPlayer()), in.x);
    }
}

std::string World::soundFile(const std::string& id) const {
    if (id.empty() || !proj_) return "";
    const Json* s = findById(proj_->get("sounds"), id);
    return s && !s->getStr("file").empty() ? joinPath(dir_, s->getStr("file")) : std::string();
}

void World::queueSound(const std::string& path, float vol, float x, float y, bool positional) {
    if (path.empty() || soundQueue.size() >= 16) return;
    float& last = soundLast_[path];
    if (time - last < 0.07f && last > 0) return;   // o mesmo som no máximo ~14 vezes por segundo
    last = time;
    SoundCmd sc;
    sc.path = path;
    sc.vol = vol;
    if (positional) {
        float v, pan;
        spatial(x, y, 14.f * tileSize, v, pan);
        sc.vol *= v;
        sc.pan = pan;
    }
    if (sc.vol > 0.02f) soundQueue.push_back(sc);
}

void World::damage(int idx, float amount, float fromX) {
    if (idx < 0) return;
    Instance& o = instances[(size_t)idx];
    const TypeRT& t = types[(size_t)o.type];
    if (!t.health || o.dead || o.deathFired || o.invuln > 0 || amount <= 0) return;
    if (shieldTime > 0 && t.isPlayer()) amount = std::max(1.f, std::ceil(amount * 0.3f));   // escudo de um poder
    o.hp -= amount;
    o.invuln = t.hp.invulnTime;
    o.hurtTimer = 0.25f;
    if (t.flashOnHit) { o.fx = 1; o.fxAmount = 1; o.fxTime = 0; o.fxDur = 0.15f; }   // pisca branco e volta
    float dir = o.x >= fromX ? 1.f : -1.f;
    float kb = t.rpgEnemy && t.rpgE.boss ? 30.f : 200.f;   // chefes quase não são empurrados
    o.vx = dir * kb;
    if (t.gravity() > 0) { o.vy = -180; o.onGround = false; }
    if (o.hp > 0) queueSound(t.hurtSound, t.isPlayer() ? 0.9f : 0.5f, o.x, o.y, !t.isPlayer());
    if (o.hp <= 0) kill(idx);
}

void World::kill(int idx) {
    Instance& o = instances[(size_t)idx];
    if (o.deathFired) return;
    o.hp = 0;
    o.deathFired = true;
    deathQueue_.push_back(o.uid);
    const TypeRT& t = types[(size_t)o.type];
    queueSound(t.deathSound, 0.7f, o.x, o.y, !t.isPlayer());
    if (!t.health || t.hp.destroyOnDeath) o.dead = true;
}

void World::moveAndCollide(Instance& in, const TypeRT& t, float dt) {
    in.hitWall = false;
    in.wantVx = in.vx;
    bool wasGround = in.onGround;
    in.onGround = false;
    float dx = in.vx * dt, dy = in.vy * dt;
    // Sub-passos para não atravessar tiles com velocidades altas.
    int steps = std::max(1, (int)std::ceil(std::max(std::fabs(dx), std::fabs(dy)) / (tileSize * 0.45f)));
    float sx = dx / steps, sy = dy / steps;
    for (int s = 0; s < steps; ++s) {
        if (sx != 0) {
            float oldX = in.x;
            in.x += sx;
            Rect b = in.box(t);
            if (overlapsSolid(b, false, 0, &in)) {
                // Recua até encostar (busca binária curta).
                float lo = 0, hi = 1;
                for (int k = 0; k < 8; ++k) {
                    float mid = (lo + hi) * 0.5f;
                    in.x = oldX + sx * mid;
                    if (overlapsSolid(in.box(t), false, 0, &in)) hi = mid; else lo = mid;
                }
                in.x = oldX + sx * lo;
                in.vx = 0;
                sx = 0;
                in.hitWall = true;
            }
        }
        if (sy != 0) {
            float oldY = in.y;
            float prevBottom = in.y;
            in.y += sy;
            Rect b = in.box(t);
            if (overlapsSolid(b, sy > 0, prevBottom, &in)) {
                float lo = 0, hi = 1;
                for (int k = 0; k < 8; ++k) {
                    float mid = (lo + hi) * 0.5f;
                    in.y = oldY + sy * mid;
                    if (overlapsSolid(in.box(t), sy > 0, prevBottom, &in)) hi = mid; else lo = mid;
                }
                in.y = oldY + sy * lo;
                if (sy > 0) {
                    in.onGround = true;
                    // Alinha exatamente ao topo do tile para evitar tremulação.
                    float snapped = std::floor((in.y + 0.5f) / tileSize) * tileSize;
                    if (std::fabs(snapped - in.y) < 0.75f) in.y = snapped;
                }
                in.vy = 0;
                sy = 0;
            }
        }
    }
    // Subir degrau (plataforma): andando no chão, sobe degraus baixos (sólidos ou de mão única) e desce colado
    // nas rampas em escadinha, em vez de bater ou "voar" um pouco a cada degrau.
    float stepUp = t.platformer ? t.plat.stepUp : 0;
    if (stepUp > 0 && wasGround && in.vy >= 0 && !in.climbing) {
        Rect b = in.box(t);
        auto surfaceAt = [&](float feet) { return overlapsSolid(Rect(b.x, feet, b.w, 1.0f), true, feet, &in); };
        if (in.hitWall && std::fabs(dx) > 0) {
            // Bateu num degrau sólido baixo: tenta passar por cima.
            float oldX = in.x;
            for (float lift = 1; lift <= stepUp; lift += 1) {
                Instance probe = in;
                probe.y = in.y - lift;
                probe.x = oldX + (dx > 0 ? 1.5f : -1.5f);
                Rect pb = probe.box(t);
                if (!overlapsSolid(pb, false, 0, &in) && overlapsSolid(Rect(pb.x, probe.y, pb.w, 1.0f), true, probe.y, &in)) {
                    in.y = probe.y; in.x = probe.x; in.hitWall = false; in.onGround = true;
                    break;
                }
            }
        }
        {
            // Superfície de mão única logo acima dos pés (o degrau seguinte da rampa).
            for (float lift = 1; lift <= stepUp; lift += 1)
                if (surfaceAt(in.y - lift) && !overlapsSolid(Rect(b.x, b.y - lift, b.w, b.h), false, 0, &in)) {
                    in.y -= lift; in.onGround = true; in.vy = 0;
                    break;
                }
        }
        if (!in.onGround) {
            // Descendo a rampa: chão logo abaixo dos pés.
            for (float drop = 1; drop <= stepUp; drop += 1)
                if (surfaceAt(in.y + drop)) { in.y += drop; in.onGround = true; in.vy = 0; break; }
        }
    }
    // Continua no chão se estiver apoiado (sem velocidade vertical).
    if (!in.onGround && t.gravity() > 0 && in.vy >= 0) {
        Rect b = in.box(t);
        Rect probe(b.x, b.bottom(), b.w, 1.0f);
        if (overlapsSolid(probe, true, b.bottom(), &in)) in.onGround = true;
    }
    (void)wasGround;
    // Limites da fase.
    float minX = t.w * 0.5f, maxX = cols * tileSize - t.w * 0.5f;
    if (in.x < minX) { in.x = minX; in.vx = 0; in.hitWall = true; }
    if (in.x > maxX) { in.x = maxX; in.vx = 0; in.hitWall = true; }
    if (t.gravity() <= 0) {
        float minY = t.h, maxY = (float)(rows * tileSize);
        if (in.y < minY) { in.y = minY; in.vy = 0; }
        if (in.y > maxY) { in.y = maxY; in.vy = 0; }
    } else if (in.y - t.h > rows * tileSize + 64) {
        // Caiu no buraco.
        int idx = (int)(&in - instances.data());
        if (t.health) kill(idx);
        else in.dead = true;
    }
}

void World::updateAnim(Instance& in, const TypeRT& t, float dt) {
    const TypeRT& lk = lookOf(in);   // aparência (animações) — pode ser de outro tipo
    if (in.manualActive) {
        in.manualTime += dt;
        // Fim: duração pedida; sem duração, quando a animação (de sprite, ou a do modelo) termina uma vez.
        float len = in.manualDur;
        if (len <= 0) {
            if (in.manualAnim >= 0) {
                const AnimRT& a = anims[(size_t)in.manualAnim];
                len = a.fps > 0 ? (float)a.frames.size() / a.fps : 0;
            } else if (!t.modelPath.empty()) {
                auto m = loadModel(t.modelPath);
                int ai = m->findAnimation(in.manualModelAnim);
                len = ai >= 0 ? m->animations[(size_t)ai].duration : 0;
            }
        }
        if (in.manualTime >= len) in.manualActive = false;   // volta para a animação automática
    }
    AnimState s = AnimState::Idle;
    bool gravityBody = t.gravity() > 0;
    if (in.hurtTimer > 0) s = AnimState::Hurt;
    else if (in.climbing) s = AnimState::Climb;
    else if (in.attackTimer > 0) s = AnimState::Attack;
    else if (gravityBody && !in.onGround) s = in.vy < 0 ? AnimState::Jump : AnimState::Fall;
    else if (is3d && in.airborne) s = in.vz > 0 ? AnimState::Jump : AnimState::Fall;
    else if (std::fabs(in.vx) > 5 || (!gravityBody && std::fabs(in.vy) > 5)) s = AnimState::Walk;
    // Cadeia de substituição quando o estado não tem animação.
    int a = lk.anims[(int)s];
    if (s == AnimState::Attack && in.comboStep > 0 && in.comboStep <= 2 && lk.comboAnims[in.comboStep - 1] >= 0)
        a = lk.comboAnims[in.comboStep - 1];
    if (a < 0 && s == AnimState::Fall) a = lk.anims[(int)AnimState::Jump];
    if (a < 0 && s == AnimState::Climb) a = lk.anims[(int)AnimState::Walk];
    if (a < 0) a = lk.anims[(int)AnimState::Idle];
    if (s != in.state) {
        in.prevState = in.state;
        in.prevStateTime = in.stateTime;
        in.blendTime = 0;
        in.stateTime = 0;
    }
    in.stateTime += dt;
    in.blendTime += dt;
    if (s != in.state || a != in.curAnim) {
        in.state = s;
        if (a != in.curAnim) { in.curAnim = a; in.animTime = 0; in.animEndFired = false; }
    }
    // Escada parada: animação congelada.
    // Andar mais devagar = animação mais devagar (como o "blend" por velocidade da Godot), se o tipo pedir.
    float adt = dt;
    if (t.animBySpeed && s == AnimState::Walk) {
        float sp = std::sqrt(in.vx * in.vx + in.vy * in.vy), ref = std::max(1.f, t.platformer ? t.plat.speed : t.topdown ? t.td.speed : 100.f);
        adt *= clampf(sp / ref, 0.3f, 2.f);
    }
    if (!(in.climbing && std::fabs(in.vy) < 1 && std::fabs(in.vx) < 1)) in.animTime += adt;
    // Fim de animação (só as que não repetem).
    if (a >= 0 && !anims[(size_t)a].loop && !in.animEndFired && !anims[(size_t)a].frames.empty() &&
        in.animTime * anims[(size_t)a].fps >= (float)anims[(size_t)a].frames.size()) {
        in.animEndFired = true;
        animEnds_.push_back({in.uid, s});
    }
}

// Primeira pessoa: quem é o "dono" dos olhos (o jogador; senão quem a câmera segue).
static int fpOwner(const World& w) {
    int p = w.playerIndex();
    if (p >= 0) return p;
    for (size_t i = 0; i < w.instances.size(); ++i)
        if (!w.instances[i].dead && w.types[(size_t)w.instances[i].type].camera) return (int)i;
    return -1;
}

void World::lookBy(float dx, float dy) {
    if (!cam3d.firstPerson) return;
    cam3d.yaw = std::fmod(cam3d.yaw + dx * 180.f * cam3d.sensitivity + 360.f, 360.f);
    cam3d.look = clampf(cam3d.look - dy * 120.f * cam3d.sensitivity, -70.f, 70.f);
}

Vec3 World::lookDir() const {
    const float d2r = 3.14159265f / 180.f;
    float y = cam3d.yaw * d2r, l = cam3d.look * d2r;
    return Vec3(std::sin(y) * std::cos(l), std::cos(y) * std::cos(l), std::sin(l));
}

void World::snapCamera() {
    if (is3d && cam3d.firstPerson) {
        int o = fpOwner(*this);
        if (o >= 0) {
            Instance& in = instances[(size_t)o];
            cam3d.target = to3D(in.x, in.y, in.z + cam3d.eyeHeight * tileSize);
            in.heading = 180.f - cam3d.yaw;
        }
    } else if (is3d) {
        for (auto& in : instances) {
            const TypeRT& t = types[(size_t)in.type];
            if (t.camera && !in.dead) { cam3d.target = to3D(in.x, in.y, in.z + t.h * 0.5f); break; }
        }
    }
    float scale = viewH_ > 0 ? (float)viewH_ / (viewHeight / std::max(0.05f, zoom)) : 1.f;
    camera.scale = scale;
    float vw = viewW_ / scale, vh = viewH_ / scale;
    float tx = 0, ty = 0;
    bool found = false;
    for (auto& in : instances) {
        const TypeRT& t = types[(size_t)in.type];
        if (t.camera && !in.dead) {
            Vec2 pp = project(in.x, in.y);
            tx = pp.x - vw * 0.5f; ty = pp.y - t.h * 0.5f + t.cam.offsetY - vh * 0.5f; found = true; break;
        }
    }
    Rect db = drawBounds();
    if (!found) { tx = 0; ty = db.h - vh; }
    float mw = db.w, mh = db.h;
    camera.x = mw <= vw ? (mw - vw) * 0.5f : clampf(tx, 0, mw - vw);
    camera.y = mh <= vh ? (mh - vh) * 0.5f : clampf(ty, 0, mh - vh);
    camBaseX_ = camera.x;
    camBaseY_ = camera.y;
}

void World::updateCamera(float dt) {
    if (is3d && cam3d.firstPerson && !camOverride_) {
        int o = fpOwner(*this);
        if (o >= 0) {
            Instance& in = instances[(size_t)o];
            in.heading = 180.f - cam3d.yaw;   // o personagem vira para onde a câmera olha (tiro e golpe vão para lá)
            float sp = std::sqrt(in.vx * in.vx + in.vy * in.vy);
            if (sp > 5 && !in.airborne) cam3d.bob += dt * (6.f + sp / std::max(1.f, (float)tileSize) * 2.f);
            else cam3d.bob *= std::max(0.f, 1.f - dt * 6.f);
            float bobZ = std::sin(cam3d.bob * 2.f) * tileSize * 0.025f * std::min(1.f, sp / std::max(1.f, (float)tileSize * 2.f));
            Vec3 goal = to3D(in.x, in.y, in.z + cam3d.eyeHeight * tileSize + bobZ);
            // x/y seguem na hora (a mira não pode "arrastar"); a altura suaviza degraus.
            float kz = 1.f - std::exp(-18.f * dt);
            cam3d.target = Vec3(goal.x, goal.y, cam3d.target.z + (goal.z - cam3d.target.z) * kz);
        }
    } else if (is3d && camOverride_) {
        cam3d.target = to3D(camOx_, camOy_, cellTopAt(camOx_, camOy_) + tileSize * 0.5f);
    } else if (is3d) {
        for (auto& in : instances) {
            const TypeRT& t = types[(size_t)in.type];
            if (!t.camera || in.dead) continue;
            Vec3 goal = to3D(in.x, in.y, in.z + t.h * 0.5f);
            int p2 = t.isPlayer() ? player2Index() : -1;
            if (p2 >= 0 && &instances[(size_t)p2] != &in) {
                const Instance& o = instances[(size_t)p2];
                goal = (goal + to3D(o.x, o.y, o.z + t.h * 0.5f)) * 0.5f;
            }
            float k = 1.f - std::exp(-t.cam.smoothing * dt);
            cam3d.target = cam3d.target + (goal - cam3d.target) * k;
            break;
        }
    }
    // Deformações dos modelos 3D indo até o valor pedido.
    for (Instance& in : instances)
        for (auto& kv : in.morphs) {
            Instance::Morph& m = kv.second;
            if (m.value != m.target) m.value = m.rate > 0 ? approach(m.value, m.target, m.rate * dt) : m.target;
        }
    // Zoom suave (ação "Zoom da câmera"), mantendo o centro da visão.
    float oldScale = camera.scale;
    if (zoomRate > 0 && zoom != zoomTarget) zoom = approach(zoom, zoomTarget, zoomRate * dt);
    else zoom = zoomTarget;
    float scale = viewH_ > 0 ? (float)viewH_ / (viewHeight / std::max(0.05f, zoom)) : 1.f;
    if (oldScale > 0 && std::fabs(oldScale - scale) > 1e-6f) {
        camBaseX_ += viewW_ * 0.5f / oldScale - viewW_ * 0.5f / scale;
        camBaseY_ += viewH_ * 0.5f / oldScale - viewH_ * 0.5f / scale;
    }
    camera.scale = scale;
    float vw = viewW_ / scale, vh = viewH_ / scale;
    if (camOverride_) {   // cutscene: centro da visão no ponto pedido
        Vec2 pp = project(camOx_, camOy_);
        camBaseX_ = pp.x - vw * 0.5f;
        camBaseY_ = pp.y - vh * 0.5f;
    }
    for (auto& in : instances) {
        if (camOverride_) break;
        const TypeRT& t = types[(size_t)in.type];
        if (!t.camera || in.dead) continue;
        float fx = in.x, fy = in.y;
        int p2 = t.isPlayer() ? player2Index() : -1;   // 2 jogadores: a câmera fica no meio dos dois
        if (p2 >= 0 && &instances[(size_t)p2] != &in) { fx = (fx + instances[(size_t)p2].x) * 0.5f; fy = (fy + instances[(size_t)p2].y) * 0.5f; }
        Vec2 pp = project(fx, fy);
        float tx = pp.x - vw * 0.5f, ty = pp.y - t.h * 0.5f + t.cam.offsetY - vh * 0.5f;
        float k = 1.f - std::exp(-t.cam.smoothing * dt);
        camBaseX_ += (tx - camBaseX_) * k;
        camBaseY_ += (ty - camBaseY_) * k;
        break;
    }
    Rect db = drawBounds();
    float mw = db.w, mh = db.h;
    camBaseX_ = mw <= vw ? (mw - vw) * 0.5f : clampf(camBaseX_, 0, mw - vw);
    camBaseY_ = mh <= vh ? (mh - vh) * 0.5f : clampf(camBaseY_, 0, mh - vh);
    camera.x = camBaseX_;
    camera.y = camBaseY_;
    // Tremor de câmera: deslocamento aleatório que diminui até acabar (2D e 3D).
    cam3d.shake = Vec3();
    if (shakeTime > 0) {
        shakeTime -= dt;
        auto rnd = [&]() { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return (rng_ % 2001) / 1000.f - 1.f; };
        float m = shakeMag * (shakeDur > 0 ? clampf(shakeTime / shakeDur, 0.f, 1.f) : 1.f);
        float sx = rnd() * m, sy = rnd() * m;
        camera.x += sx;
        camera.y += sy;
        if (is3d) cam3d.shake = Vec3(sx, rnd() * m * 0.5f, sy);
    }
}

// ------------------------------------------------------------------ eventos

int World::resolveTarget(const std::string& t, int self, int other) const {
    if (t == "other") return other;
    if (t == "player") return playerIndex();
    return self;
}

static bool compare(double a, const std::string& op, double b) {
    if (op == "==") return std::fabs(a - b) < 1e-9;
    if (op == "!=") return std::fabs(a - b) >= 1e-9;
    if (op == "<") return a < b;
    if (op == "<=") return a <= b;
    if (op == ">") return a > b;
    return a >= b;
}

bool World::evalCondition(const Json& c, int& self, int& other) {
    const std::string ty = c.getStr("type");
    const std::string op = c.getStr("op", ">=");
    bool r = false;
    if (ty == "globalVar") {
        auto it = state.globals.find(c.getStr("name"));
        r = compare(it == state.globals.end() ? 0 : it->second, op, c.getNum("value"));
    } else if (ty == "item") {
        auto it = state.items.find(c.getStr("item"));
        r = compare(it == state.items.end() ? 0 : it->second, op, c.getNum("value"));
    } else if (ty == "selfVar") {
        int t = resolveTarget(c.getStr("target", "self"), self, other);
        double v = 0;
        if (t >= 0) {
            auto it = instances[(size_t)t].vars.find(c.getStr("name"));
            if (it != instances[(size_t)t].vars.end()) v = it->second;
        }
        r = t >= 0 && compare(v, op, c.getNum("value"));
    } else if (ty == "count") {
        int type = typeIndex(c.getStr("object"));
        int n = 0;
        for (auto& in : instances) if (!in.dead && in.type == type) ++n;
        for (auto& in : pending_) if (in.type == type) ++n;
        r = compare(n, op, c.getNum("value"));
    } else if (ty == "health") {
        int t = resolveTarget(c.getStr("target", "self"), self, other);
        r = t >= 0 && compare(instances[(size_t)t].hp, op, c.getNum("value"));
    } else if (ty == "ammo") {
        int t = resolveTarget(c.getStr("target", "player"), self, other);
        double v = 0;
        if (t >= 0) {
            const Instance& in = instances[(size_t)t];
            int k = weaponSlot(in, c.getStr("weapon"));
            if (k >= 0) {
                const ShooterP& w = types[(size_t)in.type].weapons[(size_t)k];
                double m = w.magazine > 0 ? in.wMag[(size_t)k] : 9999, rs = in.wReserve[(size_t)k] < 0 ? 9999 : in.wReserve[(size_t)k];
                std::string what = c.getStr("what", "total");
                v = what == "mag" ? m : what == "reserve" ? rs : std::min(9999.0, m + rs);
            }
        }
        r = t >= 0 && compare(v, op, c.getNum("value", 1));
    } else if (ty == "inGroup") {
        int t = resolveTarget(c.getStr("target", "other"), self, other);
        r = t >= 0 && inGroup(instances[(size_t)t].type, c.getStr("group"));
    } else if (ty == "raycast") {
        // Raio a partir do meio do objeto: parede, chão à frente, jogador, objetos ou um grupo.
        int t = resolveTarget(c.getStr("target", "self"), self, other);
        if (t >= 0) {
            const Instance& in = instances[(size_t)t];
            const TypeRT& tt = types[(size_t)in.type];
            float len = (float)c.getNum("distance", 3) * tileSize;
            std::string dir = c.getStr("direction", "front"), what = c.getStr("what", "wall");
            float fx = in.facingLeft ? -1.f : 1.f;
            float x = in.x, y = in.y - tt.h * 0.5f, dx = fx, dy = 0;
            if (dir == "up") { dx = 0; dy = -1; }
            else if (dir == "down") { dx = 0; dy = 1; y = in.y - 2; }
            else if (dir == "frontDown") { x = in.x + fx * (tt.w * 0.5f + 4); y = in.y - 2; dx = 0; dy = 1; }   // chão à frente
            else if (dir == "player") {
                int p = playerIndex();
                if (p >= 0) {
                    float px = instances[(size_t)p].x - x, py = instances[(size_t)p].y - types[(size_t)instances[(size_t)p].type].h * 0.5f - y;
                    float l = std::sqrt(px * px + py * py);
                    if (l > 1e-3f) { dx = px / l; dy = py / l; }
                }
            }
            r = raycast(x, y, dx, dy, len, what, t);
        }
    } else if (ty == "onGround") {
        int t = resolveTarget(c.getStr("target", "self"), self, other);
        r = t >= 0 && instances[(size_t)t].onGround;
    } else if (ty == "buttonHeld") {
        int i = inputFromName(c.getStr("input"));
        r = i >= 0 && dirHeld(i);
    } else if (ty == "questState") {
        auto it = state.quests.find(c.getStr("quest"));
        int s = it == state.quests.end() ? 0 : it->second;
        std::string want = c.getStr("state", "active");
        r = s == (want == "done" ? 2 : want == "active" ? 1 : 0);
    } else if (ty == "equipped") {
        const std::string item = c.getStr("item");
        for (auto& e : state.equipped) if (e.second == item) r = true;
    } else if (ty == "touching") {
        int t = resolveTarget(c.getStr("target", "player"), self, other);
        int type = typeIndex(c.getStr("object"));
        if (t >= 0 && type >= 0) {
            const Instance& a = instances[(size_t)t];
            Rect ab = a.box(types[(size_t)a.type]);
            for (auto& o : instances)
                if (&o != &a && !o.dead && o.type == type && ab.overlaps(o.box(types[(size_t)o.type]))) r = true;
        }
    } else if (ty == "lineOfSight") {
        int to = resolveTarget(c.getStr("to", "player"), self, other);
        float range = (float)c.getNum("range", 10) * tileSize;
        bool front = c.getBool("front", false);
        int watcherType = typeIndex(c.getStr("object"));
        if (watcherType >= 0) {
            // Algum objeto desse tipo enxerga o alvo? Quem enxergou vira "o próprio" (e o alvo "o outro")
            // quando a regra ainda não tem esses papéis (gatilhos "A todo momento", "A cada X segundos"...).
            for (size_t i = 0; i < instances.size() && to >= 0 && !r; ++i) {
                if (instances[i].type != watcherType || (int)i == to) continue;
                if (lineOfSight(instances[i], instances[(size_t)to], range, front)) {
                    r = true;
                    if (self < 0) self = (int)i;
                    if (other < 0) other = to;
                }
            }
        } else {
            int from = resolveTarget(c.getStr("target", "self"), self, other);
            r = from >= 0 && to >= 0 && from != to && lineOfSight(instances[(size_t)from], instances[(size_t)to], range, front);
        }
    } else if (ty == "hasSave") {
        r = hasSave();
    } else if (ty == "playerLevel") {
        r = compare(state.level, op, c.getNum("value", 1));
    } else if (ty == "scriptCheck") {
        r = scripts && scripts->call(c.getStr("function"), self, other);
    } else if (ty == "tweening") {
        int t = resolveTarget(c.getStr("target", "self"), self, other);
        r = t >= 0 && tweening(instances[(size_t)t].uid);
    } else if (ty == "chance") {
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        r = (rng_ % 10000) < (uint32_t)(clampf((float)c.getNum("percent", 50), 0, 100) * 100);
    } else {
        return false; // condição planejada / desconhecida nunca é verdadeira
    }
    return c.getBool("negate", false) ? !r : r;
}

// ------------------------------------------------------------------ animação suave (tweens)

int easeFromName(const std::string& n) {
    static const char* names[] = {"linear", "in", "out", "inOut", "back", "bounce", "elastic"};
    for (int i = 0; i < 7; ++i) if (n == names[i]) return i;
    return 3;
}

float easeValue(int ease, float t) {
    t = clampf(t, 0.f, 1.f);
    switch (ease) {
        case 0: return t;
        case 1: return t * t * t;
        case 2: { float u = 1 - t; return 1 - u * u * u; }
        case 4: {   // passa um pouco do destino e volta
            const float c1 = 1.70158f, c3 = c1 + 1;
            float u = t - 1;
            return 1 + c3 * u * u * u + c1 * u * u;
        }
        case 5: {   // quica no fim
            const float n1 = 7.5625f, d1 = 2.75f;
            if (t < 1 / d1) return n1 * t * t;
            if (t < 2 / d1) { t -= 1.5f / d1; return n1 * t * t + 0.75f; }
            if (t < 2.5f / d1) { t -= 2.25f / d1; return n1 * t * t + 0.9375f; }
            t -= 2.625f / d1;
            return n1 * t * t + 0.984375f;
        }
        case 6: {   // mola
            if (t <= 0 || t >= 1) return t;
            const float c4 = 2 * 3.14159265f / 3;
            return std::pow(2.f, -10 * t) * std::sin((t * 10 - 0.75f) * c4) + 1;
        }
        default: return t < 0.5f ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3.f) / 2;
    }
}

void World::addTween(int uid, Tween::Prop prop, float from, float to, float seconds, int ease, int loop, float delay) {
    // Um novo na mesma propriedade substitui o antigo.
    tweens.erase(std::remove_if(tweens.begin(), tweens.end(), [&](const Tween& t) { return t.uid == uid && t.prop == prop; }),
                 tweens.end());
    Tween t;
    t.uid = uid; t.prop = prop; t.from = from; t.to = to;
    t.dur = std::max(0.f, seconds); t.ease = ease; t.loop = loop; t.delay = std::max(0.f, delay);
    tweens.push_back(t);
}

bool World::tweening(int uid) const {
    for (auto& t : tweens) if (t.uid == uid && !t.done) return true;
    return false;
}

void World::updateTweens(float dt) {
    if (tweens.empty()) return;
    for (Tween& tw : tweens) {
        Instance* in = findInstance(tw.uid);
        if (!in || in->dead) { tw.done = true; continue; }
        float step = dt;
        if (tw.delay > 0) { tw.delay -= dt; if (tw.delay > 0) continue; step = -tw.delay; tw.delay = 0; }
        tw.t += step;
        float k;
        if (tw.dur <= 0) {
            k = 1;
            tw.done = true;
        } else if (tw.loop == 1) {
            k = easeValue(tw.ease, std::fmod(tw.t, tw.dur) / tw.dur);
        } else if (tw.loop == 2) {
            float ph = std::fmod(tw.t, 2 * tw.dur) / tw.dur;   // 0..2: ida e volta
            k = easeValue(tw.ease, ph <= 1 ? ph : 2 - ph);
        } else {
            k = easeValue(tw.ease, tw.t / tw.dur);
            if (tw.t >= tw.dur) { k = 1; tw.done = true; }
        }
        float v = tw.from + (tw.to - tw.from) * k;
        switch (tw.prop) {
            case Tween::X: in->x = v; break;
            case Tween::Y: in->y = v; break;
            case Tween::Z: in->z = v; break;
            case Tween::Look: in->look = std::max(0.f, v); break;
            case Tween::Fx: in->fxAmount = clampf(v, 0.f, 1.f); break;
            case Tween::Rot: in->rot = v; break;
            case Tween::Alpha: in->alpha = clampf(v, 0.f, 1.f); break;
        }
    }
    tweens.erase(std::remove_if(tweens.begin(), tweens.end(), [](const Tween& t) { return t.done; }), tweens.end());
}

// ------------------------------------------------------------------ som posicional

void World::spatial(float x, float y, float range, float& vol, float& pan) const {
    float lx, ly;
    int p = playerIndex();
    if (p >= 0) { lx = instances[(size_t)p].x; ly = instances[(size_t)p].y; }
    else if (is3d) { lx = cam3d.target.x; ly = -cam3d.target.y; }
    else { lx = camera.x + viewW_ * 0.5f / std::max(0.01f, camera.scale); ly = camera.y + viewH_ * 0.5f / std::max(0.01f, camera.scale); }
    float dx = x - lx, dy = y - ly;
    float d = std::sqrt(dx * dx + dy * dy);
    range = std::max(1.f, range);
    float k = clampf(1.f - d / range, 0.f, 1.f);
    vol = k * k;   // cai mais rápido perto do limite
    // Lado: em 3D pela direita da câmera; em 2D (e isométrico) pela tela.
    float side = dx;
    if (is3d) {
        float fx, fy, rx, ry;
        groundAxes(fx, fy, rx, ry);
        side = dx * rx + dy * ry;
    } else if (iso) {
        side = dx - dy;
    }
    pan = clampf(side / (range * 0.5f), -1.f, 1.f) * 0.85f;   // nunca 100% num ouvido só
}

std::vector<World::LoopCmd> World::ambientLoops() const {
    std::vector<LoopCmd> out;
    for (auto& in : instances) {
        if (in.dead || in.type < 0) continue;
        const TypeRT& t = types[(size_t)in.type];
        if (t.ambientPath.empty() || t.ambientRange <= 0) continue;
        LoopCmd lc{in.uid, t.ambientPath, 0, 0};
        spatial(in.x, in.y - t.h * 0.5f, t.ambientRange * tileSize, lc.vol, lc.pan);
        if (lc.vol > 0.01f) out.push_back(lc);
    }
    // Só os 4 mais altos (o celular tem poucos canais).
    std::sort(out.begin(), out.end(), [](const LoopCmd& a, const LoopCmd& b) { return a.vol > b.vol; });
    if (out.size() > 4) out.resize(4);
    return out;
}

// ------------------------------------------------------------------ minimapa

std::string World::minimapGrid(bool onlyExplored) const {
    std::string g((size_t)(cols * rows), ' ');
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            size_t i = (size_t)(r * cols + c);
            bool ow = false;
            char ch = ' ';
            bool floor = false, water = false;
            for (auto& l : layers) {
                if (l.kind != LayerKind::Tiles || l.tiles.empty()) continue;
                if (l.terrain) floor = true;
                if (l.tiles[i] < 0) continue;
                if (l.water) water = true; else floor = true;
            }
            if (tileSolidAt(c, r, &ow)) ch = ow ? '=' : '#';
            else if (water) ch = '~';
            else if (floor) ch = ',';
            if (onlyExplored && (explored.size() != g.size() || !explored[i])) ch = '?';
            g[i] = ch;
        }
    return g;
}

void World::updateExplored() {
    if (cols <= 0 || rows <= 0) return;
    if (explored.size() != (size_t)(cols * rows)) explored.assign((size_t)(cols * rows), 0);
    int p = playerIndex();
    if (p < 0) return;
    const Instance& in = instances[(size_t)p];
    int pc = (int)std::floor(in.x / tileSize), pr = (int)std::floor((in.y - 1) / tileSize);
    int R = (int)std::ceil(revealRadius);
    bool any = false;
    for (int r = std::max(0, pr - R); r <= std::min(rows - 1, pr + R); ++r)
        for (int c = std::max(0, pc - R); c <= std::min(cols - 1, pc + R); ++c) {
            if ((c - pc) * (c - pc) + (r - pr) * (r - pr) > revealRadius * revealRadius) continue;
            uint8_t& e = explored[(size_t)(r * cols + c)];
            if (!e) { e = 1; any = true; }
        }
    if (any) ++exploredRev;
}

// ------------------------------------------------------------------ máquina de estados dos inimigos

void World::smEnter(int idx, int state) {
    Instance& in = instances[(size_t)idx];
    const TypeRT& t = types[(size_t)in.type];
    if (state < 0 || state >= (int)t.states.size()) return;
    in.smState = state;
    in.smTime = 0;
    in.smWanderT = 0;
    if (in.smLastHp < 0) in.smLastHp = in.hp;
    const SMState& st = t.states[(size_t)state];
    for (auto& a : st.onEnter.items()) runAction(a, idx, -1);   // pode remover/criar objetos
    // Regras "Quando entrar no estado".
    for (auto& r : rules_)
        if (r.kind == TriggerKind::StateEnter && (r.typeA < 0 || r.typeA == instances[(size_t)idx].type) &&
            (r.str.empty() || r.str == st.id || r.str == st.name))
            runRule(r, idx, -1);
}

bool World::smCond(const Instance& in, const TypeRT& t, const SMTrans& tr, int target, float dt) {
    auto dist = [&]() {
        if (target < 0) return 1e30f;
        const Instance& tg = instances[(size_t)target];
        float dx = tg.x - in.x, dy = tg.y - in.y;
        return std::sqrt(dx * dx + dy * dy);
    };
    float tiles = tr.value * tileSize;
    switch (tr.cond) {
        case SMCond::Sees:
            return target >= 0 && dist() <= (tiles > 0 ? tiles : 1e30f) && lineOfSight(in, instances[(size_t)target], 0, false);
        case SMCond::NotSees:
            return target < 0 || dist() > (tiles > 0 ? tiles : 1e30f) || !lineOfSight(in, instances[(size_t)target], 0, false);
        case SMCond::Near: return dist() <= tiles;
        case SMCond::Far: return target < 0 || dist() > tiles;
        case SMCond::Time: return in.smTime >= tr.value;
        case SMCond::HpBelow: {
            float mx = effectiveMaxHp(in);
            return t.health && mx > 0 && in.hp / mx * 100.f <= tr.value;
        }
        case SMCond::Hurt: return in.smLastHp >= 0 && in.hp < in.smLastHp;
        case SMCond::NoTarget: return target < 0;
        case SMCond::AtHome: {
            float dx = in.ox - in.x, dy = in.oy - in.y;
            return std::sqrt(dx * dx + dy * dy) <= std::max(4.f, tiles > 0 ? tiles : tileSize * 0.5f);
        }
        case SMCond::Chance: {   // value% por segundo
            rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
            return (rng_ % 100000) / 100000.f < clampf(tr.value, 0, 100) / 100.f * dt;
        }
        case SMCond::Var: {
            auto it = in.vars.find(tr.var);
            return it != in.vars.end() && it->second >= tr.value;
        }
    }
    return false;
}

void World::runAction(const Json& a, int self, int other) {
    const std::string ty = a.getStr("type");
    auto target = [&]() { return resolveTarget(a.getStr("target", "self"), self, other); };
    if (ty == "_blueprint") {   // evento de um blueprint (regra gerada em compileBlueprints)
        runBlueprintEvent(a.getInt("g"), a.getInt("n"), self, other);
    } else if (ty == "addItem") {
        int& n = state.items[a.getStr("item")];
        n = std::max(0, n + a.getInt("amount", 1));
    } else if (ty == "removeItem") {
        int& n = state.items[a.getStr("item")];
        n = std::max(0, n - a.getInt("amount", 1));
        if (n == 0) {
            for (auto it = state.equipped.begin(); it != state.equipped.end();)
                it = it->second == a.getStr("item") ? state.equipped.erase(it) : std::next(it);
        }
    } else if (ty == "equip") {
        const std::string id = a.getStr("item");
        const Json* it = itemDef(id);
        if (it && state.items[id] > 0) {
            std::string slot = it->getStr("slot");
            if (slot.empty()) slot = id;
            state.equipped[slot] = id;
            int p = playerIndex();
            if (p >= 0 && it->getNum("maxHp") > 0) instances[(size_t)p].hp += (float)it->getNum("maxHp");
        }
    } else if (ty == "destroy") {
        int t = target();
        if (t >= 0) instances[(size_t)t].dead = true;
    } else if (ty == "damage") {
        int t = target();
        if (t >= 0) {
            float fromX = self >= 0 && self != t ? instances[(size_t)self].x
                        : other >= 0 && other != t ? instances[(size_t)other].x : instances[(size_t)t].x;
            damage(t, (float)a.getNum("amount", 1), fromX);
        }
    } else if (ty == "heal") {
        int t = target();
        if (t >= 0) {
            Instance& in = instances[(size_t)t];
            in.hp = std::min(effectiveMaxHp(in), in.hp + (float)a.getNum("amount", 1));
        }
    } else if (ty == "addAmmo" || ty == "giveWeapon") {
        int t = resolveTarget(a.getStr("target", "player"), self, other);
        if (t >= 0) {
            Instance& in = instances[(size_t)t];
            const TypeRT& tt = types[(size_t)in.type];
            int k = weaponSlot(in, a.getStr("weapon"));
            if (k >= 0) {
                const ShooterP& w = tt.weapons[(size_t)k];
                if (ty == "addAmmo") {
                    int n = std::max(0, (int)a.getNum("amount", 30));
                    if (in.wReserve[(size_t)k] >= 0) in.wReserve[(size_t)k] += n;
                    else if (w.magazine > 0) in.wMag[(size_t)k] = w.magazine;
                    if (tt.isPlayer() && n > 0) messages.push_back({"+" + std::to_string(n) + " balas (" + w.name + ")", 1.2f});
                } else {
                    bool had = in.wOwned[(size_t)k] != 0;
                    in.wOwned[(size_t)k] = 1;
                    if (a.getBool("select", true) && in.weapon != k) { in.weapon = k; in.reloadT = 0; }
                    if (tt.isPlayer() && !had) messages.push_back({"Nova arma: " + w.name, 1.6f});
                }
                syncWeapons(in, tt);
            }
        }
    } else if (ty == "setGlobal") {
        state.globals[a.getStr("name")] = a.getNum("value");
    } else if (ty == "addGlobal") {
        state.globals[a.getStr("name")] += a.getNum("amount", 1);
    } else if (ty == "setSelfVar") {
        int t = target();
        if (t >= 0) instances[(size_t)t].vars[a.getStr("name")] = a.getNum("value");
    } else if (ty == "addSelfVar") {
        int t = target();
        if (t >= 0) instances[(size_t)t].vars[a.getStr("name")] += a.getNum("amount", 1);
    } else if (ty == "setVelocity") {
        int t = target();
        if (t >= 0) {
            Instance& in = instances[(size_t)t];
            in.vx = (float)a.getNum("vx");
            in.vy = (float)a.getNum("vy");
            if (in.vy < 0) { in.onGround = false; in.jumpCut = true; }
        }
    } else if (ty == "spawn") {
        int type = typeIndex(a.getStr("object"));
        int at = resolveTarget(a.getStr("at", "self"), self, other);
        if (type >= 0) {
            Json j = Json::object();
            int maxUid = 0;
            for (auto& in : instances) maxUid = std::max(maxUid, in.uid);
            for (auto& in : pending_) maxUid = std::max(maxUid, in.uid);
            j["uid"] = maxUid + 1;
            j["type"] = a.getStr("object");
            float x = at >= 0 ? instances[(size_t)at].x : cols * tileSize * 0.5f;
            float y = at >= 0 ? instances[(size_t)at].y : rows * tileSize * 0.5f;
            j["x"] = x + a.getNum("dx");
            j["y"] = y + a.getNum("dy");
            Instance in = makeInstance(j);
            in.layer = at >= 0 ? instances[(size_t)at].layer : in.layer;
            pending_.push_back(in);
        }
    } else if (ty == "destroyAll") {
        // Remove todos os objetos de um tipo (grade que abre, barreira que cai), com faíscas opcionais.
        int type = typeIndex(a.getStr("object"));
        for (size_t i = 0; i < instances.size() && type >= 0; ++i) {
            Instance& o = instances[i];
            if (o.dead || o.type != type) continue;
            if (a.getBool("sparks", true)) {
                ParticleSpec sp = particlePreset(ParticlePreset::Dust);
                sp.burst = 18;
                for (int k = 0; k < 18; ++k) spawnParticle(sp, o.x, o.y, 4.f, o.layer);
            }
            o.dead = true;
        }
    } else if (ty == "layerVisible") {
        // Mostra/esconde uma camada da fase atual (pelo nome): ex.: a água escoando.
        for (auto& l : layers)
            if (l.name == a.getStr("layer") || l.id == a.getStr("layer")) l.visible = a.getBool("visible", false);
    } else if (ty == "dropLoot") {
        // Solta equipamentos gerados (baú, recompensa): no lugar do alvo (o próprio por padrão).
        int at = resolveTarget(a.getStr("at", "self"), self, other);
        int pi = playerIndex();
        int src = at >= 0 ? at : pi;
        if (src >= 0) {
            const Instance& o = instances[(size_t)src];
            int n = std::max(1, std::min(10, a.getInt("count", 1)));
            for (int k = 0; k < n; ++k)   // espalhados em círculo em volta
                dropLoot(o.x + (n > 1 ? std::cos(6.2832f * k / n) * 36.f : 0.f), o.y + 6 + (n > 1 ? std::sin(6.2832f * k / n) * 36.f : 0.f), o.layer,
                         makeLoot(std::max(state.level, sceneLevel) + a.getInt("levelBonus", 0), a.getInt("minRarity", 0),
                                  (float)a.getNum("luck", 1)));
        }
    } else if (ty == "goToScene") {
        if (findById(proj_->get("scenes"), a.getStr("scene"))) {
            pendingScene_ = a.getStr("scene");
            pendingTransition_ = a.getStr("transition", "default");
        }
    } else if (ty == "restartScene") {
        pendingRestart_ = true;
        pendingTransition_ = a.getStr("transition", "default");
    } else if (ty == "playSound") {
        const Json* s = findById(proj_->get("sounds"), a.getStr("sound"));
        if (s && !s->getStr("file").empty()) {
            SoundCmd sc;
            sc.path = joinPath(dir_, s->getStr("file"));
            sc.vol = clampf((float)a.getNum("volume", 1), 0.f, 1.f);
            // "De onde vem": som 3D/posicional (mais baixo longe, esquerda/direita pela posição).
            std::string from = a.getStr("from", "");
            if (!from.empty() && from != "none") {
                int t = resolveTarget(from, self, other);
                if (t >= 0) {
                    float v, pan;
                    spatial(instances[(size_t)t].x, instances[(size_t)t].y, (float)a.getNum("range", 12) * tileSize, v, pan);
                    sc.vol *= v;
                    sc.pan = pan;
                }
            }
            if (sc.vol > 0.01f && soundQueue.size() < 16) soundQueue.push_back(sc);
        }
    } else if (ty == "message") {
        messages.push_back({interpolate(a.getStr("text")), (float)std::max(0.2, a.getNum("seconds", 2))});
        if (messages.size() > 4) messages.erase(messages.begin());
    } else if (ty == "startQuest") {
        int& q = state.quests[a.getStr("quest")];
        if (q == 0) q = 1;
    } else if (ty == "completeQuest") {
        completeQuest(a.getStr("quest"));
    } else if (ty == "camera3d") {
        cam3d.yaw = std::fmod(cam3d.yaw + (float)a.getNum("turn", 0) + 360.f, 360.f);
        if (a.getNum("pitch", 0) > 0) cam3d.pitch = clampf((float)a.getNum("pitch"), 5, 89);
        if (a.getNum("distance", 0) > 0) cam3d.distance = (float)a.getNum("distance") * tileSize;
        std::string md = a.getStr("mode", "keep");
        if (is3d && (md == "orbit" || md == "firstPerson")) {
            bool fp = md == "firstPerson";
            if (fp != cam3d.firstPerson) { cam3d.firstPerson = fp; cam3d.look = 0; snapCamera(); }
        }
    } else if (ty == "emitParticles") {
        int t = target();
        if (t >= 0) {
            std::string pr = a.getStr("preset", "sparks");
            ParticlePreset p = pr == "smoke" ? ParticlePreset::Smoke : pr == "dust" ? ParticlePreset::Dust
                             : pr == "fire" ? ParticlePreset::Fire : pr == "rain" ? ParticlePreset::Rain
                             : pr == "snow" ? ParticlePreset::Snow : ParticlePreset::Sparks;
            ParticleSpec s = particlePreset(p);
            emitParticles(instances[(size_t)t], s, std::max(1, std::min(500, a.getInt("count", s.burst))));
        }
    } else if (ty == "setAnimation") {
        int t = target();
        if (t >= 0) {
            Instance& in = instances[(size_t)t];
            in.manualAnim = animIndex(a.getStr("animation"));
            in.manualModelAnim = a.getStr("modelAnim");
            // Sem nome de animação do modelo: usa o nome da animação de sprite (ex.: "Dançar" nos dois).
            if (in.manualModelAnim.empty() && in.manualAnim >= 0)
                if (const Json* an = findById(proj_->get("animations"), a.getStr("animation"))) in.manualModelAnim = an->getStr("name");
            in.manualTime = 0;
            in.manualDur = (float)std::max(0.0, a.getNum("seconds", 0));
            in.manualLoop = a.getBool("loop", false);
            in.manualActive = in.manualAnim >= 0 || !in.manualModelAnim.empty();
            in.animEndFired = false;
        }
    } else if (ty == "modelMorph") {
        int t = target();
        std::string name = a.getStr("morph");
        if (t >= 0 && !name.empty()) {
            Instance::Morph& m = instances[(size_t)t].morphs[name];
            m.target = clampf((float)a.getNum("weight", 1), 0.f, 1.f);
            float secs = (float)a.getNum("seconds", 0.3);
            m.rate = secs > 0.001f ? std::fabs(m.target - m.value) / secs : 0;
            if (m.rate <= 0) m.value = m.target;
        }
    } else if (ty == "cameraZoom") {
        zoomTarget = clampf((float)a.getNum("zoom", 1), 0.25f, 4.f);
        float secs = (float)a.getNum("seconds", 0.5);
        zoomRate = secs > 0.001f ? std::fabs(zoomTarget - zoom) / secs : 0;
    } else if (ty == "setBusVolume") {
        std::string b = a.getStr("bus", "music");
        setBus(b == "master" ? 0 : b == "sfx" ? 2 : 1, (float)a.getNum("volume", 1), (float)a.getNum("seconds", 0.5));
    } else if (ty == "changeMusic") {
        const Json* m = findById(proj_->get("sounds"), a.getStr("sound"));
        music = m && !m->getStr("file").empty() ? joinPath(dir_, m->getStr("file")) : std::string();
        musicFade = (float)std::max(0.0, a.getNum("seconds", 1.5));
    } else if (ty == "audioEffect") {
        audioEffect = a.getStr("effect", "");
        if (audioEffect == "none") audioEffect.clear();
    } else if (ty == "setText") {
        textVars[a.getStr("name", "nome")] = interpolate(a.getStr("value"));
    } else if (ty == "setLanguage") {
        language = a.getStr("language", "pt");
    } else if (ty == "playTimeline") {
        playTimeline(a.getStr("timeline"), target(), self);
    } else if (ty == "stopTimeline") {
        std::string id = a.getStr("timeline");
        const Json& tls = proj_->get("timelines");
        timelines.erase(std::remove_if(timelines.begin(), timelines.end(), [&](const TimelinePlay& p) {
            return id.empty() || (p.timeline >= 0 && (size_t)p.timeline < tls.size() && tls[(size_t)p.timeline].getStr("id") == id);
        }), timelines.end());
    } else if (ty == "leaveMark") {
        int t = target();
        if (t >= 0) {
            const Instance& in = instances[(size_t)t];
            std::string img = a.getStr("image");
            int sh = img.empty() ? -1 : sheetIndex(img);
            Color c = Color::fromHex(a.getStr("color", "#3a2a20").c_str(), Color(0.23f, 0.16f, 0.12f, 1));
            c.a = clampf((float)a.getNum("opacity", 0.8), 0.f, 1.f);
            addDecal(in.x, in.y - (is3d ? 0.f : 0.f), (float)a.getNum("size", 1) * tileSize, c, (float)a.getNum("seconds", 10), sh,
                     (int)a.getNum("frame", 0));
        }
    } else if (ty == "objectEffect") {
        int t = target();
        if (t >= 0) {
            static const char* fxNames[] = {"none", "flash", "tint", "gray", "dissolve", "hologram", "invert"};
            Instance& in = instances[(size_t)t];
            in.fx = 0;
            for (int k = 1; k < 7; ++k) if (a.getStr("effect") == fxNames[k]) in.fx = k;
            in.fxAmount = clampf((float)a.getNum("amount", 1), 0.f, 1.f);
            in.fxTime = 0;
            in.fxDur = (float)std::max(0.0, a.getNum("seconds", 0));
            if (in.fx == 4 && in.fxDur > 0) { addTween(in.uid, Tween::Fx, 0, in.fxAmount, in.fxDur, 0, 0, 0); in.fxAmount = 0; }
        }
    } else if (ty == "emitSignal") {
        if (signalQueue_.size() < 256) signalQueue_.push_back({a.getStr("signal"), self});
    } else if (ty == "attach") {
        int c = resolveTarget(a.getStr("child", "other"), self, other), p = resolveTarget(a.getStr("parent", "self"), self, other);
        if (c >= 0 && p >= 0 && c != p) attach(c, p);
    } else if (ty == "detach") {
        int t = target();
        if (t >= 0) instances[(size_t)t].parentUid = 0;
    } else if (ty == "destroyGroup") {
        for (auto& in : instances) if (!in.dead && inGroup(in.type, a.getStr("group"))) in.dead = true;
    } else if (ty == "showScreen") {
        showScreen(a.getStr("screen"), true);
    } else if (ty == "hideScreen") {
        if (a.getStr("screen").empty()) {
            std::vector<std::string> all = openScreens;
            for (auto& id : all) showScreen(id, false);
        } else {
            showScreen(a.getStr("screen"), false);
        }
    } else if (ty == "playVideo") {
        if (const Json* v = findById(proj_->get("videos"), a.getStr("video"))) {
            pendingVideo = joinPath(dir_, v->getStr("file"));
            pendingVideoSkip = a.getBool("skippable", true);
            paused = true;   // o jogo espera o vídeo acabar (o app despausa)
        }
    } else if (ty == "physicsPush") {
        int t = target();
        if (t >= 0) {
            Instance& in = instances[(size_t)t];
            in.vx += (float)a.getNum("dx", 0) * tileSize;
            // 3D: "para cima" (dy negativo) vira pulo (altura); dz empurra para frente/trás no chão.
            if (is3d) { in.vz -= (float)a.getNum("dy", -5) * tileSize; in.vy += (float)a.getNum("dz", 0) * tileSize; in.airborne = true; }
            else in.vy += (float)a.getNum("dy", -5) * tileSize;
            in.angVel += (float)a.getNum("spin", 0);
        }
    } else if (ty == "screenEffect") {
        setPostFx(a.getStr("effect", "grayscale"), (float)a.getNum("value", 1), (float)a.getNum("seconds", 0.5));
    } else if (ty == "screenShader") {
        post.shaderId = a.getStr("shader");
        post.shaderCode = shaderCode(post.shaderId);
    } else if (ty == "lights2d") {
        if (!is3d) {
            lighting2d.enabled = a.getBool("enabled", true);
            lighting2d.ambient = Color::fromHex(a.getStr("ambient", "#3a3a55").c_str(), lighting2d.ambient);
        }
    } else if (ty == "cameraShake") {
        shakeMag = (float)std::max(0.0, a.getNum("intensity", 6));
        shakeTime = shakeDur = (float)std::max(0.0, a.getNum("seconds", 0.4));
    } else if (ty == "tweenMove" || ty == "tweenRotate" || ty == "tweenScale" || ty == "tweenFade") {
        int t = target();
        if (t >= 0) {
            Instance& in = instances[(size_t)t];
            float secs = (float)a.getNum("seconds", 1), delay = (float)a.getNum("delay", 0);
            int ease = easeFromName(a.getStr("ease", "inOut"));
            std::string lp = a.getStr("loop", "once");
            int loop = lp == "repeat" ? 1 : lp == "pingpong" ? 2 : 0;
            if (ty == "tweenMove") {
                float dx = (float)a.getNum("dx") * tileSize, dy = (float)a.getNum("dy") * tileSize, dz = (float)a.getNum("dz") * tileSize;
                if (dx != 0) addTween(in.uid, Tween::X, in.x, in.x + dx, secs, ease, loop, delay);
                if (dy != 0) addTween(in.uid, Tween::Y, in.y, in.y + dy, secs, ease, loop, delay);
                if (dz != 0) addTween(in.uid, Tween::Z, in.z, in.z + dz, secs, ease, loop, delay);
            } else if (ty == "tweenRotate") {
                addTween(in.uid, Tween::Rot, in.rot, in.rot + (float)a.getNum("degrees", 360), secs, ease, loop, delay);
            } else if (ty == "tweenScale") {
                addTween(in.uid, Tween::Look, in.look, (float)std::max(0.0, a.getNum("size", 1.5)), secs, ease, loop, delay);
            } else {
                addTween(in.uid, Tween::Alpha, in.alpha, clampf((float)a.getNum("opacity", 0), 0.f, 1.f), secs, ease, loop, delay);
            }
        }
    } else if (ty == "copyLook") {
        int t = target();
        if (t >= 0) {
            Instance& in = instances[(size_t)t];
            int lt = typeIndex(a.getStr("object"));
            in.lookType = lt == in.type ? -1 : lt;
            in.curAnim = -1;   // escolhe a animação da aparência nova no próximo passo
        }
    } else if (ty == "addExp") {
        gainExp(a.getNum("amount", 10));
    } else if (ty == "setClass") {
        for (auto& c : rpg.classes) if (c.id == a.getStr("class")) {
            state.cls = c.id;
            int p = playerIndex();
            if (p >= 0) { RpgStats s = rpgStats(); instances[(size_t)p].maxHp = s.maxHp; instances[(size_t)p].hp = s.maxHp; state.mp = s.maxMp; }
        }
    } else if (ty == "restoreMp") {
        state.mp = std::min(rpgStats().maxMp, std::max(0.f, state.mp) + (float)a.getNum("amount", 9999));
    } else if (ty == "runScript") {
        if (scripts) scripts->call(a.getStr("function"), self, other);
        else if (!a.getStr("function").empty()) lastError = "Script: nenhum script no projeto";
    } else if (ty == "stopTweens") {
        int t = target();
        if (t >= 0) {
            int uid = instances[(size_t)t].uid;
            tweens.erase(std::remove_if(tweens.begin(), tweens.end(), [&](const Tween& tw) { return tw.uid == uid; }), tweens.end());
        }
    } else if (ty == "slowMotion") {
        slowScale = clampf((float)a.getNum("speed", 0.3), 0.05f, 1.f);
        slowTime = (float)std::max(0.0, a.getNum("seconds", 1));
    } else if (ty == "freezeFrame") {
        freezeTime = clampf((float)a.getNum("seconds", 0.08), 0.f, 2.f);
    } else if (ty == "vibrate") {
        int ms = (int)clampf((float)a.getNum("ms", 60), 1, 2000);
        if (vibrateQueue.size() < 8) vibrateQueue.push_back(ms);
    } else if (ty == "saveGame") {
        if (saveGame()) {
            if (a.getBool("notify", true)) messages.push_back({"Progresso salvo", 1.5f});
        } else {
            lastError = "Não foi possível salvar o progresso";
        }
    } else if (ty == "loadGame") {
        pendingLoad_ = true;
    } else if (ty == "playCutscene") {
        startCutscene(a.getStr("cutscene"));
    } else if (ty == "showDialog") {
        startDialog(a.getStr("dialog"));
    } else if (ty == "endGame") {
        ended = true;
        endedText = a.getStr("text", "Fim");
    }
    // Ações planejadas não fazem nada no runtime.
}

void World::runRule(RuleRT& r, int self, int other) {
    for (auto& c : r.json->get("conditions").items())   // (a condição pode definir self/other)
        if (!evalCondition(c, self, other)) return;
    {   // Depurador: "aos 3,25 s: Pegar moeda (Moeda #12)"
        char buf[48];
        std::snprintf(buf, sizeof buf, "%.2fs  ", time);
        std::string line = buf + r.json->getStr("name", "regra");
        if (self >= 0 && self < (int)instances.size())
            line += " (" + types[(size_t)instances[(size_t)self].type].name + " #" + std::to_string(instances[(size_t)self].uid) + ")";
        if (ruleLog.size() >= 40) ruleLog.erase(ruleLog.begin());
        ruleLog.push_back(line);
    }
    for (auto& a : r.json->get("actions").items()) runAction(a, self, other);
}

void World::runRules(TriggerKind kind, int input) {
    for (auto& r : rules_) {
        if (r.kind != kind) continue;
        if (kind == TriggerKind::Button && r.input != input) continue;
        runRule(r, -1, -1);
    }
}

void World::detectCollisions() {
    std::set<uint64_t> now;
    for (size_t ri = 0; ri < rules_.size(); ++ri) {
        RuleRT& r = rules_[ri];
        if (r.kind != TriggerKind::Collision || (r.typeA < 0 && r.groupA.empty()) || (r.typeB < 0 && r.groupB.empty())) continue;
        for (size_t i = 0; i < instances.size(); ++i) {
            if (instances[i].dead || !typeMatches(instances[i].type, r.typeA, r.groupA)) continue;
            for (size_t j = 0; j < instances.size(); ++j) {
                if (i == j || instances[j].dead || !typeMatches(instances[j].type, r.typeB, r.groupB)) continue;
                Instance& a = instances[i];
                Instance& b = instances[j];
                if (!a.box(types[(size_t)a.type]).overlaps(b.box(types[(size_t)b.type]))) continue;
                uint64_t key = ((uint64_t)ri << 48) | ((uint64_t)(a.uid & 0xFFFFFF) << 24) | (uint64_t)(b.uid & 0xFFFFFF);
                now.insert(key);
                if (!contacts_.count(key)) runRule(r, (int)i, (int)j);
                if (pendingRestart_ || !pendingScene_.empty()) break;
            }
        }
    }
    // Áreas: o jogador entra, fica dentro (a cada passo) ou sai de um objeto do tipo (ou grupo) da área.
    std::set<uint64_t> inside;
    for (size_t ri = 0; ri < rules_.size(); ++ri) {
        RuleRT& r = rules_[ri];
        bool area = r.kind == TriggerKind::EnterArea || r.kind == TriggerKind::ExitArea || r.kind == TriggerKind::InArea;
        if (!area || (r.typeB < 0 && r.groupB.empty())) continue;
        for (size_t i = 0; i < instances.size(); ++i) {
            Instance& a = instances[i];
            if (a.dead || !types[(size_t)a.type].isPlayer()) continue;
            for (size_t j = 0; j < instances.size(); ++j) {
                Instance& b = instances[j];
                if (i == j || b.dead || !typeMatches(b.type, r.typeB, r.groupB)) continue;
                if (!a.box(types[(size_t)a.type]).overlaps(b.box(types[(size_t)b.type]))) continue;
                uint64_t key = ((uint64_t)ri << 48) | ((uint64_t)(a.uid & 0xFFFFFF) << 24) | (uint64_t)(b.uid & 0xFFFFFF);
                inside.insert(key);
                bool was = areaInside_.count(key) > 0;
                if ((r.kind == TriggerKind::EnterArea && !was) || r.kind == TriggerKind::InArea) runRule(r, (int)i, (int)j);
            }
        }
    }
    for (uint64_t key : areaInside_) {   // saiu: estava dentro e agora não está
        if (inside.count(key)) continue;
        size_t ri = (size_t)(key >> 48);
        if (ri >= rules_.size() || rules_[ri].kind != TriggerKind::ExitArea) continue;
        int pu = (int)((key >> 24) & 0xFFFFFF), au = (int)(key & 0xFFFFFF), pi = -1, ai = -1;
        for (size_t k = 0; k < instances.size(); ++k) {
            if ((instances[k].uid & 0xFFFFFF) == pu) pi = (int)k;
            if ((instances[k].uid & 0xFFFFFF) == au) ai = (int)k;
        }
        if (pi >= 0) runRule(rules_[ri], pi, ai);
    }
    areaInside_.swap(inside);
    contacts_.swap(now);
}

void World::processDeaths() {
    while (!deathQueue_.empty()) {
        std::vector<int> q;
        q.swap(deathQueue_);
        for (int uid : q) {
            int idx = -1;
            for (size_t i = 0; i < instances.size(); ++i) if (instances[i].uid == uid) idx = (int)i;
            if (idx < 0) continue;
            // Inimigo derrotado: conta, e com RPG dá EXP (ou solta uma gema) e ouro.
            {
                Instance& d = instances[(size_t)idx];
                const TypeRT& dt2 = types[(size_t)d.type];
                if (dt2.health && dt2.hp.team != Team::Player && dt2.hp.team != Team::Neutral) onEnemyKilled(d, dt2);
            }
            for (auto& r : rules_) {
                if (r.kind == TriggerKind::Death && (r.typeA < 0 || r.typeA == instances[(size_t)idx].type))
                    runRule(r, idx, -1);
            }
        }
    }
}

void World::applySceneChange() {
    if (pendingLoad_) {
        pendingLoad_ = false;
        pendingScene_.clear();
        pendingRestart_ = false;
        loadGame();
        return;
    }
    std::string target = !pendingScene_.empty() ? pendingScene_ : (pendingRestart_ ? sceneId : "");
    if (target.empty()) return;
    // Transição: a da ação, ou a padrão do projeto (Configurações → Transição entre fases).
    const Json& tr = proj_->get("settings").get("transition");
    std::string type = pendingTransition_;
    if (type.empty() || type == "default") type = tr.getStr("type", "none");
    pendingTransition_.clear();
    if (type == "fade" || type == "wipe" || type == "circle") {
        pendingScene_.clear();
        pendingRestart_ = false;
        startTransition(type, (float)tr.getNum("seconds", 0.8), target);
        return;
    }
    std::string err;
    if (!loadScene(target, err)) lastError = err;
    sceneChanged = true;
}

void World::startTransition(const std::string& type, float seconds, const std::string& target) {
    if (transition.phase == 1) return;   // já fechando
    transition.type = type;
    transition.half = std::max(0.05f, seconds * 0.5f);
    // Se estava abrindo, fecha a partir de onde está (sem piscar).
    transition.t = transition.phase == 2 ? transition.amount * transition.half : 0;
    transition.phase = 1;
    transition.target = target;
    transition.color = Color::fromHex(proj_->get("settings").get("transition").getStr("color", "#000000").c_str());
    transitionCenter();
}

// Centro do círculo: o personagem com câmera na tela (3D: um pouco abaixo do meio, onde ele fica).
void World::transitionCenter() {
    transition.cx = 0.5f;
    transition.cy = is3d ? 0.55f : 0.5f;
    if (is3d || viewW_ <= 0 || viewH_ <= 0 || camera.scale <= 0) return;
    for (auto& in : instances) {
        const TypeRT& t = types[(size_t)in.type];
        if (!t.camera || in.dead) continue;
        Vec2 pp = project(in.x, in.y - t.h * 0.5f);
        transition.cx = clampf((pp.x - camera.x) * camera.scale / viewW_, 0.f, 1.f);
        transition.cy = clampf((pp.y - camera.y) * camera.scale / viewH_, 0.f, 1.f);
        break;
    }
}

void World::updateTransition(float dt) {
    Transition& tr = transition;
    tr.t += dt;
    if (tr.phase == 1) {
        tr.amount = clampf(tr.t / tr.half, 0.f, 1.f);
        if (tr.t >= tr.half) {
            std::string err;
            if (!loadScene(tr.target, err)) lastError = err;
            sceneChanged = true;
            tr.phase = 2;
            tr.t = 0;
            tr.amount = 1;
            transitionCenter();
        }
    } else if (tr.phase == 2) {
        tr.amount = 1.f - clampf(tr.t / tr.half, 0.f, 1.f);
        if (tr.t >= tr.half) { tr.phase = 0; tr.amount = 0; }
    }
}

// ------------------------------------------------------------------ etapa 4: novos comportamentos

Team World::teamOf(const Instance& in) const {
    const TypeRT& t = types[(size_t)in.type];
    if (t.projectile && in.ownerTeam >= 0) return (Team)in.ownerTeam;
    if (t.health) return t.hp.team;
    return t.isPlayer() ? Team::Player : (t.projectile ? Team::Neutral : Team::Enemy);
}

// Plataformas móveis: vão e voltam e carregam quem está em cima.
const PathRT* World::findPath(const std::string& id) const {
    for (auto& p : paths) if (p.id == id) return &p;
    return nullptr;
}

bool World::pathVelocity(Instance& in, const TypeRT& t, float dt, bool onlyX, float& vx, float& vy) {
    vx = vy = 0;
    const PathRT* pa = t.followPath ? findPath(t.fpath.path) : nullptr;
    if (!pa || pa->points.size() < 2) return false;
    const auto& pts = pa->points;
    int n = (int)pts.size();
    if (in.pathTarget < 0 || in.pathTarget >= n) {
        // Começa indo para o ponto mais perto.
        float best = 1e30f;
        for (int k = 0; k < n; ++k) {
            float dx = pts[(size_t)k].x - in.x, dy = onlyX ? 0.f : pts[(size_t)k].y - in.y;
            float d = dx * dx + dy * dy;
            if (d < best) { best = d; in.pathTarget = k; }
        }
        in.pathDir = 1;
        // Já está em cima do ponto mais perto: parte direto para o próximo (sem esperar no começo).
        Vec2 st = pts[(size_t)in.pathTarget];
        float sdx = st.x - in.x, sdy = onlyX ? 0.f : st.y - in.y;
        if (sdx * sdx + sdy * sdy < 4.f) {
            int next = in.pathTarget + 1;
            if (next >= n) { next = t.fpath.mode == 0 ? 0 : n - 2; in.pathDir = t.fpath.mode == 1 ? -1 : 1; }
            in.pathTarget = std::max(0, next);
        }
    }
    if (in.pathDone) return true;
    if (in.pathWait > 0) { in.pathWait -= dt; return true; }
    Vec2 tg = pts[(size_t)in.pathTarget];
    float dx = tg.x - in.x, dy = onlyX ? 0.f : tg.y - in.y;
    float d = std::sqrt(dx * dx + dy * dy);
    float speed = t.fpath.speed;
    if (d <= std::max(1.5f, speed * dt)) {
        // Chegou: espera e escolhe o próximo ponto conforme o modo.
        in.pathWait = t.fpath.wait;
        int next = in.pathTarget + in.pathDir;
        if (t.fpath.mode == 0) next = (next % n + n) % n;
        else if (t.fpath.mode == 1) {
            if (next >= n || next < 0) { in.pathDir = -in.pathDir; next = in.pathTarget + in.pathDir; }
        } else if (next >= n) {
            in.pathDone = true;
            next = n - 1;
        }
        in.pathTarget = next;
        // Último passo exato até o ponto (sem passar dele).
        vx = dt > 0 ? dx / dt : 0;
        vy = dt > 0 ? dy / dt : 0;
        return true;
    }
    vx = dx / d * speed;
    vy = dy / d * speed;
    return true;
}

void World::updatePlatforms(float dt) {
    oneWayRects_.clear();
    for (size_t i = 0; i < instances.size(); ++i) {
        Instance& p = instances[i];
        const TypeRT& t = types[(size_t)p.type];
        // Seguem caminho por conta própria (sem física): plataformas e objetos sem movimento próprio.
        bool kinematicPath = t.followPath && !t.moves();
        if (p.dead || (!t.movingPlatform && !kinematicPath)) continue;
        float len = std::sqrt(t.plt.dx * t.plt.dx + t.plt.dy * t.plt.dy);
        Rect before = p.box(t);
        float pvx = 0, pvy = 0;
        if (kinematicPath && pathVelocity(p, t, dt, false, pvx, pvy)) {
            p.pdx = pvx * dt;
            p.pdy = pvy * dt;
            p.x += p.pdx;
            p.y += p.pdy;
            if (std::fabs(pvx) + std::fabs(pvy) > 1) p.heading = std::atan2(pvx, pvy) * 57.2957795f;
            if (pvx < -1) p.facingLeft = true;
            else if (pvx > 1) p.facingLeft = false;
            if (!t.movingPlatform) continue;
        } else if (!t.movingPlatform) {
            continue;
        } else if (len > 0.01f) {
            p.travel = std::fmod(p.travel + t.plt.speed * dt, 2 * len);
            float s = p.travel <= len ? p.travel : 2 * len - p.travel;   // vai e volta
            float nx = p.ox + t.plt.dx * s / len, ny = p.oy + t.plt.dy * s / len;
            p.pdx = nx - p.x;
            p.pdy = ny - p.y;
            p.x = nx;
            p.y = ny;
        }
        // Quem estava em pé em cima é carregado junto.
        for (size_t j = 0; j < instances.size(); ++j) {
            Instance& o = instances[j];
            const TypeRT& ot = types[(size_t)o.type];
            if (j == i || o.dead || ot.gravity() <= 0 || o.climbing || o.vy < 0) continue;
            Rect ob = o.box(ot);
            if (std::fabs(ob.bottom() - before.y) <= 1.5f && ob.right() > before.x && ob.x < before.right()) {
                o.x += p.pdx;
                o.y = p.box(t).y;
            }
        }
        oneWayRects_.push_back(p.box(t));
    }
}

void World::spawnProjectile(const Instance& s, const TypeRT& st, const ShooterP& wp) {
    int pt = wp.projectileType;
    if (pt < 0) return;
    const TypeRT& t = types[(size_t)pt];
    Json j = Json::object();
    int maxUid = 0;
    for (auto& in : instances) maxUid = std::max(maxUid, in.uid);
    for (auto& in : pending_) maxUid = std::max(maxUid, in.uid);
    j["uid"] = maxUid + 1;
    j["type"] = t.id;
    float dir = s.facingLeft ? -1.f : 1.f;
    // 3D: o tiro sai na direção em que o atirador olha (heading; em primeira pessoa, a da câmera).
    float hx = dir, hy = 0;
    if (is3d) {
        float h = s.heading * 3.14159265f / 180.f;
        hx = std::sin(h); hy = std::cos(h);
    }
    float off = st.w * 0.5f + t.w * 0.5f + 1;
    // Primeira pessoa: o tiro do jogador nasce um pouco à frente (colado na câmera ele cobriria a tela).
    const bool fpShooter = is3d && cam3d.firstPerson && playerIndex() >= 0 && &s == &instances[(size_t)playerIndex()];
    if (fpShooter) off += tileSize * 0.6f;
    j["x"] = s.x + hx * off;
    j["y"] = is3d ? s.y + hy * off : s.y - wp.offsetY + t.h * 0.5f;   // 3D: a altura vai em z
    Instance p = makeInstance(j);
    if (is3d) {
        p.z = s.z + wp.offsetY - t.h * 0.5f;
        // Primeira pessoa: o tiro do jogador sai um pouco abaixo dos olhos (aparece no meio da tela).
        if (fpShooter)
            p.z = std::max(0.f, s.z + cam3d.eyeHeight * tileSize - t.h * 0.5f - tileSize * 0.12f);
        p.heading = s.heading;
    }
    p.layer = s.layer;
    p.facingLeft = s.facingLeft;
    float speed = t.projectile ? t.proj.speed : 300;
    p.vx = hx * speed;
    p.vy = hy * speed;
    p.life = t.projectile ? t.proj.lifetime : 2;
    int team = t.projectile ? t.proj.team : -1;
    p.ownerTeam = team >= 0 ? team : (int)teamOf(s);
    pending_.push_back(p);
}

int World::findTarget(const Instance& in, int targetType) const {
    if (targetType < 0) return playerIndex();
    int best = -1;
    float bd = 1e30f;
    for (size_t i = 0; i < instances.size(); ++i) {
        const Instance& o = instances[i];
        if (o.dead || o.type != targetType) continue;
        float d = std::fabs(o.x - in.x) + std::fabs(o.y - in.y);
        if (d < bd) { bd = d; best = (int)i; }
    }
    return best;
}

// Armas de um objeto que atira: pente cheio, reserva inicial e quais ele já tem.
// O jogador continua com a munição que tinha (entre fases e no progresso salvo).
void World::initWeapons(Instance& in, const TypeRT& t) {
    size_t n = t.weapons.size();
    in.wMag.assign(n, 0); in.wReserve.assign(n, 0); in.wOwned.assign(n, 0);
    in.weapon = 0; in.reloadT = 0;
    if (!n) return;
    bool player = t.isPlayer();
    int first = -1;
    for (size_t k = 0; k < n; ++k) {
        const ShooterP& w = t.weapons[k];
        in.wMag[k] = w.magazine;
        in.wReserve[k] = w.reserve;
        in.wOwned[k] = w.owned || !player;   // inimigos usam qualquer arma que tenham
        if (player) {
            auto it = state.weapons.find(w.name);
            if (it != state.weapons.end()) {
                in.wMag[k] = std::min(it->second.mag, w.magazine);
                in.wReserve[k] = w.reserve < 0 ? -1 : it->second.reserve;
                in.wOwned[k] = it->second.owned;
            }
            if (in.wOwned[k] && w.name == state.weapon) in.weapon = (int)k;
        }
        if (in.wOwned[k] && first < 0) first = (int)k;
    }
    if (!in.wOwned[(size_t)in.weapon] && first >= 0) in.weapon = first;
}

// Arma pelo nome (vazio = a da mão); -1 se o objeto não tem essa arma.
int World::weaponSlot(const Instance& in, const std::string& name) const {
    if (in.type < 0) return -1;
    const TypeRT& t = types[(size_t)in.type];
    if (t.weapons.empty() || in.wMag.size() != t.weapons.size()) return -1;
    if (name.empty()) return in.weapon;
    for (size_t k = 0; k < t.weapons.size(); ++k) if (t.weapons[k].name == name) return (int)k;
    std::string low = name;
    for (auto& ch : low) ch = (char)std::tolower((unsigned char)ch);
    for (size_t k = 0; k < t.weapons.size(); ++k) {
        std::string n = t.weapons[k].name;
        for (auto& ch : n) ch = (char)std::tolower((unsigned char)ch);
        if (n == low) return (int)k;
    }
    return -1;
}

void World::syncWeapons(const Instance& in, const TypeRT& t) {
    if (!t.isPlayer() || t.weapons.empty() || in.wMag.size() != t.weapons.size()) return;
    for (size_t k = 0; k < t.weapons.size(); ++k)
        state.weapons[t.weapons[k].name] = WeaponSave{in.wMag[k], in.wReserve[k], in.wOwned[k] != 0};
    state.weapon = t.weapons[(size_t)in.weapon].name;
}

void World::updateShooter(Instance& in, const TypeRT& t, float dt) {
    in.shootCooldown -= dt;
    if (t.weapons.empty()) return;
    if (in.wMag.size() != t.weapons.size()) initWeapons(in, t);
    size_t n = t.weapons.size();
    bool player = t.isPlayer();
    bool changed = false;
    // Trocar de arma: vai para a próxima que o jogador tem (cancela a recarga).
    if (player && n > 1) {
        int sw = t.weapons[(size_t)in.weapon].switchInput;
        if (sw >= 0 && pressed_[sw]) {
            for (size_t k = 1; k < n; ++k) {
                size_t c = ((size_t)in.weapon + k) % n;
                if (in.wOwned[c]) {
                    in.weapon = (int)c;
                    in.reloadT = 0;
                    in.shootCooldown = std::max(in.shootCooldown, 0.25f);
                    changed = true;
                    break;
                }
            }
        }
    }
    const ShooterP& w = t.weapons[(size_t)in.weapon];
    int& mag = in.wMag[(size_t)in.weapon];
    int& res = in.wReserve[(size_t)in.weapon];
    // Recarga: ao apertar o botão (pente não cheio) ou sozinha quando o pente acaba.
    if (w.magazine > 0) {
        if (in.reloadT > 0) {
            in.reloadT -= dt;
            if (in.reloadT <= 0) {
                in.reloadT = 0;
                int need = w.magazine - mag;
                int take = res < 0 ? need : std::min(need, res);
                mag += take;
                if (res >= 0) res -= take;
                changed = true;
            }
        } else {
            bool want = mag <= 0 || (player && w.reloadInput >= 0 && w.reloadInput != w.input && pressed_[w.reloadInput]);
            if (want && mag < w.magazine && res != 0) {
                in.reloadT = std::max(0.01f, w.reloadTime);
                if (player) messages.push_back({"Recarregando…", std::max(0.6f, w.reloadTime)});
            }
        }
    }
    if (changed) syncWeapons(in, t);
    if (in.shootCooldown > 0 || in.hurtTimer > 0 || w.projectileType < 0 || in.reloadT > 0) return;
    if (!in.wOwned[(size_t)in.weapon]) return;
    bool fire = false;
    if (player) {
        fire = w.input >= 0 && (pressed_[w.input] || (w.automatic && held_[w.input]));
    } else {
        // Inimigo atira quando o alvo está no alcance e mais ou menos na mesma altura.
        int tg = findTarget(in, t.ai ? t.aiP.targetType : -1);
        if (tg >= 0 && is3d) {   // 3D: mira no alvo em qualquer direção do chão
            const Instance& o = instances[(size_t)tg];
            float dx = o.x - in.x, dy = o.y - in.y;
            if (dx * dx + dy * dy <= w.range * w.range) {
                in.heading = std::atan2(dx, dy) * 57.2957795f;
                in.facingLeft = dx < 0;
                fire = true;
            }
        } else if (tg >= 0) {
            const Instance& o = instances[(size_t)tg];
            const TypeRT& ot = types[(size_t)o.type];
            float dx = o.x - in.x, dy = (o.y - ot.h * 0.5f) - (in.y - w.offsetY);
            if (std::fabs(dx) <= w.range && std::fabs(dy) <= std::max(24.f, ot.h)) {
                in.facingLeft = dx < 0;
                fire = true;
            }
        }
    }
    if (!fire) return;
    if (w.magazine > 0 && mag <= 0) {   // sem balas e sem reserva: só avisa
        if (player && res == 0) messages.push_back({"Sem munição!", 1.f});
        in.shootCooldown = w.cooldown;
        return;
    }
    spawnProjectile(in, t, w);
    in.shootCooldown = w.cooldown;
    if (w.magazine > 0) {
        --mag;
        syncWeapons(in, t);
    }
}

void World::updateProjectile(int idx, float dt) {
    Instance& p = instances[(size_t)idx];
    const TypeRT& t = types[(size_t)p.type];
    p.life -= dt;
    if (p.life <= 0) { p.dead = true; return; }
    if (t.proj.destroyOnWall && (p.hitWall || p.onGround)) { p.dead = true; return; }
    Team mine = teamOf(p);
    Rect b = p.box(t);
    for (size_t i = 0; i < instances.size(); ++i) {
        Instance& o = instances[i];
        const TypeRT& ot = types[(size_t)o.type];
        if ((int)i == idx || o.dead || !ot.health || !collides(p.type, o.type)) continue;   // camadas de colisão
        Team other = ot.hp.team;
        if (other == mine) continue;
        if (!b.overlaps(o.box(ot))) continue;
        if (o.invuln > 0) { if (t.proj.destroyOnHit) { p.dead = true; return; } continue; }
        // Com RPG, o dano do projétil do jogador é multiplicador do ataque.
        damage((int)i, attackDamage(-1, (int)i, t.proj.damage, rpg.enabled && mine == Team::Player ? t.proj.damage : 1.f,
                                    mine == Team::Player),
               p.x - (p.vx > 0 ? 1.f : -1.f) * 8);
        if (t.proj.destroyOnHit) { p.dead = true; return; }
    }
}

bool World::cellBlocked(int c, int r) const {
    if (c < 0 || r < 0 || c >= cols || r >= rows) return true;
    bool ow = false;
    if (tileSolidAt(c, r, &ow) && !ow) return true;
    Rect cell((float)(c * tileSize) + 1, (float)(r * tileSize) + 1, (float)tileSize - 2, (float)tileSize - 2);
    for (auto& s : solidRects_) if (s.overlaps(cell)) return true;
    for (auto& s : solidShapes_)
        if (cell.right() > s.minX && cell.x < s.maxX && cell.bottom() > s.minY && cell.y < s.maxY) return true;
    return false;
}

// Pegada do modelo no chão: envoltório convexo dos vértices vistos de cima, na escala, posição e giro do desenho.
bool World::modelFootprint(const Instance& in, const TypeRT& t, SolidShape& out) const {
    std::shared_ptr<const Model3D> m = loadModel(t.modelPath);
    if (!m->ok()) return false;
    static std::map<const Model3D*, std::vector<Vec2>> hulls;   // envoltório no espaço do modelo (x, z)
    auto it = hulls.find(m.get());
    if (it == hulls.end()) {
        std::vector<Vec2> pts;
        for (auto& p : m->parts) for (auto& v : p.verts) pts.push_back(Vec2{v.pos.x, v.pos.z});
        std::sort(pts.begin(), pts.end(), [](const Vec2& a, const Vec2& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
        pts.erase(std::unique(pts.begin(), pts.end(), [](const Vec2& a, const Vec2& b) { return a.x == b.x && a.y == b.y; }), pts.end());
        std::vector<Vec2> hull;
        if (pts.size() >= 3) {
            auto cross = [](Vec2 o, Vec2 a, Vec2 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
            std::vector<Vec2> hh(2 * pts.size());
            size_t k = 0;
            for (size_t i = 0; i < pts.size(); ++i) {
                while (k >= 2 && cross(hh[k - 2], hh[k - 1], pts[i]) <= 0) --k;
                hh[k++] = pts[i];
            }
            for (size_t i = pts.size() - 1, t2 = k + 1; i > 0; --i) {
                while (k >= t2 && cross(hh[k - 2], hh[k - 1], pts[i - 1]) <= 0) --k;
                hh[k++] = pts[i - 1];
            }
            hh.resize(k - 1);
            hull = hh;
        }
        it = hulls.emplace(m.get(), hull).first;
    }
    if (it->second.size() < 3) return false;
    // Mesma transformação do desenho (Scene3D: drawModel).
    float mh = std::max(1e-4f, m->max.y - m->min.y);
    float s = t.h * 1.2f / mh * t.modelScale;
    float cx = (m->min.x + m->max.x) * 0.5f, cz = (m->min.z + m->max.z) * 0.5f;
    float th = (in.heading + t.modelYaw) * 3.14159265f / 180.f;
    float c = std::cos(th), sn = std::sin(th);
    out.poly.clear();
    out.minX = out.minY = 1e30f;
    out.maxX = out.maxY = -1e30f;
    for (const Vec2& p : it->second) {
        float lx = (p.x - cx) * s, ly = (p.y - cz) * s;
        Vec2 q{in.x + lx * c + ly * sn, in.y - lx * sn + ly * c};
        out.poly.push_back(q);
        out.minX = std::min(out.minX, q.x); out.maxX = std::max(out.maxX, q.x);
        out.minY = std::min(out.minY, q.y); out.maxY = std::max(out.maxY, q.y);
    }
    // Giro com sinal invertido muda a orientação: garante ordem anti-horária para o teste de eixos (não importa no SAT).
    out.bottom = t.moves() ? in.z : cellTopAt(in.x, in.y) + in.z;
    out.top = out.bottom + mh * s;
    return true;
}

// A* em 8 direções na grade de tiles (sem cortar quinas). Retorna as células do caminho.
bool World::findPath(const Instance& in, const TypeRT& t, float tx, float ty, std::vector<int>& out) const {
    int sc = (int)std::floor(in.x / tileSize), sr = (int)std::floor((in.y - t.h * 0.5f) / tileSize);
    int gc = (int)std::floor(tx / tileSize), gr = (int)std::floor(ty / tileSize);
    if (sc < 0 || sr < 0 || sc >= cols || sr >= rows || gc < 0 || gr < 0 || gc >= cols || gr >= rows) return false;
    if (cellBlocked(gc, gr)) return false;
    const int n = cols * rows;
    // Paredes já consultadas: cada célula é testada uma vez por passo do jogo e o resultado vale para todas as buscas
    // desse passo (antes, até 24 testes por célula em cada busca, cada um varrendo todas as camadas e os sólidos).
    // Os sólidos só mudam no começo do passo (pathWalls_ é esvaziada lá). -1 = ainda não testada.
    std::vector<signed char>& wall = pathWalls_;
    if (wall.size() != (size_t)n) wall.assign((size_t)n, -1);
    auto blocked = [&](int c, int r) {
        if (c < 0 || r < 0 || c >= cols || r >= rows) return true;
        signed char& m = wall[(size_t)(r * cols + c)];
        if (m < 0) m = cellBlocked(c, r) ? 1 : 0;
        return m == 1;
    };
    std::vector<float> g((size_t)n, 1e30f);
    std::vector<int> from((size_t)n, -1);
    std::vector<char> closed((size_t)n, 0);
    auto h = [&](int c, int r) { float dx = (float)std::abs(c - gc), dy = (float)std::abs(r - gr); return std::max(dx, dy) + 0.414f * std::min(dx, dy); };
    std::vector<std::pair<float, int>> open;  // heap mínimo
    auto cmp = [](const std::pair<float, int>& a, const std::pair<float, int>& b) { return a.first > b.first; };
    int start = sr * cols + sc, goal = gr * cols + gc;
    g[(size_t)start] = 0;
    open.push_back({h(sc, sr), start});
    int expanded = 0;
    while (!open.empty() && expanded < 20000) {
        std::pop_heap(open.begin(), open.end(), cmp);
        int cur = open.back().second;
        open.pop_back();
        if (closed[(size_t)cur]) continue;
        closed[(size_t)cur] = 1;
        ++expanded;
        if (cur == goal) break;
        int c = cur % cols, r = cur / cols;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (!dx && !dy) continue;
                int nc = c + dx, nr = r + dy;
                if (blocked(nc, nr)) continue;
                if (dx && dy && (blocked(c + dx, r) || blocked(c, r + dy))) continue;
                int ni = nr * cols + nc;
                float ng = g[(size_t)cur] + (dx && dy ? 1.414f : 1.f);
                if (ng < g[(size_t)ni]) {
                    g[(size_t)ni] = ng;
                    from[(size_t)ni] = cur;
                    open.push_back({ng + h(nc, nr), ni});
                    std::push_heap(open.begin(), open.end(), cmp);
                }
            }
        }
    }
    if (from[(size_t)goal] < 0 && goal != start) return false;
    out.clear();
    for (int c = goal; c != start && c >= 0; c = from[(size_t)c]) out.push_back(c);
    std::reverse(out.begin(), out.end());
    return true;
}

// ------------------------------------------------------------------ malha de navegação 3D

void World::ensureNav() const {
    // Chave: tiles e alturas das camadas e o relevo (a malha só é refeita quando o mapa muda).
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](const void* p, size_t n) {
        const unsigned char* c = (const unsigned char*)p;
        for (size_t i = 0; i < n; ++i) { h ^= c[i]; h *= 1099511628211ull; }
    };
    mix(&cols, sizeof cols); mix(&rows, sizeof rows); mix(&tileSize, sizeof tileSize);
    for (const LayerRT& l : layers) {
        if (l.kind != LayerKind::Tiles) continue;
        mix(&l.height3d, sizeof(float)); mix(&l.elevation3d, sizeof(float)); mix(&l.solid, 1); mix(&l.water, 1); mix(&l.terrain, 1);
        if (!l.tiles.empty()) mix(l.tiles.data(), l.tiles.size() * sizeof(int));
    }
    if (!terrainH.empty()) mix(terrainH.data(), terrainH.size() * sizeof(float));
    if (h == navKey_ && navLevels_.size() == (size_t)(cols * rows)) return;
    navKey_ = h;
    navLevels_.assign((size_t)(cols * rows), {});
    const float ts = (float)tileSize, head = ts * 0.9f;
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            size_t i = (size_t)(r * cols + c);
            // Blocos sólidos da célula: intervalos [base, topo).
            std::vector<std::pair<float, float>> blocks;
            for (const LayerRT& l : layers)
                if (l.kind == LayerKind::Tiles && l.solid && !l.water && !l.terrain && l.height3d > 0 && l.tiles[i] >= 0)
                    blocks.push_back({l.elevation3d, l.elevation3d + l.height3d});
            float ground = 0, th;
            if (terrainAt((c + 0.5f) * ts, (r + 0.5f) * ts, th)) ground = th;
            std::vector<float> cand{ground};
            for (auto& b : blocks) cand.push_back(b.second);
            std::sort(cand.begin(), cand.end());
            std::vector<float>& out = navLevels_[i];
            for (float z : cand) {
                bool free = true;
                for (auto& b : blocks) if (b.first < z + head && b.second > z + 0.5f) { free = false; break; }
                if (!free) continue;
                if (!out.empty() && z - out.back() < 1) continue;   // mesma superfície
                if ((int)out.size() < kNavLevels) out.push_back(z);
            }
        }
}

const std::vector<float>& World::navLevels(int cell) const {
    ensureNav();
    static const std::vector<float> none;
    return cell >= 0 && (size_t)cell < navLevels_.size() ? navLevels_[(size_t)cell] : none;
}

bool World::findPath3D(const Instance& in, float tx, float ty, float tz, std::vector<int>& out) const {
    ensureNav();
    lastNavPath.clear();
    const float ts = (float)tileSize;
    int sc = (int)std::floor(in.x / ts), sr = (int)std::floor((in.y - 1) / ts);
    int gc = (int)std::floor(tx / ts), gr = (int)std::floor(ty / ts);
    if (sc < 0 || sr < 0 || sc >= cols || sr >= rows || gc < 0 || gr < 0 || gc >= cols || gr >= rows) return false;
    const int L = kNavLevels;
    auto nearest = [&](int cell, float z) {
        const std::vector<float>& lv = navLevels_[(size_t)cell];
        int best = -1;
        float bd = 1e30f;
        for (size_t k = 0; k < lv.size(); ++k) {
            float d = std::fabs(lv[k] - z) + (lv[k] > z + stepUp3d ? ts : 0.f);   // prefere a superfície embaixo dos pés
            if (d < bd) { bd = d; best = (int)k; }
        }
        return best;
    };
    int sl = nearest(sr * cols + sc, in.z), gl = nearest(gr * cols + gc, tz);
    if (sl < 0 || gl < 0) return false;
    // Objetos sólidos (paredes, portas, árvores com a forma do modelo) bloqueiam a superfície onde estão.
    auto objectBlocks = [&](int c, int r, float z) {
        Rect cell((float)(c * ts) + 2, (float)(r * ts) + 2, ts - 4, ts - 4);
        for (auto& s : solidRects_) if (s.overlaps(cell) && z < ts) return true;
        for (auto& s : solidShapes_)
            if (cell.right() > s.minX && cell.x < s.maxX && cell.bottom() > s.minY && cell.y < s.maxY && s.top > z + stepUp3d &&
                s.bottom < z + ts * 0.9f)
                return true;
        return false;
    };
    const int n = cols * rows * L;
    std::vector<float> g((size_t)n, 1e30f);
    std::vector<int> from((size_t)n, -1);
    std::vector<char> closed((size_t)n, 0);
    auto H = [&](int c, int r) { float dx = (float)std::abs(c - gc), dy = (float)std::abs(r - gr); return std::max(dx, dy) + 0.414f * std::min(dx, dy); };
    auto canStep = [&](int c0, int r0, float z0, int c1, int r1, float z1) {
        float dz = z1 - z0;
        if (dz < -3 * ts) return false;                      // queda alta demais
        bool slope = terrainCell.size() == (size_t)(cols * rows) && terrainCell[(size_t)(r0 * cols + c0)] &&
                     terrainCell[(size_t)(r1 * cols + c1)];
        float up = slope ? ts * 1.3f : stepUp3d;             // relevo: ladeiras até ~55°
        return dz <= up + 0.5f;
    };
    std::vector<std::pair<float, int>> open;
    auto cmp = [](const std::pair<float, int>& a, const std::pair<float, int>& b) { return a.first > b.first; };
    int start = (sr * cols + sc) * L + sl, goal = (gr * cols + gc) * L + gl;
    g[(size_t)start] = 0;
    open.push_back({H(sc, sr), start});
    int expanded = 0;
    while (!open.empty() && expanded < 40000) {
        std::pop_heap(open.begin(), open.end(), cmp);
        int cur = open.back().second;
        open.pop_back();
        if (closed[(size_t)cur]) continue;
        closed[(size_t)cur] = 1;
        ++expanded;
        if (cur == goal) break;
        int cell = cur / L, lv = cur % L, c = cell % cols, r = cell / cols;
        float z = navLevels_[(size_t)cell][(size_t)lv];
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                if (!dx && !dy) continue;
                int nc = c + dx, nr = r + dy;
                if (nc < 0 || nr < 0 || nc >= cols || nr >= rows) continue;
                const std::vector<float>& nl = navLevels_[(size_t)(nr * cols + nc)];
                for (size_t k = 0; k < nl.size(); ++k) {
                    float z2 = nl[k];
                    if (!canStep(c, r, z, nc, nr, z2) || objectBlocks(nc, nr, z2)) continue;
                    if (dx && dy) {   // diagonal: sem cortar quina (as duas vizinhas retas precisam deixar passar)
                        auto okVia = [&](int vc, int vr) {
                            for (float zv : navLevels_[(size_t)(vr * cols + vc)])
                                if (canStep(c, r, z, vc, vr, zv) && !objectBlocks(vc, vr, zv)) return true;
                            return false;
                        };
                        if (!okVia(c + dx, r) || !okVia(c, r + dy)) continue;
                    }
                    int ni = (nr * cols + nc) * L + (int)k;
                    float ng = g[(size_t)cur] + (dx && dy ? 1.414f : 1.f) + std::fabs(z2 - z) / ts * 0.5f;
                    if (ng < g[(size_t)ni]) {
                        g[(size_t)ni] = ng;
                        from[(size_t)ni] = cur;
                        open.push_back({ng + H(nc, nr), ni});
                        std::push_heap(open.begin(), open.end(), cmp);
                    }
                }
            }
    }
    if (from[(size_t)goal] < 0 && goal != start) return false;
    out.clear();
    for (int k = goal; k != start && k >= 0; k = from[(size_t)k]) {
        out.push_back(k / L);
        lastNavPath.push_back({k / L, navLevels_[(size_t)(k / L)][(size_t)(k % L)]});
    }
    std::reverse(out.begin(), out.end());
    std::reverse(lastNavPath.begin(), lastNavPath.end());
    return true;
}

void World::runAnimationEnd(int idx, AnimState s) {
    for (auto& r : rules_) {
        if (r.kind != TriggerKind::AnimationEnd) continue;
        if (r.typeA >= 0 && r.typeA != instances[(size_t)idx].type) continue;
        if (!r.str.empty() && r.str != animStateName(s)) continue;
        runRule(r, idx, -1);
    }
}

// ------------------------------------------------------------------ diálogos, progresso, fim

const Json* World::dialogJson() const {
    if (!dialog.active) return nullptr;
    return findById(proj_->get("dialogs"), dialog.id);
}

// ------------------------------------------------------------------ variáveis, diálogos com ramos e missões

double World::varValue(const std::string& name) const {
    if (name.compare(0, 5, "item:") == 0) {
        auto it = state.items.find(name.substr(5));
        return it == state.items.end() ? 0 : it->second;
    }
    if (name.compare(0, 6, "quest:") == 0) {
        auto it = state.quests.find(name.substr(6));
        return it == state.quests.end() ? 0 : it->second;
    }
    auto it = state.globals.find(name);
    if (it == state.globals.end() && (name == "nivel" || name == "nível")) return state.level;   // nível do jogador (RPG)
    return it == state.globals.end() ? 0 : it->second;
}

bool World::varCheck(const Json& c) const {
    if (!c.isObject() || c.getStr("var").empty()) return true;
    double v = varValue(c.getStr("var")), x = c.getNum("value", 0);
    std::string op = c.getStr("op", ">=");
    if (op == "==") return v == x;
    if (op == "!=") return v != x;
    if (op == "<") return v < x;
    if (op == "<=") return v <= x;
    if (op == ">") return v > x;
    return v >= x;
}

void World::applySets(const Json& sets) {
    for (auto& s : sets.items()) {
        std::string n = s.getStr("var");
        if (n.empty()) continue;
        bool add = s.getStr("op", "set") == "add";
        double x = s.getNum("value", 0);
        if (n.compare(0, 5, "item:") == 0) {
            int& c = state.items[n.substr(5)];
            c = std::max(0, (int)std::lround(add ? c + x : x));
        } else if (n.compare(0, 6, "quest:") == 0) {
            int q = (int)std::lround(add ? varValue(n) + x : x);
            if (q >= 2) completeQuest(n.substr(6));
            else state.quests[n.substr(6)] = std::max(0, q);
        } else {
            double& g = state.globals[n];
            g = add ? g + x : x;
        }
    }
}

std::string World::interpolate(const std::string& text) const {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        size_t e;
        if (text[i] == '{' && (e = text.find('}', i)) != std::string::npos && e - i < 64) {
            auto tv = textVars.find(text.substr(i + 1, e - i - 1));
            if (tv != textVars.end()) { out += tv->second; i = e; continue; }
            double v = varValue(text.substr(i + 1, e - i - 1));
            char buf[32];
            if (v == std::floor(v) && std::fabs(v) < 1e15) std::snprintf(buf, sizeof buf, "%lld", (long long)v);
            else std::snprintf(buf, sizeof buf, "%.2f", v);
            out += buf;
            i = e;
        } else {
            out += text[i];
        }
    }
    return out;
}

static int dialogLabel(const Json& lines, const std::string& label) {
    if (label.empty()) return -1;
    for (size_t i = 0; i < lines.size(); ++i) if (lines[i].getStr("id") == label) return (int)i;
    return -1;
}

// Entra na fala idx (pulando as que têm condição falsa); fim da lista fecha o diálogo.
static const int kDialogEnd = 1 << 20;

void World::startDialog(const std::string& id) {
    const Json* d = findById(proj_->get("dialogs"), id);
    if (!d) return;
    dialog = DialogState();
    dialog.active = true;
    dialog.id = id;
    dialog.line = -1;
    // Primeira fala visível.
    const Json& lines = d->get("lines");
    int i = 0, guard = 0;
    while (i < (int)lines.size() && guard++ < 1000 && !varCheck(lines[(size_t)i].get("if"))) ++i;
    if (i >= (int)lines.size()) { dialog.active = false; return; }
    dialog.line = i;
    const Json& L = lines[(size_t)i];
    applySets(L.get("set"));
    for (auto& a : L.get("actions").items()) runAction(a, -1, -1);
    // Escolhas visíveis.
    dialog.choices.clear();
    const Json& ch = L.get("choices");
    if (ch.isArray() && ch.size() > 0) {
        for (size_t k = 0; k < ch.size(); ++k) if (!ch[k].isObject() || varCheck(ch[k].get("if"))) dialog.choices.push_back((int)k);
    } else if (dialogLastLine() && d->get("choices").size() > 0) {
        dialog.legacyChoices = true;
        for (size_t k = 0; k < d->get("choices").size(); ++k) dialog.choices.push_back((int)k);
    }
}

bool World::dialogLastLine() const {
    const Json* d = dialogJson();
    if (!d) return true;
    const Json& lines = d->get("lines");
    if (dialog.line < 0 || dialog.line >= (int)lines.size()) return true;
    const Json& L = lines[(size_t)dialog.line];
    if (L.getBool("end", false)) return true;
    if (!L.getStr("goto").empty()) return dialogLabel(lines, L.getStr("goto")) < 0;
    for (int i = dialog.line + 1; i < (int)lines.size(); ++i) if (varCheck(lines[(size_t)i].get("if"))) return false;
    return true;
}

std::string World::dialogSpeaker() const {
    const Json* d = dialogJson();
    if (!d || dialog.line < 0 || dialog.line >= (int)d->get("lines").size()) return "";
    return interpolate(tr(d->get("lines")[(size_t)dialog.line].getStr("speaker")));
}

std::string World::dialogText() const {
    const Json* d = dialogJson();
    if (!d || dialog.line < 0 || dialog.line >= (int)d->get("lines").size()) return "";
    return interpolate(tr(d->get("lines")[(size_t)dialog.line].getStr("text")));
}

std::vector<std::string> World::dialogChoiceTexts() const {
    std::vector<std::string> out;
    const Json* d = dialogJson();
    if (!d || dialog.line < 0) return out;
    const Json& ch = dialog.legacyChoices ? d->get("choices") : d->get("lines")[(size_t)dialog.line].get("choices");
    for (int k : dialog.choices) {
        const Json& c = ch[(size_t)k];
        out.push_back(interpolate(tr(c.isObject() ? c.getStr("text") : c.str())));
    }
    return out;
}

void World::dialogAdvance(int choice) {
    const Json* d = dialogJson();
    if (!d || dialog.line < 0) { dialog.active = false; return; }
    const Json& lines = d->get("lines");
    std::string id = dialog.id;
    const Json& L = lines[(size_t)dialog.line];
    int next = -1;   // -1 = seguir a ordem; kDialogEnd = fechar
    if (!dialog.choices.empty()) {
        if (choice < 0 || choice >= (int)dialog.choices.size()) return;   // precisa escolher
        int k = dialog.choices[(size_t)choice];
        const Json& c = dialog.legacyChoices ? d->get("choices")[(size_t)k] : L.get("choices")[(size_t)k];
        state.globals["escolha_" + id] = k + 1;
        if (c.isObject()) {
            applySets(c.get("set"));
            for (auto& a : c.get("actions").items()) runAction(a, -1, -1);
            std::string g = c.getStr("goto");
            if (g == "fim" || g == "end") next = kDialogEnd;
            else if (!g.empty()) next = dialogLabel(lines, g);
        }
        if (dialog.legacyChoices) next = kDialogEnd;
        for (auto& r : rules_) {
            if (r.kind != TriggerKind::DialogChoice || r.str != id) continue;
            if (r.number != 0 && r.number != k + 1) continue;
            runRule(r, -1, -1);
        }
        if (!dialog.active || dialog.id != id) return;   // uma ação abriu outro diálogo / fechou
    } else {
        if (L.getBool("end", false)) next = kDialogEnd;
        else if (!L.getStr("goto").empty()) next = dialogLabel(lines, L.getStr("goto"));
    }
    if (next == kDialogEnd) { dialog.active = false; return; }
    int i = next >= 0 ? next : dialog.line + 1;
    int guard = 0;
    while (i < (int)lines.size() && guard++ < 1000 && !varCheck(lines[(size_t)i].get("if"))) ++i;
    if (i >= (int)lines.size()) { dialog.active = false; return; }
    // Entra na fala i (mesma lógica de startDialog a partir de uma fala).
    dialog.line = i;
    dialog.choices.clear();
    dialog.legacyChoices = false;
    const Json& N = lines[(size_t)i];
    applySets(N.get("set"));
    for (auto& a : N.get("actions").items()) runAction(a, -1, -1);
    if (!dialog.active || dialog.id != id) return;
    const Json& ch = N.get("choices");
    if (ch.isArray() && ch.size() > 0) {
        for (size_t k = 0; k < ch.size(); ++k) if (!ch[k].isObject() || varCheck(ch[k].get("if"))) dialog.choices.push_back((int)k);
    } else if (dialogLastLine() && d->get("choices").size() > 0) {
        dialog.legacyChoices = true;
        for (size_t k = 0; k < d->get("choices").size(); ++k) dialog.choices.push_back((int)k);
    }
}

void World::completeQuest(const std::string& id) {
    int& q = state.quests[id];
    if (q == 2) return;
    q = 2;
    if (const Json* def = findById(proj_->get("quests"), id)) {
        for (auto& a : def->get("rewards").items()) runAction(a, -1, -1);
        if (def->getBool("notify", true) && def->get("objectives").size() > 0)
            messages.push_back({"Missão concluída: " + def->getStr("name"), 2.5f});
    }
    for (auto& r : rules_)
        if (r.kind == TriggerKind::QuestDone && (r.str.empty() || r.str == id)) runRule(r, -1, -1);
}

// Missões em andamento com objetivos: concluem sozinhas quando todos estão cumpridos.
void World::updateQuests() {
    for (auto& def : proj_->get("quests").items()) {
        const Json& ob = def.get("objectives");
        if (!ob.isArray() || ob.size() == 0 || !def.getBool("autoComplete", true)) continue;
        auto it = state.quests.find(def.getStr("id"));
        if (it == state.quests.end() || it->second != 1) continue;
        bool all = true;
        for (auto& o : ob.items()) if (varValue(o.getStr("var")) < o.getNum("target", 1)) { all = false; break; }
        if (all) completeQuest(def.getStr("id"));
    }
}

bool World::hasSave() const {
    std::string s;
    return !savePath.empty() && readTextFile(savePath, s);
}

bool World::saveGame() {
    if (savePath.empty()) return false;
    Json j = Json::object();
    j["version"] = 1;
    j["scene"] = sceneId;
    Json g = Json::object(), it = Json::object(), q = Json::object(), eq = Json::object();
    for (auto& kv : state.globals) g[kv.first] = kv.second;
    for (auto& kv : state.items) it[kv.first] = kv.second;
    for (auto& kv : state.quests) q[kv.first] = kv.second;
    for (auto& kv : state.equipped) eq[kv.first] = kv.second;
    j["globals"] = g; j["items"] = it; j["quests"] = q; j["equipped"] = eq;
    Json tx = Json::object();
    for (auto& kv : textVars) tx[kv.first] = kv.second;
    j["texts"] = tx;
    j["class"] = state.cls; j["level"] = state.level; j["exp"] = state.exp; j["mp"] = state.mp;
    Json sl = Json::object(), pl = Json::object(), slots = Json::array();
    for (auto& kv : state.skillLv) sl[kv.first] = kv.second;
    for (auto& kv : state.passiveLv) pl[kv.first] = kv.second;
    for (auto& id : state.slots) slots.push(id);
    j["skillLevels"] = sl; j["passiveLevels"] = pl; j["slots"] = slots;
    Json loot = Json::object();
    for (auto& kv : state.loot) loot[kv.first] = kv.second;
    j["loot"] = loot; j["lootSeq"] = state.lootSeq;
    Json wp = Json::object();
    for (auto& kv : state.weapons) {
        Json o = Json::object();
        o["mag"] = kv.second.mag; o["reserve"] = kv.second.reserve; o["owned"] = kv.second.owned;
        wp[kv.first] = o;
    }
    j["weapons"] = wp; j["weapon"] = state.weapon;
    Json lists = Json::object();
    for (auto& kv : state.lists) lists[kv.first] = kv.second;
    j["lists"] = lists;
    return writeTextFile(savePath, j.dump(1));
}

bool World::loadGame() {
    std::string text, err;
    if (savePath.empty() || !readTextFile(savePath, text)) return false;
    Json j = Json::parse(text, &err);
    if (!err.empty() || !j.isObject()) return false;
    state = GameState();
    for (auto& m : j.get("globals").members()) state.globals[m.first] = m.second.num();
    for (auto& m : j.get("texts").members()) textVars[m.first] = m.second.str();
    for (auto& m : j.get("items").members()) state.items[m.first] = m.second.integer();
    for (auto& m : j.get("quests").members()) state.quests[m.first] = m.second.integer();
    for (auto& m : j.get("equipped").members()) state.equipped[m.first] = m.second.str("");
    state.cls = j.getStr("class", rpg.classes.empty() ? "" : rpg.classes[0].id);
    state.level = std::max(1, j.getInt("level", 1));
    state.exp = j.getNum("exp", 0);
    state.mp = (float)j.getNum("mp", -1);
    for (auto& m : j.get("skillLevels").members()) state.skillLv[m.first] = m.second.integer();
    for (auto& m : j.get("passiveLevels").members()) state.passiveLv[m.first] = m.second.integer();
    for (auto& s : j.get("slots").items()) state.slots.push_back(s.str(""));
    for (auto& m : j.get("loot").members()) state.loot[m.first] = m.second;
    state.lootSeq = j.getInt("lootSeq", (int)state.loot.size());
    for (auto& m : j.get("weapons").members())
        state.weapons[m.first] = WeaponSave{m.second.getInt("mag"), m.second.getInt("reserve"), m.second.getBool("owned", true)};
    state.weapon = j.getStr("weapon");
    for (auto& m : j.get("lists").members()) if (m.second.isArray()) state.lists[m.first] = m.second;
    weaponsEntryValid_ = false;
    std::string scene = j.getStr("scene");
    if (!findById(proj_->get("scenes"), scene)) scene = proj_->get("settings").getStr("startScene");
    dialog = DialogState();
    ended = false;
    endedText.clear();
    if (!loadScene(scene, err)) { lastError = err; return false; }
    sceneChanged = true;
    return true;
}

void World::newGame() {
    transition = Transition();
    state = GameState();
    weaponsEntryValid_ = false;
    state.cls = proj_->get("rpg").getStr("startClass", rpg.classes.empty() ? "" : rpg.classes[0].id);
    messages.clear();
    dialog = DialogState();
    ended = false;
    endedText.clear();
    std::string err;
    std::string start = proj_->get("settings").getStr("startScene");
    if (!loadScene(start.empty() ? sceneId : start, err)) lastError = err;
    sceneChanged = true;
}

// ------------------------------------------------------------------ laço principal

void World::update(float dt) {
    dt = std::min(dt, 0.1f);
    if (dialog.active || ended || paused || levelUp.active) {
        // Diálogo aberto, tela de fim, menu de pausa ou menu de subir de nível: o jogo fica parado.
        accumulator_ = 0;
        return;
    }
    if (transitioning()) {   // fechando/abrindo a tela: o jogo espera
        updateTransition(dt);
        accumulator_ = 0;
        return;
    }
    // Câmera lenta / congelar: contam em tempo real; o jogo anda a timeScale().
    float gameDt = dt * timeScale() * debugSpeed;
    if (freezeTime > 0) freezeTime = std::max(0.f, freezeTime - dt);
    else if (slowTime > 0) slowTime = std::max(0.f, slowTime - dt);
    accumulator_ += gameDt;
    int guard = 0;
    while (accumulator_ >= kStep && guard++ < 8) {
        step(kStep);
        accumulator_ -= kStep;
    }
    if (guard >= 8) accumulator_ = 0;
    for (auto& m : messages) m.timeLeft -= dt;
    messages.erase(std::remove_if(messages.begin(), messages.end(), [](const Message& m) { return m.timeLeft <= 0; }),
                   messages.end());
}

void World::step(float dt) {
    auto stepStart = std::chrono::steady_clock::now();
    struct Timer {
        std::chrono::steady_clock::time_point t0;
        float* out;
        ~Timer() { *out = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count(); }
    } timer{stepStart, &lastStepMs};
    auto profT = stepStart;
    auto mark = [&](int part) {
        auto now = std::chrono::steady_clock::now();
        float ms = std::chrono::duration<float, std::milli>(now - profT).count();
        prof[part] = prof[part] * 0.9f + ms * 0.1f;
        profT = now;
    };
    if (transitioning()) {   // fechando/abrindo a tela entre fases: o jogo espera
        updateTransition(dt);
        return;
    }
    forgetPlayerIndex();
    time += dt;
    updatePostFx(dt);
    for (size_t k = 0; k < busFades_.size();) {   // canais de volume com transição
        BusFade& f = busFades_[k];
        f.t += dt;
        float u = f.dur > 0 ? clampf(f.t / f.dur, 0.f, 1.f) : 1.f;
        bus[f.bus] = f.from + (f.to - f.from) * u;
        if (u >= 1) busFades_.erase(busFades_.begin() + (long)k);
        else ++k;
    }
    if (rpg.enabled) {
        float maxMp = rpgStats().maxMp;
        if (state.mp < 0) state.mp = maxMp;
        state.mp = std::min(maxMp, state.mp + maxMp * rpg.mpRegen * dt);
    }
    for (int i = 0; i < In_Count; ++i) { pressed_[i] = pressedLatch_[i]; pressedLatch_[i] = false; }
    for (int i = 0; i < In_Count; ++i) { pressed2_[i] = pressedLatch2_[i]; pressedLatch2_[i] = false; }
    if (cutscene.active)   // durante a cutscene o jogador não controla
        for (int i = 0; i < In_Count; ++i) { pressed_[i] = false; held_[i] = false; pressed2_[i] = false; held2_[i] = false; }

    if (!started_) {
        started_ = true;
        runRules(TriggerKind::Start);
        if (scripts) scripts->start();
    }
    for (int i = 0; i < In_Count; ++i) if (pressed_[i]) runRules(TriggerKind::Button, i);
    for (auto& r : rules_) {
        if (r.kind != TriggerKind::Timer) continue;
        r.timer += dt;
        if (r.timer >= r.seconds) { r.timer -= r.seconds; runRule(r, -1, -1); }
    }
    runRules(TriggerKind::EveryFrame);
    updateBlueprints(dt);
    if (scripts) scripts->frame(dt);
    updateQuests();
    updateExplored();
    mark(0);

    updatePlatforms(dt);
    updateSkills(dt);
    updateTweens(dt);   // antes dos obstáculos: uma porta animada já colide na posição nova

    // Obstáculos sólidos formados por objetos.
    pathWalls_.clear();   // a busca de caminho volta a consultar as paredes (tiles e sólidos podem ter mudado)
    solidRects_.clear();
    solidOwners_.clear();
    solidShapes_.clear();
    for (size_t i = 0; i < instances.size(); ++i) {
        const TypeRT& t = types[(size_t)instances[i].type];
        if ((!t.solid && !(t.physics && !is3d)) || instances[i].dead) continue;
        SolidShape sh;
        if (is3d && t.modelCollision && !t.modelPath.empty() && modelFootprint(instances[i], t, sh)) {
            sh.owner = (int)i;
            solidShapes_.push_back(std::move(sh));
            continue;
        }
        Rect r = instances[i].box(t);
        if (t.physics && std::fabs(instances[i].rot) > 0.01f) {   // caixa girada: a caixa alinhada que a contém
            float a = instances[i].rot * 3.14159265f / 180.f, c = std::fabs(std::cos(a)), sn = std::fabs(std::sin(a));
            float ex = c * t.w * 0.5f + sn * t.h * 0.5f, ey = sn * t.w * 0.5f + c * t.h * 0.5f;
            float cx = r.x + r.w * 0.5f, cy = r.y + r.h * 0.5f;
            r = Rect(cx - ex, cy - ey, ex * 2, ey * 2);
        }
        solidRects_.push_back(r);
        solidOwners_.push_back((int)i);
    }
    // Bullet heaven: hordas, gemas de EXP e a grade de vizinhos da multidão.
    updateHorde(dt);
    updateGems(dt);
    updateLootPickup();
    buildCrowdGrid();

    for (size_t i = 0; i < instances.size(); ++i) {
        Instance& in = instances[i];
        if (in.dead) continue;
        const TypeRT& t = types[(size_t)in.type];
        in.invuln = std::max(0.f, in.invuln - dt);
        in.hurtTimer = std::max(0.f, in.hurtTimer - dt);
        if (in.fx && in.fxDur > 0) {   // efeito com tempo: piscar some aos poucos; os outros acabam no fim
            in.fxTime += dt;
            if (in.fx == 1) in.fxAmount = clampf(1 - in.fxTime / in.fxDur, 0.f, 1.f);
            if (in.fxTime >= in.fxDur) { in.fx = 0; in.fxAmount = 0; in.fxDur = 0; }
        }
        if (t.player2) swapP2Inputs();   // o jogador 2 usa as entradas dele
        if (t.platformer) controlPlatformer(in, t, dt);
        else if (t.topdown) controlTopdown(in, t, dt);
        if (t.player2) swapP2Inputs();
        if (in.dashTime > 0) {   // investida de um poder
            in.dashTime -= dt;
            in.vx = in.dashVx;
            if (t.topdown) in.vy = in.dashVy;
            if (t.gravity() > 0 && in.vy > 0) in.vy = 0;
        }
        else if (t.ai) controlAI(in, t, dt);
        if (t.moves()) {
            moveAndCollide(instances[i], t, dt);
            Instance& mv = instances[i];
            if (is3d && !(t.projectile && t.proj.gravity <= 0)) {
                // Altura em 3D: gravidade, pouso no topo do que está embaixo e queda ao sair da beirada.
                float g = groundUnder(mv.box(t), mv.z);
                float grav = t.topdown ? t.td.gravity3d : 900.f;
                // Descida suave (ladeira): continua no chão em vez de "voar" um pouquinho a cada passo.
                if (!mv.airborne && g < mv.z && mv.z - g <= stepUp3d * 0.5f && mv.vz <= 0) mv.z = g;
                if (mv.airborne || g < mv.z - 0.5f) {
                    mv.airborne = true;
                    mv.vz -= grav * dt;
                    mv.z += mv.vz * dt;
                    if (mv.z <= g) { mv.z = g; mv.vz = 0; mv.airborne = false; }
                } else {
                    mv.z = g;   // degrau baixo: sobe andando
                    mv.vz = 0;
                }
                if (t.topdown) mv.onGround = !mv.airborne;
            }
            if (is3d && cam3d.firstPerson && t.isPlayer() && !t.player2) mv.heading = 180.f - cam3d.yaw;   // olha para a mira
            else if (std::fabs(mv.vx) + std::fabs(mv.vy) > 5) mv.heading = std::atan2(mv.vx, mv.vy) * 57.2957795f;
        }
    }
    mark(1);
    updatePhysics(dt);
    mark(2);
    updateTimelines(dt);
    updateAttached();
    for (size_t i = 0; i < instances.size(); ++i) {
        const TypeRT& t = types[(size_t)instances[i].type];
        if (instances[i].dead) continue;
        if (t.shooter) {
            if (t.player2) swapP2Inputs();
            updateShooter(instances[i], t, dt);
            if (t.player2) swapP2Inputs();
        }
        if (t.projectile) updateProjectile((int)i, dt);
    }
    for (size_t i = 0; i < instances.size(); ++i) {
        Instance& in = instances[i];
        const TypeRT& t = types[(size_t)in.type];
        if (!in.dead && t.melee) {
            if (t.player2) swapP2Inputs();
            updateMelee(instances[i], t, dt);
            if (t.player2) swapP2Inputs();
        }
    }
    // Dano por contato dos inimigos. Só quem tem vida pode levar dano: lista compacta (índice e time) montada uma vez,
    // em vez de cada inimigo percorrer todos os objetos (moedas, blocos, cenário...). Mesma ordem de antes.
    {
        std::vector<ContactVictim>& victims = contactVictims_;
        victims.clear();
        bool anyDamager = false;
        for (size_t j = 0; j < instances.size(); ++j) {
            const Instance& o = instances[j];
            const TypeRT& ot = types[(size_t)o.type];
            if (!o.dead && ot.health) victims.push_back({(int)j, ot.hp.team});
            if (!o.dead && ot.ai && ot.aiP.contactDamage > 0) anyDamager = true;
        }
        if (!anyDamager) victims.clear();
    for (size_t i = 0; i < instances.size() && !victims.empty(); ++i) {
        const Instance& e = instances[i];
        const TypeRT& et = types[(size_t)e.type];
        if (e.dead || !et.ai || et.aiP.contactDamage <= 0 || e.hurtTimer > 0) continue;
        Team myTeam = et.health ? et.hp.team : Team::Enemy;
        Rect eb = e.box(et);
        for (const ContactVictim& vi : victims) {
            if (vi.team == myTeam || !collides(e.type, instances[(size_t)vi.idx].type)) continue;
            size_t j = (size_t)vi.idx;
            Instance& o = instances[j];
            const TypeRT& ot = types[(size_t)o.type];
            if (i == j || o.dead || o.invuln > 0) continue;
            if (!eb.overlaps(o.box(ot))) continue;
            damage((int)j, attackDamage((int)i, (int)j, et.aiP.contactDamage, 1.f, false), e.x);
            float dir = o.x >= e.x ? 1.f : -1.f;
            o.vx = dir * et.aiP.knockback;
        }
    }
    }

    detectCollisions();
    // Sinais emitidos neste passo: cada regra "Quando receber o sinal" roda (o outro = quem emitiu).
    for (int guard = 0; !signalQueue_.empty() && guard < 8; ++guard) {
        std::vector<std::pair<std::string, int>> q;
        q.swap(signalQueue_);
        for (auto& sg : q)
            for (auto& r : rules_)
                if (r.kind == TriggerKind::Signal && r.str == sg.first) runRule(r, playerIndex(), sg.second);
    }
    signalQueue_.clear();
    processDeaths();
    mark(3);

    if (cutscene.active || fadeDur_ > 0) updateCutscene(dt);
    for (auto& in : instances) if (!in.dead) updateAnim(in, types[(size_t)in.type], dt);
    if (!animEnds_.empty()) {
        std::vector<std::pair<int, AnimState>> ends;
        ends.swap(animEnds_);
        for (auto& e : ends) {
            for (size_t i = 0; i < instances.size(); ++i)
                if (instances[i].uid == e.first) runAnimationEnd((int)i, e.second);
        }
    }
    instances.erase(std::remove_if(instances.begin(), instances.end(), [](const Instance& in) { return in.dead; }),
                    instances.end());
    for (auto& p : pending_) instances.push_back(p);
    pending_.clear();

    applySceneChange();
    updateCamera(dt);
    updateParticles(dt);
    mark(4);
}

// ---------------------------------------------------------------------------- cutscenes

bool World::startCutscene(const std::string& id) {
    const Json* cs = findById(proj_->get("cutscenes"), id);
    if (!cs || cutscene.active) return false;
    cutscene = CutsceneRun();
    cutscene.active = true;
    cutscene.id = id;
    cutscene.steps = &cs->get("steps");
    cutscene.skippable = cs->getBool("skippable", true);
    for (auto& v : held_) v = false;
    return true;
}

void World::skipCutscene() {
    if (cutscene.active && cutscene.skippable) cutscene.skipping = true;
}

void World::updateCutscene(float dt) {
    auto smooth = [](float k) { k = clampf(k, 0.f, 1.f); return k * k * (3 - 2 * k); };
    // Escurecer/clarear (continua mesmo depois que a cutscene acaba).
    if (fadeDur_ > 0) {
        fadeT_ += dt;
        fade = fadeFrom_ + (fadeTo_ - fadeFrom_) * clampf(fadeT_ / fadeDur_, 0.f, 1.f);
        if (fadeT_ >= fadeDur_) fadeDur_ = 0;
    }
    if (!cutscene.active) return;
    auto findUid = [&](int uid) -> Instance* {
        for (auto& in : instances) if (in.uid == uid && !in.dead) return &in;
        return nullptr;
    };
    // Movimentos em andamento (posição forçada depois da física; velocidade para a animação de andar).
    for (auto& m : cutscene.moves) {
        Instance* in = findUid(m.uid);
        if (!in) continue;
        m.t = cutscene.skipping ? m.dur : m.t + dt;
        float k = m.dur > 0 ? clampf(m.t / m.dur, 0.f, 1.f) : 1.f;
        const TypeRT& t = types[(size_t)in->type];
        float nx = m.x0 + (m.x1 - m.x0) * k, ny = m.y0 + (m.y1 - m.y0) * k;
        in->vx = k < 1 && m.dur > 0 ? (m.x1 - m.x0) / m.dur : 0;
        if (t.gravity() <= 0) { in->y = ny; in->vy = k < 1 && m.dur > 0 ? (m.y1 - m.y0) / m.dur : 0; }
        in->x = nx;
        if (in->vx < -1) in->facingLeft = true;
        else if (in->vx > 1) in->facingLeft = false;
        if (std::fabs(in->vx) + std::fabs(in->vy) > 1) in->heading = std::atan2(in->vx, in->vy) * 57.2957795f;
    }
    cutscene.moves.erase(std::remove_if(cutscene.moves.begin(), cutscene.moves.end(), [](const CutsceneMove& m) { return m.t >= m.dur; }),
                         cutscene.moves.end());
    // Câmera da cutscene indo até o ponto.
    if (camOverride_ && camDur_ > 0) {
        camT_ = cutscene.skipping ? camDur_ : camT_ + dt;
        float k = smooth(camT_ / camDur_);
        camOx_ = camFromX_ + (camToX_ - camFromX_) * k;
        camOy_ = camFromY_ + (camToY_ - camFromY_) * k;
    }
    // Objeto de um passo: o primeiro do tipo escolhido, ou o jogador.
    auto subject = [&](const Json& s) -> int {
        int ty = typeIndex(s.getStr("object"));
        if (ty >= 0) {
            for (size_t i = 0; i < instances.size(); ++i) if (instances[i].type == ty && !instances[i].dead) return (int)i;
            return -1;
        }
        return playerIndex();
    };
    // Avança os passos (vários instantâneos no mesmo quadro).
    for (int guard = 0; guard < 64 && cutscene.active; ++guard) {
        if (!cutscene.steps || cutscene.step >= (int)cutscene.steps->size()) {
            // Fim: movimentos pendentes vão para o destino; a câmera volta a seguir.
            for (auto& m : cutscene.moves)
                if (Instance* in = findUid(m.uid)) {
                    in->x = m.x1;
                    if (types[(size_t)in->type].gravity() <= 0) in->y = m.y1;
                    in->vx = 0;
                }
            cutscene.moves.clear();
            cutscene.active = false;
            if (cutscene.skipping) { fade = fadeDur_ > 0 ? fadeTo_ : fade; fadeDur_ = 0; }
            camOverride_ = false;
            return;
        }
        const Json& s = (*cutscene.steps)[(size_t)cutscene.step];
        std::string ty = s.getStr("type");
        bool first = !cutscene.started;
        if (first) { cutscene.started = true; cutscene.t = 0; }
        else cutscene.t += dt;
        bool done = true;
        float secs = (float)std::max(0.0, s.getNum("seconds", 0));
        if (ty == "wait") {
            done = cutscene.skipping || cutscene.t >= secs;
        } else if (ty == "csDialog") {
            if (first && !cutscene.skipping) {
                Json a = Json::object();
                a["type"] = "showDialog";
                a["dialog"] = s.getStr("dialog");
                runAction(a, -1, -1);
            }
            done = !dialog.active;
        } else if (ty == "csText") {
            if (first && !cutscene.skipping) {
                messages.push_back({interpolate(s.getStr("text")), std::max(0.2f, secs)});
                if (messages.size() > 4) messages.erase(messages.begin());
            }
            done = cutscene.skipping || cutscene.t >= secs;
        } else if (ty == "csCamera") {
            if (first) {
                // De onde está agora (ponto da cutscene ou o objeto seguido) até o alvo.
                float fx = camOx_, fy = camOy_;
                if (!camOverride_) {
                    int p = -1;
                    for (size_t i = 0; i < instances.size(); ++i) if (types[(size_t)instances[i].type].camera && !instances[i].dead) { p = (int)i; break; }
                    if (p < 0) p = playerIndex();
                    fx = p >= 0 ? instances[(size_t)p].x : cols * tileSize * 0.5f;
                    fy = p >= 0 ? instances[(size_t)p].y - types[(size_t)instances[(size_t)p].type].h * 0.5f : rows * tileSize * 0.5f;
                }
                std::string target = s.getStr("target", "object");
                float tx = (float)s.getNum("x", 0) * tileSize, ty2 = (float)s.getNum("y", 0) * tileSize;
                if (target == "object") {
                    int o = subject(s);
                    if (o >= 0) { tx = instances[(size_t)o].x; ty2 = instances[(size_t)o].y - types[(size_t)instances[(size_t)o].type].h * 0.5f; }
                }
                if (target == "back") {   // devolve a câmera ao jogador
                    camOverride_ = false;
                } else {
                    camOverride_ = true;
                    camFromX_ = fx; camFromY_ = fy; camToX_ = tx; camToY_ = ty2;
                    camOx_ = fx; camOy_ = fy;
                    camT_ = 0;
                    camDur_ = std::max(0.001f, secs);
                }
                if (s.getNum("zoom", 0) > 0) {
                    zoomTarget = clampf((float)s.getNum("zoom"), 0.25f, 4.f);
                    zoomRate = secs > 0.001f ? std::fabs(zoomTarget - zoom) / secs : 0;
                }
            }
            done = cutscene.skipping || !s.getBool("wait", true) || cutscene.t >= secs;
        } else if (ty == "csMove") {
            if (first) {
                int o = subject(s);
                if (o >= 0) {
                    Instance& in = instances[(size_t)o];
                    CutsceneMove m{in.uid, in.x, in.y, in.x + (float)s.getNum("dx", 0) * tileSize, in.y + (float)s.getNum("dy", 0) * tileSize,
                                   0, std::max(0.001f, secs)};
                    cutscene.moves.push_back(m);
                }
            }
            done = cutscene.skipping || !s.getBool("wait", true) || cutscene.t >= secs;
        } else if (ty == "csFade") {
            if (first) {
                fadeFrom_ = fade;
                fadeTo_ = s.getStr("mode", "out") == "out" ? 1.f : 0.f;
                fadeColor = Color::fromHex(s.getStr("color", "#000000").c_str(), Color(0, 0, 0, 1));
                fadeT_ = 0;
                fadeDur_ = std::max(0.001f, secs);
                if (cutscene.skipping) { fade = fadeTo_; fadeDur_ = 0; }
            }
            done = cutscene.skipping || cutscene.t >= secs;
        } else {
            // Qualquer ação do catálogo (som, criar objeto, variável, ir para a fase, animação manual...).
            if (first) {
                if (ty == "showDialog" && cutscene.skipping) {
                    // pulando: não abre diálogos
                } else {
                    int p = subject(s);
                    runAction(s, p, -1);
                }
            }
            done = true;
        }
        if (!done) return;
        cutscene.step++;
        cutscene.started = false;
        if (!cutscene.active) return;
    }
}

// ---------------------------------------------------------------------------- inventário

bool World::useItem(const std::string& id) {
    auto it = state.items.find(id);
    if (it == state.items.end() || it->second <= 0) return false;
    const Json* def = itemDef(id);
    if (!def || !def->getBool("usable", false)) return false;
    int p = playerIndex();
    double heal = def->getNum("heal", 0);
    if (heal > 0 && p >= 0) {
        Instance& in = instances[(size_t)p];
        in.hp = std::min(effectiveMaxHp(in), in.hp + (float)heal);
    }
    // Regras "Quando usar item" (o próprio = jogador).
    for (auto& r : rules_)
        if (r.kind == TriggerKind::UseItem && (r.str.empty() || r.str == id)) runRule(r, p, -1);
    if (def->getBool("consume", true)) {
        int& n = state.items[id];
        n = std::max(0, n - 1);
        if (n == 0)
            for (auto e = state.equipped.begin(); e != state.equipped.end();)
                e = e->second == id ? state.equipped.erase(e) : std::next(e);
    }
    return true;
}

bool World::equipItem(const std::string& id, bool on) {
    const Json* def = itemDef(id);
    if (!def || state.items[id] <= 0) return false;
    std::string slot = def->getStr("slot");
    if (slot.empty()) return false;   // só itens com encaixe (arma, armadura...)
    if (on) {
        bool was = state.equipped.count(slot) && state.equipped[slot] == id;
        state.equipped[slot] = id;
        int p = playerIndex();
        if (!was && p >= 0 && def->getNum("maxHp") > 0) instances[(size_t)p].hp += (float)def->getNum("maxHp");
    } else {
        auto e = state.equipped.find(slot);
        if (e == state.equipped.end() || e->second != id) return false;
        state.equipped.erase(e);
        int p = playerIndex();
        if (p >= 0) instances[(size_t)p].hp = std::min(instances[(size_t)p].hp, effectiveMaxHp(instances[(size_t)p]));
    }
    return true;
}

// ---------------------------------------------------------------------------- partículas

ParticleSpec particlePreset(ParticlePreset p) {
    ParticleSpec s;
    switch (p) {
        case ParticlePreset::Fire:
            s.rate = 60; s.lifeMin = 0.45f; s.lifeMax = 0.8f; s.speedMin = 45; s.speedMax = 85; s.spread = 12;
            s.size0 = 18; s.size1 = 3; s.az = 40; s.drag = 0.3f; s.c0 = Color(1, 0.55f, 0.12f, 0.75f); s.c1 = Color(0.8f, 0.08f, 0, 0);
            s.additive = true; s.burst = 20;
            break;
        case ParticlePreset::Smoke:
            s.rate = 14; s.lifeMin = 1.8f; s.lifeMax = 2.8f; s.speedMin = 20; s.speedMax = 38; s.spread = 22;
            s.size0 = 14; s.size1 = 44; s.az = 6; s.drag = 0.4f; s.c0 = Color(0.38f, 0.38f, 0.4f, 0.7f);
            s.c1 = Color(0.6f, 0.6f, 0.62f, 0); s.offset = 1.4f; s.burst = 8;
            break;
        case ParticlePreset::Dust:
            s.rate = 25; s.lifeMin = 0.35f; s.lifeMax = 0.7f; s.speedMin = 30; s.speedMax = 70; s.spread = 80;
            s.size0 = 5; s.size1 = 11; s.az = -60; s.drag = 2.5f; s.c0 = Color(0.78f, 0.7f, 0.55f, 0.65f);
            s.c1 = Color(0.82f, 0.75f, 0.6f, 0); s.horizontal = true; s.burst = 12;
            break;
        case ParticlePreset::Sparks:
            s.rate = 30; s.lifeMin = 0.3f; s.lifeMax = 0.6f; s.speedMin = 90; s.speedMax = 170; s.spread = 70;
            s.size0 = 3.5f; s.size1 = 1; s.az = -350; s.c0 = Color(1, 0.95f, 0.5f, 1); s.c1 = Color(1, 0.4f, 0.1f, 0);
            s.additive = true; s.offset = 0.5f; s.burst = 24;
            break;
        case ParticlePreset::Rain:
            s.rate = 160; s.lifeMin = s.lifeMax = 3; s.speedMin = 520; s.speedMax = 600; s.spread = 0;
            s.size0 = s.size1 = 2.5f; s.c0 = Color(0.75f, 0.85f, 1, 0.55f); s.c1 = Color(0.75f, 0.85f, 1, 0.45f);
            s.streak = true; s.weather = true; s.dieOnGround = true; s.burst = 80;
            break;
        case ParticlePreset::Snow:
            s.rate = 60; s.lifeMin = s.lifeMax = 12; s.speedMin = 35; s.speedMax = 55; s.spread = 0;
            s.size0 = s.size1 = 4; s.wobble = 18; s.c0 = Color(1, 1, 1, 0.9f); s.c1 = Color(1, 1, 1, 0.8f);
            s.weather = true; s.dieOnGround = true; s.burst = 40;
            break;
        case ParticlePreset::Custom:
            break;
    }
    return s;
}

static float frand(unsigned& seed, float a, float b) {
    seed = seed * 1664525u + 1013904223u;
    return a + (b - a) * (float)((seed >> 8) & 0xffffff) / 16777215.f;
}

void World::spawnParticle(const ParticleSpec& s, float x, float y, float z, int layer) {
    if (particles.size() >= kMaxParticles) return;
    static unsigned seed = 2463534242u;
    Particle p;
    p.x = x; p.y = y; p.z = z;
    p.life = frand(seed, s.lifeMin, s.lifeMax);
    p.size0 = s.size0; p.size1 = s.size1; p.az = s.az; p.drag = s.drag; p.wobble = s.wobble;
    p.c0 = s.c0; p.c1 = s.c1; p.additive = s.additive; p.streak = s.streak; p.weather = s.weather;
    p.dieOnGround = s.dieOnGround; p.layer = layer;
    p.bounce = s.bounce; p.attract = s.attract; p.subPreset = s.subPreset;
    float speed = frand(seed, s.speedMin, s.speedMax);
    if (s.weather) {   // chuva/neve: caem
        p.vx = frand(seed, -10, 10); p.vy = 0; p.vz = -speed;
    } else {
        // Direção: "para cima" com abertura spread (poeira: espalha no chão, para os lados).
        float az = frand(seed, 0, 6.2831853f);
        float tilt = (s.horizontal ? frand(seed, 55, 85) : frand(seed, 0, s.spread)) * 0.0174533f;
        float h = std::sin(tilt) * speed;
        p.vx = std::cos(az) * h;
        p.vy = sideView_ ? 0.f : std::sin(az) * h;
        p.vz = std::cos(tilt) * speed;
        if (sideView_ && s.horizontal) p.vx = (frand(seed, 0, 1) < 0.5f ? -1.f : 1.f) * h;
    }
    particles.push_back(p);
}

void World::emitParticles(const Instance& in, const ParticleSpec& s, int n) {
    // 2D de lado (há personagem de plataforma): partículas não se espalham em profundidade.
    sideView_ = false;
    if (!is3d && !iso)
        for (auto& o : instances) if (types[(size_t)o.type].platformer) { sideView_ = true; break; }
    const TypeRT& t = types[(size_t)in.type];
    static unsigned seed = 88172645u;
    for (int k = 0; k < n; ++k) {
        float x = in.x, y = in.y, z = in.z + t.h * s.offset;
        if (s.weather) {
            // Chuva/neve: cobrem a área vista pela câmera, caindo de cima.
            if (is3d || iso || !sideView_) {
                float rad = is3d ? std::max(200.f, cam3d.distance * 1.3f) : std::max(viewW_, viewH_) / std::max(0.05f, camera.scale) * 0.7f;
                Vec3 c = is3d ? Vec3(cam3d.target.x, -cam3d.target.y, 0)
                              : Vec3(camera.x + viewW_ * 0.5f / std::max(0.05f, camera.scale),
                                     camera.y + viewH_ * 0.5f / std::max(0.05f, camera.scale), 0);
                if (iso) { Vec2 m = unproject(c.x, c.y); c = Vec3(m.x, m.y, 0); }
                x = c.x + frand(seed, -rad, rad);
                y = c.y + frand(seed, -rad, rad);
                z = is3d ? frand(seed, 250, 450) : frand(seed, 150, 300);
            } else {
                float vw = viewW_ / std::max(0.05f, camera.scale), vh = viewH_ / std::max(0.05f, camera.scale);
                x = camera.x + frand(seed, -0.1f * vw, 1.1f * vw);
                y = camera.y + vh;                    // base da tela; z sobe até o alto da tela
                z = frand(seed, vh, vh * 1.25f);
            }
        } else {
            x += frand(seed, -t.w * 0.3f, t.w * 0.3f);
            if (!sideView_) y += frand(seed, -t.w * 0.2f, t.w * 0.2f);
        }
        spawnParticle(s, x, y, z, in.layer);
    }
}

void World::updateParticles(float dt) {
    // Qualidade gráfica: menos partículas nas qualidades menores.
    int q = graphicsQuality();
    float qscale = q >= 2 ? 1.f : q == 1 ? 0.7f : 0.35f;
    for (auto& in : instances) {
        if (in.dead) continue;
        const TypeRT& t = types[(size_t)in.type];
        bool grounded = is3d ? !in.airborne : (t.gravity() > 0 ? in.onGround : true);
        for (size_t e = 0; e < t.emitters.size(); ++e) {
            const ParticleSpec& s = t.emitters[e].spec;
            float& acc = in.emitAcc[std::min<size_t>(e, 3)];
            switch (t.emitters[e].mode) {
                case EmitMode::Continuous: {
                    acc += s.rate * qscale * dt;
                    int n = (int)acc;
                    acc -= (float)n;
                    if (n > 0) emitParticles(in, s, n);
                    break;
                }
                case EmitMode::OnWalk: {
                    bool walking = grounded && (std::fabs(in.vx) + std::fabs(in.vy) > 20);
                    if (walking) {
                        acc += s.rate * qscale * dt;
                        int n = (int)acc;
                        acc -= (float)n;
                        if (n > 0) emitParticles(in, s, n);
                    }
                    break;
                }
                case EmitMode::OnJump:
                    if (in.wasGrounded && !grounded) emitParticles(in, s, std::max(1, (int)(s.burst * qscale)));
                    break;
                case EmitMode::OnLand:
                    if (!in.wasGrounded && grounded) emitParticles(in, s, std::max(1, (int)(s.burst * qscale)));
                    break;
            }
        }
        in.wasGrounded = grounded;
    }
    const int pl = playerIndex();
    for (Particle& p : particles) {
        p.age += dt;
        float k = std::max(0.f, 1.f - p.drag * dt);
        p.vx *= k; p.vy *= k;
        p.vz = p.vz * (p.weather ? 1.f : k) + p.az * dt;
        float wob = p.wobble > 0 ? std::sin(p.age * 2.1f + p.x * 0.05f) * p.wobble : 0.f;
        p.x += (p.vx + wob) * dt;
        p.y += p.vy * dt;
        p.z += p.vz * dt;
        if (p.dieOnGround) {
            float g = is3d ? cellTopAt(p.x, p.y) : 0.f;
            if (p.z <= g) p.age = p.life;
        }
        if (p.bounce >= 0) {   // colide: quica no chão e volta das paredes
            float g = is3d ? cellTopAt(p.x, p.y) : 0.f;
            if (p.z < g && p.vz < 0) { p.z = g; p.vz = -p.vz * p.bounce; p.vx *= 0.8f; p.vy *= 0.8f; }
            bool ow = false;
            if (!is3d && tileSolidAt((int)std::floor(p.x / tileSize), (int)std::floor((p.y - p.z) / tileSize), &ow) && !ow) {
                p.x -= (p.vx + wob) * dt;
                p.vx = -p.vx * p.bounce;
            }
        }
        if (p.attract > 0 && pl >= 0) {   // atraída para o jogador (almas, gemas magnéticas)
            const Instance& P = instances[(size_t)pl];
            float tz = types[(size_t)P.type].h * 0.5f + P.z;
            float dx = P.x - p.x, dy = P.y - p.y, dz = tz - p.z, d = std::sqrt(dx * dx + dy * dy + dz * dz) + 1e-3f;
            float acc = p.attract * tileSize * 20.f;
            p.vx += dx / d * acc * dt; p.vy += dy / d * acc * dt; p.vz += dz / d * acc * dt;
            if (d < tileSize * 0.4f) p.age = p.life;   // chegou
        }
    }
    // Ao sumir: rajada do sub-efeito (faísca que vira fumaça...), com limite para não multiplicar sem fim.
    int subs = 0;
    for (const Particle& p : particles) {
        if (p.age < p.life || p.subPreset < 0 || subs >= 24) continue;
        ParticleSpec sp = particlePreset((ParticlePreset)p.subPreset);
        sp.subPreset = -1;
        for (int k = 0; k < 3; ++k) newParticles_.push_back({sp, p.x, p.y, p.z, p.layer});
        ++subs;
    }
    particles.erase(std::remove_if(particles.begin(), particles.end(), [](const Particle& p) { return p.age >= p.life; }),
                    particles.end());
    for (auto& np : newParticles_) spawnParticle(np.spec, np.x, np.y, np.z, np.layer);
    newParticles_.clear();
}

} // namespace mg
