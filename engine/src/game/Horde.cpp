// Horde.cpp - "bullet heaven": poderes em qualquer direção (2D e 3D) com mira automática, poderes automáticos,
// nível de cada poder, passivas, menu de escolhas ao subir de nível, gerador de hordas, gemas de EXP com ímã e a
// grade de vizinhos que impede a horda de virar uma bola só (e deixa a busca por inimigos barata).
#include "World.h"

#include <algorithm>
#include <cmath>

#include "Project.h"

namespace mg {

namespace {
float clampf2(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
bool isEnemyOfPlayer(const TypeRT& t) {
    return t.health && t.hp.team != Team::Player && t.hp.team != Team::Neutral;
}
}

// ------------------------------------------------------------------ poderes: consulta

const SkillDef* World::skillById(const std::string& id) const {
    for (auto& s : skills) if (s.id == id) return &s;
    return nullptr;
}

int World::skillLevel(const SkillDef& s) const {
    if (!rpg.choices) return 1;
    auto it = state.skillLv.find(s.id);
    return it == state.skillLv.end() ? 0 : it->second;
}

float World::passive(const std::string& stat) const {
    float v = 0;
    for (auto& p : rpg.passives) {
        if (p.stat != stat) continue;
        auto it = state.passiveLv.find(p.id);
        if (it != state.passiveLv.end()) v += p.amount * (float)it->second;
    }
    return v;
}

int World::nearestEnemy(float x, float y, float range, const std::vector<int>* skip) const {
    int best = -1;
    float bd = range * range;
    for (size_t i = 0; i < instances.size(); ++i) {
        const Instance& o = instances[i];
        if (o.dead || o.type < 0) continue;
        const TypeRT& ot = types[(size_t)o.type];
        if (!isEnemyOfPlayer(ot) || ot.invisible) continue;
        if (skip && std::find(skip->begin(), skip->end(), o.uid) != skip->end()) continue;
        float dx = o.x - x, dy = (o.y - ot.h * 0.5f) - y;
        float d = dx * dx + dy * dy;
        if (d < bd) { bd = d; best = (int)i; }
    }
    return best;
}

// Direção do golpe: no plano (visto de cima/3D) para onde o jogador olha, ou para o inimigo mais perto no alcance
// (mira automática); de lado (plataforma), esquerda ou direita.
Vec2 World::aimDir(const Instance& pl, float range, int* target) const {
    const TypeRT& pt = types[(size_t)pl.type];
    if (target) *target = -1;
    if (!pt.topdown) return Vec2(pl.facingLeft ? -1.f : 1.f, 0);
    float h = pl.heading * 3.14159265f / 180.f;
    Vec2 d(std::sin(h), std::cos(h));
    int e = nearestEnemy(pl.x, pl.y - pt.h * 0.5f, std::max(range, 40.f));
    if (e >= 0) {
        const Instance& o = instances[(size_t)e];
        float dx = o.x - pl.x, dy = (o.y - types[(size_t)o.type].h * 0.5f) - (pl.y - pt.h * 0.5f);
        float l = std::sqrt(dx * dx + dy * dy);
        if (l > 1) d = Vec2(dx / l, dy / l);
        if (target) *target = e;
    }
    return d;
}

// ------------------------------------------------------------------ poderes: lançar

bool World::castSkill(const SkillDef& sk, bool manual) {
    int p = playerIndex();
    if (p < 0) return false;
    int lv = std::max(1, skillLevel(sk));
    if (skillCd[sk.id] > 0) return false;
    if (rpg.enabled && state.mp < sk.mp) return false;
    Instance& pl = instances[(size_t)p];
    const TypeRT& pt = types[(size_t)pl.type];
    if (pl.hurtTimer > 0 && manual) return false;
    // Atributos com o nível do poder e as passivas.
    float lvk = (float)(lv - 1);
    float area = (1.f + sk.lvArea * lvk) * (1.f + passive("area"));
    float mul = sk.dmgMul * (1.f + sk.lvDmg * lvk);
    float radius = sk.radius * area, range = sk.range * std::sqrt(area);
    int count = sk.count + sk.lvCount * (lv - 1) + (int)std::lround(passive("count"));
    float cd = sk.cooldown * std::pow(1.f - std::min(0.5f, sk.lvCd), lvk) * std::max(0.25f, 1.f - passive("cooldown"));
    bool flat = pt.topdown;   // plano (visto de cima / 3D): qualquer direção
    int target = -1;
    Vec2 aim = aimDir(pl, range * 1.4f + radius, &target);
    bool needsTarget = sk.kind == SkillKind::Slash || sk.kind == SkillKind::Projectile || sk.kind == SkillKind::Rain ||
                       sk.kind == SkillKind::Chain || (sk.kind == SkillKind::Area && sk.range > sk.radius);
    if (!manual) {
        // Automático: só lança com inimigo no alcance (os de efeito em volta lançam sempre).
        if (needsTarget && target < 0) return false;
        if ((sk.kind == SkillKind::Area || sk.kind == SkillKind::Aura) &&
            nearestEnemy(pl.x, pl.y - pt.h * 0.5f, radius * 1.3f + range) < 0)
            return false;
        if (sk.kind == SkillKind::Heal && pl.hp > effectiveMaxHp(pl) * 0.6f) return false;
    }
    if (rpg.enabled) state.mp -= sk.mp;
    skillCd[sk.id] = cd;
    queueSound(sk.soundPath, manual ? 0.85f : 0.4f);
    if (flat && target >= 0) {   // vira para o alvo (o modelo 3D olha para onde golpeia)
        pl.heading = std::atan2(aim.x, aim.y) * 57.2957795f;
        if (aim.x < -0.2f) pl.facingLeft = true;
        else if (aim.x > 0.2f) pl.facingLeft = false;
    }
    float cy = pl.y - pt.h * 0.5f;
    auto fx = [&](float x, float y) {
        SkillFx f;
        f.x = x; f.y = y; f.mul = mul; f.knock = sk.knock; f.anim = sk.fxAnim; f.scale = sk.fxScale * std::sqrt(area);
        f.flip = aim.x < 0; f.radius = radius; f.hitsLeft = sk.hits;
        f.life = f.maxLife = std::max(0.05f, sk.duration);
        f.tick = sk.hits > 1 ? f.life / sk.hits : 0;
        f.color = sk.color;
        f.kind = (int)sk.kind;
        return f;
    };
    switch (sk.kind) {
        case SkillKind::Slash: {
            if (flat) {
                SkillFx f = fx(pl.x + aim.x * (range * 0.5f + pt.w * 0.3f), cy + aim.y * (range * 0.5f + pt.w * 0.3f));
                f.radius = std::max(radius, range * 0.55f);
                f.ground = true;
                skillFx.push_back(f);
            } else {
                SkillFx f = fx(pl.x + aim.x * range * 0.5f, cy);
                f.w = range; f.h = radius * 2;
                skillFx.push_back(f);
            }
            pl.attackTimer = std::max(pl.attackTimer, 0.25f);
            break;
        }
        case SkillKind::Dash: {
            pl.dashTime = range / std::max(1.f, sk.speed);
            pl.dashVx = aim.x * sk.speed;
            pl.dashVy = flat ? aim.y * sk.speed : 0.f;
            pl.invuln = std::max(pl.invuln, pl.dashTime + 0.1f);
            SkillFx f = fx(pl.x, cy);
            f.follow = true; f.life = f.maxLife = pl.dashTime + 0.05f; f.radius = std::max(radius, pt.w);
            f.hitsLeft = 1; f.tick = 0;
            skillFx.push_back(f);
            break;
        }
        case SkillKind::Projectile: {
            float base = std::atan2(aim.y, aim.x);
            for (int k = 0; k < count; ++k) {
                float a = count > 1 ? (k / (float)(count - 1) - 0.5f) * 2 * sk.spread : 0.f;
                SkillFx f = fx(pl.x + aim.x * pt.w * 0.6f, cy + aim.y * pt.w * 0.6f);
                f.projectile = true; f.pierce = sk.pierce;
                if (flat) { f.vx = std::cos(base + a) * sk.speed; f.vy = std::sin(base + a) * sk.speed; }
                else { f.vx = aim.x * sk.speed * std::cos(a); f.vy = sk.speed * std::sin(a); }
                f.life = f.maxLife = range / std::max(1.f, sk.speed);
                f.hitsLeft = 1; f.tick = 0;
                skillFx.push_back(f);
            }
            break;
        }
        case SkillKind::Area: {
            float off = range > radius ? range - radius : 0.f;
            SkillFx f = fx(pl.x + aim.x * off, cy + (flat ? aim.y * off : 0.f));
            f.ground = flat;
            if (off <= 0) f.follow = true;
            skillFx.push_back(f);
            break;
        }
        case SkillKind::Rain: {
            // Plano: cai em cima de inimigos no alcance (e em volta, se faltarem); de lado: à frente.
            std::vector<int> used;
            for (int k = 0; k < count; ++k) {
                rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
                float rx, ry;
                if (flat) {
                    int e = nearestEnemy(pl.x, cy, range, &used);
                    if (e >= 0) {
                        used.push_back(instances[(size_t)e].uid);
                        rx = instances[(size_t)e].x;
                        ry = instances[(size_t)e].y - types[(size_t)instances[(size_t)e].type].h * 0.5f;
                    } else {
                        float ang = (rng_ % 6283) / 1000.f, dist = 40 + (rng_ % 1000) / 1000.f * std::max(10.f, range - 40);
                        rx = pl.x + std::cos(ang) * dist;
                        ry = cy + std::sin(ang) * dist;
                    }
                } else {
                    float off = 30 + (rng_ % 1000) / 1000.f * std::max(10.f, range - 30);
                    rx = pl.x + aim.x * off;
                    ry = pl.y - radius;
                }
                SkillFx f = fx(rx, ry);
                f.delay = k * 0.12f;
                f.ground = flat;
                skillFx.push_back(f);
            }
            break;
        }
        case SkillKind::Heal: {
            float mx = effectiveMaxHp(pl);
            pl.hp = std::min(mx, pl.hp + mx * sk.heal);
            SkillFx f = fx(pl.x, cy);
            f.damaging = false; f.follow = true; f.ground = flat;
            skillFx.push_back(f);
            break;
        }
        case SkillKind::Shield: {
            shieldTime = sk.duration;
            SkillFx f = fx(pl.x, cy);
            f.damaging = false; f.follow = true;
            skillFx.push_back(f);
            break;
        }
        case SkillKind::Fury: {
            furyTime = sk.duration;
            furyMul = std::max(1.f, sk.dmgMul);
            SkillFx f = fx(pl.x, cy);
            f.damaging = false; f.follow = true; f.life = f.maxLife = std::min(sk.duration, 0.8f);
            skillFx.push_back(f);
            break;
        }
        case SkillKind::Orbit: {
            // Lâminas girando em volta do jogador (acertam várias vezes, a cada "tick").
            for (int k = 0; k < count; ++k) {
                SkillFx f = fx(pl.x, cy);
                f.orbit = true; f.orbitR = std::max(24.f, range); f.orbitA = 6.2831853f * k / count;
                f.orbitW = sk.speed / std::max(24.f, range);
                f.radius = std::max(8.f, radius * 0.5f);
                f.hitsLeft = 1000; f.tick = 0.35f;
                skillFx.push_back(f);
            }
            break;
        }
        case SkillKind::Aura: {
            SkillFx f = fx(pl.x, cy);
            f.follow = true; f.ground = true;
            f.hitsLeft = 1000; f.tick = std::max(0.2f, sk.duration / std::max(1, sk.hits));
            skillFx.push_back(f);
            break;
        }
        case SkillKind::Chain: {
            // Raio: acerta o mais perto e pula para o próximo (cada salto é um traço de luz que some rápido).
            std::vector<int> used;
            float sx = pl.x, sy = cy;
            float hop = std::max(range, 60.f);
            for (int k = 0; k < std::max(1, count); ++k) {
                int e = nearestEnemy(sx, sy, k == 0 ? hop * 1.4f : radius * 3.f + 60.f, &used);
                if (e < 0) break;
                Instance& o = instances[(size_t)e];
                const TypeRT& ot = types[(size_t)o.type];
                float ex = o.x, ey = o.y - ot.h * 0.5f;
                used.push_back(o.uid);
                SkillFx f = fx(sx, sy);
                f.beam = true; f.damaging = false; f.x2 = ex; f.y2 = ey;
                f.life = f.maxLife = 0.22f;
                skillFx.push_back(f);
                o.invuln = 0;
                float base = pt.melee ? pt.mel.damage : 1.f;
                damage(e, attackDamage(-1, e, base, mul * furyMul, true), sx);
                sx = ex; sy = ey;
            }
            break;
        }
    }
    return true;
}

// ------------------------------------------------------------------ menu de subir de nível

void World::buildLevelChoices() {
    levelUp.options.clear();
    std::vector<LevelChoice> pool;
    int freeSlots = 0;
    for (auto& id : state.slots) if (id.empty()) ++freeSlots;
    if (state.slots.size() < (size_t)kSkillSlots) freeSlots += kSkillSlots - (int)state.slots.size();
    for (auto& s : skills) {
        int lv = skillLevel(s);
        if (lv >= s.maxLevel) continue;
        if (lv == 0 && state.level < s.unlock) continue;
        if (lv == 0 && !s.autoCast && freeSlots <= 0) continue;   // sem botão livre para um poder manual novo
        LevelChoice c;
        c.kind = "skill"; c.id = s.id; c.name = s.name; c.icon = s.icon; c.color = s.color;
        c.level = lv + 1; c.isNew = lv == 0;
        c.desc = lv == 0 ? (s.desc.empty() ? std::string(s.autoCast ? "Ataca sozinho." : "Novo botão de poder.") : s.desc)
                         : "Mais forte" + std::string(s.lvCount > 0 ? ", mais golpes" : "") +
                               (s.lvCd > 0 ? ", recarga menor" : "") + ".";
        pool.push_back(c);
    }
    for (auto& p : rpg.passives) {
        auto it = state.passiveLv.find(p.id);
        int lv = it == state.passiveLv.end() ? 0 : it->second;
        if (lv >= p.maxLevel) continue;
        LevelChoice c;
        c.kind = "passive"; c.id = p.id; c.name = p.name; c.desc = p.desc; c.icon = p.icon; c.color = p.color;
        c.level = lv + 1; c.isNew = lv == 0;
        pool.push_back(c);
    }
    // Sorteio sem repetir; poderes novos e evoluções aparecem um pouco mais que passivas.
    int want = std::max(1, rpg.choiceCount);
    while ((int)levelUp.options.size() < want && !pool.empty()) {
        float total = 0;
        for (auto& c : pool) total += c.kind == "skill" ? 1.4f : 1.f;
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        float r = (rng_ % 100000) / 100000.f * total;
        size_t pick = 0;
        for (size_t i = 0; i < pool.size(); ++i) {
            r -= pool[i].kind == "skill" ? 1.4f : 1.f;
            if (r <= 0) { pick = i; break; }
            pick = i;
        }
        levelUp.options.push_back(pool[pick]);
        pool.erase(pool.begin() + (long)pick);
    }
    if (levelUp.options.empty()) {
        LevelChoice c;
        c.kind = "heal"; c.id = "heal"; c.name = "Fôlego"; c.desc = "Recupera toda a vida."; c.icon = "♥";
        c.color = Color(1, 0.35f, 0.4f, 1);
        levelUp.options.push_back(c);
    }
}

bool World::chooseLevelUp(int option) {
    if (!levelUp.active || option < 0 || option >= (int)levelUp.options.size()) return false;
    const LevelChoice c = levelUp.options[(size_t)option];
    if (c.kind == "skill") {
        state.skillLv[c.id] = c.level;
        const SkillDef* s = skillById(c.id);
        if (s && !s->autoCast && c.level == 1) {
            bool placed = false;
            for (auto& id : state.slots) if (id.empty()) { id = c.id; placed = true; break; }
            if (!placed && state.slots.size() < (size_t)kSkillSlots) state.slots.push_back(c.id);
        }
    } else if (c.kind == "passive") {
        state.passiveLv[c.id] = c.level;
        int p = playerIndex();
        if (p >= 0 && rpg.enabled) {   // vida máxima maior já vale agora (e cura a diferença)
            float mx = rpgStats().maxHp;
            Instance& pl = instances[(size_t)p];
            if (mx > pl.maxHp) pl.hp += mx - pl.maxHp;
            pl.maxHp = mx;
        }
    } else {
        int p = playerIndex();
        if (p >= 0) instances[(size_t)p].hp = effectiveMaxHp(instances[(size_t)p]);
    }
    messages.push_back({c.name + (c.kind == "heal" ? "" : " — nível " + std::to_string(c.level)), 2.f});
    if (messages.size() > 4) messages.erase(messages.begin());
    if (--levelUp.pending > 0) buildLevelChoices();
    else { levelUp.active = false; levelUp.options.clear(); levelUp.pending = 0; }
    return true;
}

// ------------------------------------------------------------------ multidão: grade de vizinhos e empurrão

void World::buildCrowdGrid() {
    crowdCell_ = 48;
    crowdCols_ = std::max(1, (int)std::ceil(cols * tileSize / crowdCell_) + 1);
    crowdRows_ = std::max(1, (int)std::ceil(rows * tileSize / crowdCell_) + 1);
    crowdHead_.assign((size_t)crowdCols_ * crowdRows_, -1);
    crowdNext_.assign(instances.size(), -1);
    for (size_t i = 0; i < instances.size(); ++i) {
        const Instance& in = instances[i];
        if (in.dead || in.type < 0 || !types[(size_t)in.type].ai) continue;
        int cx = std::min(crowdCols_ - 1, std::max(0, (int)(in.x / crowdCell_)));
        int cy = std::min(crowdRows_ - 1, std::max(0, (int)(in.y / crowdCell_)));
        size_t c = (size_t)(cy * crowdCols_ + cx);
        crowdNext_[i] = crowdHead_[c];
        crowdHead_[c] = (int)i;
    }
}

// Inimigos que andam no plano se afastam dos vizinhos (a horda se espalha em vez de virar um ponto).
void World::crowdPush(const Instance& in, const TypeRT& t, float& vx, float& vy) const {
    if (crowdHead_.empty()) return;
    float r = std::max(10.f, t.w * 0.9f);
    int cx = (int)(in.x / crowdCell_), cy = (int)(in.y / crowdCell_);
    float px = 0, py = 0;
    int n = 0;
    for (int yy = cy - 1; yy <= cy + 1; ++yy) {
        if (yy < 0 || yy >= crowdRows_) continue;
        for (int xx = cx - 1; xx <= cx + 1; ++xx) {
            if (xx < 0 || xx >= crowdCols_) continue;
            for (int j = crowdHead_[(size_t)(yy * crowdCols_ + xx)]; j >= 0; j = crowdNext_[(size_t)j]) {
                const Instance& o = instances[(size_t)j];
                if (&o == &in || o.dead) continue;
                float dx = in.x - o.x, dy = in.y - o.y;
                float d2 = dx * dx + dy * dy;
                if (d2 >= r * r) continue;
                float d = std::sqrt(d2);
                if (d < 0.01f) { dx = (float)((in.uid % 7) - 3); dy = (float)((in.uid % 5) - 2); d = 1; }
                float k = (r - d) / r;
                px += dx / d * k;
                py += dy / d * k;
                if (++n > 8) break;
            }
        }
    }
    float spd = std::max(40.f, t.aiP.chaseSpeed);
    vx += px * spd * 1.6f;
    vy += py * spd * 1.6f;
}

// ------------------------------------------------------------------ hordas e gemas

void World::onEnemyKilled(Instance& e, const TypeRT& t) {
    ++kills;
    state.globals["abates"] = state.globals["abates"] + 1;
    if (!rpg.enabled || !t.rpgEnemy) return;
    // Saque: chance por inimigo (× "loot" dele); chefe solta 2 itens, no mínimo raros.
    if (rpg.loot.enabled) {
        int ilvl = std::max(state.level, sceneLevel);
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        float roll = (rng_ % 100000) / 100000.f;
        if (t.rpgE.boss) {
            for (int k = 0; k < 2; ++k) dropLoot(e.x + (k ? 20.f : -20.f), e.y, e.layer, makeLoot(ilvl + 2, 2, 3.f));
        } else if (roll < rpg.loot.chance * t.rpgE.loot) {
            dropLoot(e.x, e.y, e.layer, makeLoot(ilvl, t.rpgE.loot >= 10 ? 1 : 0, 1.f + std::min(3.f, t.rpgE.loot / 10.f)));
        }
    }
    if (e.rpgGold > 0 && !rpg.goldItem.empty()) state.items[rpg.goldItem] += (int)std::lround(e.rpgGold);
    int gem = rpg.gemType.empty() ? -1 : typeIndex(rpg.gemType);
    if (gem < 0) { gainExp(std::round(e.rpgExp * (1.0 + passive("exp")))); return; }
    // Muitas gemas no chão: a nova se junta à mais perto (menos objetos, mesma EXP).
    int count = 0, nearest = -1;
    float bd = 1e30f;
    for (size_t i = 0; i < instances.size(); ++i) {
        const Instance& g = instances[i];
        if (g.dead || g.type != gem) continue;
        ++count;
        float d = (g.x - e.x) * (g.x - e.x) + (g.y - e.y) * (g.y - e.y);
        if (d < bd) { bd = d; nearest = (int)i; }
    }
    double value = std::max(1.0, (double)std::round(e.rpgExp));
    if (count >= 150 && nearest >= 0) {
        instances[(size_t)nearest].vars["exp"] += value;
        return;
    }
    Json j = Json::object();
    j["uid"] = nextSpawnUid();
    j["type"] = rpg.gemType;
    j["x"] = e.x;
    j["y"] = e.y;
    Instance g = makeInstance(j);
    g.layer = e.layer;
    g.vars["exp"] = value;
    pending_.push_back(g);
}

int World::nextSpawnUid() {
    if (spawnUid_ <= 0) {
        for (auto& in : instances) spawnUid_ = std::max(spawnUid_, in.uid);
        for (auto& in : pending_) spawnUid_ = std::max(spawnUid_, in.uid);
    }
    return ++spawnUid_;
}

void World::updateGems(float dt) {
    int p = playerIndex();
    if (p < 0) return;
    Instance& pl = instances[(size_t)p];
    const TypeRT& pt = types[(size_t)pl.type];
    float px = pl.x, py = pl.y - pt.h * 0.5f;
    float magnetMul = 1.f + passive("magnet");
    for (auto& g : instances) {
        if (g.dead || g.type < 0) continue;
        const TypeRT& gt = types[(size_t)g.type];
        if (!gt.gem) continue;
        float dx = px - g.x, dy = py - (g.y - gt.h * 0.5f);
        float d = std::sqrt(dx * dx + dy * dy);
        float mag = gt.gemP.magnet * tileSize * magnetMul;
        if (d < pt.w * 0.6f + gt.w * 0.5f + 6) {
            auto it = g.vars.find("exp");
            gainExp((it != g.vars.end() ? it->second : gt.gemP.value) * (1.0 + passive("exp")));
            g.dead = true;
            queueSound(gt.pickupSound, 0.35f);
            continue;
        }
        if (d < mag || g.vars.count("puxada")) {
            g.vars["puxada"] = 1;   // uma vez puxada, vai até o jogador
            float spd = gt.gemP.speed + (mag - std::min(mag, d)) * 2.f;
            g.x += dx / std::max(1.f, d) * spd * dt;
            g.y += dy / std::max(1.f, d) * spd * dt;
        }
    }
}

void World::updateHorde(float dt) {
    int p = playerIndex();
    // Regeneração (passiva).
    if (p >= 0) {
        float regen = passive("regen");
        if (regen > 0) {
            Instance& pl = instances[(size_t)p];
            pl.hp = std::min(effectiveMaxHp(pl), pl.hp + regen * dt);
        }
    }
    // Geradores de horda: cada um no mapa nasce inimigos em volta do jogador, fora da tela, cada vez mais rápido.
    if (p < 0) return;
    const Instance& pl = instances[(size_t)p];
    bool any = false;
    for (auto& sp : instances) {
        if (sp.dead || sp.type < 0 || !types[(size_t)sp.type].horde) continue;
        const HordeP& h = types[(size_t)sp.type].hordeP;
        if (!h.stopVar.empty() && state.globals[h.stopVar] > 0) break;   // parou (ex.: amanheceu)
        any = true;
        float k = clampf2(hordeTime / std::max(1.f, h.ramp), 0, 1);
        float rate = h.rate0 + (h.rate1 - h.rate0) * k;
        hordeAcc_ += rate * dt;
        if (h.eliteEvery > 0 && !h.eliteType.empty()) eliteAcc_ += dt;
        int alive = 0;
        for (auto& o : instances)
            if (!o.dead && o.type >= 0 && types[(size_t)o.type].ai) ++alive;
        for (auto& o : pending_)
            if (o.type >= 0 && types[(size_t)o.type].ai) ++alive;
        auto spawnOne = [&](const std::string& typeId) {
            int ti = typeIndex(typeId);
            if (ti < 0) return;
            for (int tries = 0; tries < 8; ++tries) {
                rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
                float ang = (rng_ % 6283) / 1000.f;
                float dist = (h.minDist + (rng_ % 1000) / 1000.f * std::max(0.f, h.maxDist - h.minDist)) * tileSize;
                float x = pl.x + std::cos(ang) * dist, y = pl.y + std::sin(ang) * dist;
                const TypeRT& tt = types[(size_t)ti];
                if (x < tt.w || y < tt.h || x > cols * tileSize - tt.w || y > rows * tileSize - 2) continue;
                if (solidAt(Rect(x - tt.w * 0.5f, y - tt.h, tt.w, tt.h), nullptr)) continue;
                Json j = Json::object();
                j["uid"] = nextSpawnUid();
                j["type"] = typeId;
                j["x"] = x;
                j["y"] = y;
                Instance in = makeInstance(j);
                in.layer = pl.layer;
                // A horda endurece com o tempo: vida e ataque crescem por minuto.
                float g = 1.f + h.growth * hordeTime / 60.f;
                in.hp *= g; in.maxHp *= g;
                in.rpgAtk *= 1.f + (g - 1.f) * 0.6f;
                pending_.push_back(in);
                ++alive;
                return;
            }
        };
        while (hordeAcc_ >= 1.f) {
            hordeAcc_ -= 1.f;
            if (alive >= h.maxAlive) { hordeAcc_ = 0; break; }
            // Escolhe entre os tipos já liberados pelo tempo (os mais novos aparecem menos no começo).
            std::vector<const std::string*> opts;
            if (!h.types[0].empty()) opts.push_back(&h.types[0]);
            if (!h.types[1].empty() && hordeTime >= h.t2) opts.push_back(&h.types[1]);
            if (!h.types[2].empty() && hordeTime >= h.t3) opts.push_back(&h.types[2]);
            if (opts.empty()) break;
            rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
            spawnOne(*opts[rng_ % opts.size()]);
        }
        if (h.eliteEvery > 0 && eliteAcc_ >= h.eliteEvery && !h.eliteType.empty()) {
            eliteAcc_ = 0;
            spawnOne(h.eliteType);
        }
        break;   // um gerador por fase basta
    }
    if (any) {
        hordeTime += dt;
        state.globals["tempo"] = std::floor(hordeTime);
    }
}

} // namespace mg
