// Loot.cpp - saque estilo Diablo: equipamentos gerados na hora (raridade, atributos sorteados, nome), o saque no
// chão (feixe de luz na cor da raridade, ver Scene3D), pegar ao encostar (equipa sozinho se for melhor) e vender.
#include "World.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "Project.h"

namespace mg {

namespace {

struct SlotInfo {
    const char* slot;
    const char* icon;
    const char* commons[3];      // nome do item comum
    const char* rares[5];        // primeira parte do nome de itens raros
    const char* legend;          // nome do lendário
    const char* main;            // atributo principal
};

const SlotInfo kSlots[] = {
    {"arma", "⚔", {"Espada", "Machado", "Maça"}, {"Presa", "Cutelo", "Lâmina", "Ceifadora", "Martelo"}, "Juramento de Valtorre", "atk"},
    {"armadura", "⛨", {"Cota de malha", "Couraça", "Gibão"}, {"Couraça", "Manto", "Cota", "Veste", "Carapaça"},
     "Manto da Última Vigília", "def"},
    {"elmo", "⛑", {"Elmo", "Capuz", "Elmo de ferro"}, {"Elmo", "Coroa", "Capuz", "Viseira", "Diadema"}, "Coroa de Cinzas", "def"},
    {"amuleto", "❂", {"Amuleto", "Talismã", "Pingente"}, {"Amuleto", "Talismã", "Relicário", "Pingente", "Medalhão"},
     "Lágrima de Morvath", "mp"},
    {"anel", "◍", {"Anel", "Aro", "Anel de prata"}, {"Anel", "Sinete", "Aro", "Elo", "Aliança"}, "Selo do Vigilante", "crit"},
};
const char* kRareSuffix[] = {"do Crepúsculo", "da Cripta", "do Lamento", "das Cinzas", "do Corvo", "da Vigília", "do Abismo",
                             "da Última Luz", "do Sepulcro", "da Lua Negra"};
// Sufixo do item mágico pelo atributo extra que ele ganhou.
const char* suffixFor(const std::string& stat) {
    if (stat == "atk") return "da Fúria";
    if (stat == "def") return "do Vigia";
    if (stat == "maxHp") return "do Urso";
    if (stat == "mp") return "do Sábio";
    return "da Sorte";
}
const char* kRarityName[] = {"Comum", "Mágico", "Raro", "Lendário"};
const char* kRarityColor[] = {"#d8d8d8", "#6b9dff", "#ffd24a", "#ff8a1f"};

}  // namespace

const Json* World::itemDef(const std::string& id) const {
    auto it = state.loot.find(id);
    if (it != state.loot.end()) return &it->second;
    return proj_ ? findById(proj_->get("items"), id) : nullptr;
}

float World::itemScore(const Json& d) {
    return (float)((d.getNum("damage") + d.getNum("atk")) * 1.0 + d.getNum("def") * 1.2 + d.getNum("maxHp") * 0.12 +
                   d.getNum("mp") * 0.05 + d.getNum("crit") * 60.0);
}

std::string World::makeLoot(int ilvl, int rarityMin, float boost) {
    auto rnd = [&]() {
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        return (rng_ % 100000) / 100000.f;
    };
    ilvl = std::max(1, ilvl);
    // Raridade: comum 62%, mágico 27%, raro 9%, lendário 2% (o bônus empurra para cima).
    float r = rnd() / std::max(0.2f, boost);
    int rarity = r < 0.02f ? 3 : r < 0.11f ? 2 : r < 0.38f ? 1 : 0;
    rarity = std::max(rarity, std::min(3, rarityMin));
    const SlotInfo& si = kSlots[(int)(rnd() * 5) % 5];
    Json d = Json::object();
    d["slot"] = si.slot;
    d["icon"] = si.icon;
    d["rarity"] = rarity;
    d["rarityName"] = kRarityName[rarity];
    d["color"] = kRarityColor[rarity];
    d["level"] = ilvl;
    d["loot"] = true;
    float q = 1.f + 0.3f * rarity;   // raros e lendários têm números maiores
    auto add = [&](const std::string& stat, float v) {
        const char* key = stat == "atk" ? "damage" : stat.c_str();
        d[key] = std::round((d.getNum(key) + v) * (stat == "crit" ? 1000.0 : 1.0)) / (stat == "crit" ? 1000.0 : 1.0);
    };
    auto roll = [&](const std::string& stat) {
        float v = stat == "atk" ? 1.5f + ilvl * 0.9f : stat == "def" ? 1.f + ilvl * 0.55f : stat == "maxHp" ? 6.f + ilvl * 3.5f
                : stat == "mp" ? 4.f + ilvl * 1.6f : 0.02f + std::min(0.04f, ilvl * 0.002f);
        v *= (0.75f + rnd() * 0.5f) * q;
        if (stat != "crit") v = std::max(1.f, std::round(v));
        add(stat, v);
    };
    roll(si.main);
    if (std::string(si.slot) == "armadura") roll("maxHp");
    const char* extras[] = {"atk", "def", "maxHp", "mp", "crit"};
    int nExtra = rarity == 0 ? 0 : rarity == 1 ? 1 : rarity == 2 ? 2 + (rnd() < 0.5f) : 4;
    std::string first;
    for (int k = 0; k < nExtra; ++k) {
        std::string st = extras[(int)(rnd() * 5) % 5];
        if (first.empty()) first = st;
        roll(st);
    }
    std::string name;
    if (rarity == 3) name = si.legend;
    else if (rarity == 2) name = std::string(si.rares[(int)(rnd() * 5) % 5]) + " " + kRareSuffix[(int)(rnd() * 10) % 10];
    else if (rarity == 1) name = std::string(si.commons[(int)(rnd() * 3) % 3]) + " " + suffixFor(first);
    else name = si.commons[(int)(rnd() * 3) % 3];
    d["name"] = name;
    // Preço de venda (ouro).
    d["price"] = std::max(1, (int)std::round(itemScore(d) * (1 + rarity) * 0.6f));
    std::string id = "saque_" + std::to_string(++state.lootSeq);
    d["id"] = id;
    state.loot[id] = d;
    return id;
}

void World::dropLoot(float x, float y, int layer, const std::string& itemId) {
    const Json* d = itemDef(itemId);
    int ti = rpg.loot.dropType.empty() ? -1 : typeIndex(rpg.loot.dropType);
    if (!d) return;
    if (ti < 0) {   // sem objeto de saque: vai direto para o inventário
        state.items[itemId] += 1;
        return;
    }
    Json j = Json::object();
    j["uid"] = nextSpawnUid();
    j["type"] = rpg.loot.dropType;
    j["x"] = x;
    j["y"] = y;
    Instance in = makeInstance(j);
    in.layer = layer;
    std::string num = itemId.substr(itemId.find_last_of('_') + 1);
    in.vars["saque"] = std::atof(num.c_str());
    Color c = Color::fromHex(d->getStr("color", "#ffffff").c_str(), Color(1, 1, 1, 1));
    in.vars["corR"] = c.r; in.vars["corG"] = c.g; in.vars["corB"] = c.b;
    in.vars["raridade"] = d->getNum("rarity");
    pending_.push_back(in);
    if (d->getInt("rarity") >= 2) queueSound(rpg.loot.rareSound, d->getInt("rarity") >= 3 ? 1.f : 0.7f, x, y, true);
}

void World::updateLootPickup() {
    if (rpg.loot.dropType.empty()) return;
    int ti = typeIndex(rpg.loot.dropType);
    int p = playerIndex();
    if (ti < 0 || p < 0) return;
    Instance& pl = instances[(size_t)p];
    const TypeRT& pt = types[(size_t)pl.type];
    for (auto& o : instances) {
        if (o.dead || o.type != ti) continue;
        float dx = o.x - pl.x, dy = o.y - pl.y;
        float reach = pt.w * 0.5f + types[(size_t)ti].w * 0.5f + 8;
        if (dx * dx + dy * dy > reach * reach) continue;
        o.dead = true;
        auto v = o.vars.find("saque");
        if (v == o.vars.end()) continue;
        std::string id = "saque_" + std::to_string((int)std::lround(v->second));
        const Json* d = itemDef(id);
        if (!d) continue;
        state.items[id] += 1;
        queueSound(types[(size_t)ti].pickupSound, 0.7f);
        std::string msg = "★ " + d->getStr("name") + " (" + d->getStr("rarityName") + ")";
        // Equipa sozinho se o encaixe está vazio ou se é melhor que o atual.
        if (rpg.loot.autoEquip && !d->getStr("slot").empty()) {
            auto eq = state.equipped.find(d->getStr("slot"));
            const Json* cur = eq == state.equipped.end() ? nullptr : itemDef(eq->second);
            if (!cur || itemScore(*d) > itemScore(*cur)) {
                equipItem(id, true);
                msg += " — equipado";
            }
        }
        messages.push_back({msg, 3.f});
        if (messages.size() > 4) messages.erase(messages.begin());
    }
}

bool World::sellItem(const std::string& id) {
    auto it = state.items.find(id);
    const Json* d = itemDef(id);
    if (it == state.items.end() || it->second <= 0 || !d) return false;
    for (auto& e : state.equipped) if (e.second == id) return false;   // equipado não vende
    int price = d->getInt("price", 1);
    if (!rpg.goldItem.empty()) state.items[rpg.goldItem] += price;
    if (--it->second <= 0) {
        state.items.erase(it);
        state.loot.erase(id);
    }
    return true;
}

}  // namespace mg
