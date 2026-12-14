#include "script/Script.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

#include "game/Project.h"
#include "game/World.h"

#include "lua/lauxlib.h"
#include "lua/lua.h"
#include "lua/lualib.h"

namespace mg {

namespace {

ScriptHost* host(lua_State* L) {
    return *static_cast<ScriptHost**>(lua_getextraspace(L));
}

void* luaAlloc(void* ud, void* ptr, size_t osize, size_t nsize) {
    ScriptHost* h = static_cast<ScriptHost*>(ud);
    size_t old = ptr ? osize : 0;
    if (nsize == 0) {
        std::free(ptr);
        h->memUsed -= old;
        return nullptr;
    }
    if (h->memUsed - old + nsize > ScriptHost::kMemLimit) return nullptr;   // Lua acusa "not enough memory"
    void* p = std::realloc(ptr, nsize);
    if (p) h->memUsed = h->memUsed - old + nsize;
    return p;
}

void countHook(lua_State* L, lua_Debug*) {
    ScriptHost* h = host(L);
    h->budget -= 1000;
    if (h->budget < 0) luaL_error(L, "o script demorou demais (laço infinito?)");
}

// ---- conversões
Json toJson(lua_State* L, int idx, int depth = 0) {
    idx = lua_absindex(L, idx);
    switch (lua_type(L, idx)) {
        case LUA_TBOOLEAN: return Json(lua_toboolean(L, idx) != 0);
        case LUA_TNUMBER: return Json(lua_tonumber(L, idx));
        case LUA_TSTRING: return Json(std::string(lua_tostring(L, idx)));
        case LUA_TTABLE: {
            if (depth > 8) return Json();
            lua_Integer n = (lua_Integer)lua_rawlen(L, idx);
            if (n > 0) {
                Json a = Json::array();
                for (lua_Integer i = 1; i <= n; ++i) {
                    lua_rawgeti(L, idx, i);
                    a.push(toJson(L, -1, depth + 1));
                    lua_pop(L, 1);
                }
                return a;
            }
            Json o = Json::object();
            lua_pushnil(L);
            while (lua_next(L, idx)) {
                if (lua_type(L, -2) == LUA_TSTRING) o[lua_tostring(L, -2)] = toJson(L, -1, depth + 1);
                lua_pop(L, 1);
            }
            return o;
        }
        default: return Json();
    }
}

int indexOfUid(World& w, lua_State* L, int arg) {
    if (lua_isnoneornil(L, arg)) return -1;
    int uid = (int)luaL_checkinteger(L, arg);
    for (size_t i = 0; i < w.instances.size(); ++i) if (w.instances[i].uid == uid && !w.instances[i].dead) return (int)i;
    return -1;
}

Instance* inst(lua_State* L, int arg) {
    World& w = host(L)->world();
    int i = indexOfUid(w, L, arg);
    return i >= 0 ? &w.instances[(size_t)i] : nullptr;
}

void pushUid(lua_State* L, int index) {
    World& w = host(L)->world();
    if (index >= 0 && index < (int)w.instances.size()) lua_pushinteger(L, w.instances[(size_t)index].uid);
    else lua_pushnil(L);
}

float ts(lua_State* L) { return (float)std::max(1, host(L)->world().tileSize); }

// ---- tabela jogo (posições e velocidades em tiles)
void pushNum(lua_State* L, double v) {
    // Inteiro quando der (texto "5" em vez de "5.0").
    if (v == std::floor(v) && std::fabs(v) < 9e15) lua_pushinteger(L, (lua_Integer)v);
    else lua_pushnumber(L, v);
}
int j_var(lua_State* L) { pushNum(L, host(L)->world().varValue(luaL_checkstring(L, 1))); return 1; }
int j_setVar(lua_State* L, const char* op) {
    Json s = Json::array(), e = Json::object();
    e["var"] = std::string(luaL_checkstring(L, 1));
    e["op"] = std::string(op);
    e["value"] = (double)luaL_checknumber(L, 2);
    s.push(e);
    host(L)->world().applySets(s);
    return 0;
}
int j_definir(lua_State* L) { return j_setVar(L, "set"); }
int j_somar(lua_State* L) { return j_setVar(L, "add"); }
int j_mensagem(lua_State* L) {
    World& w = host(L)->world();
    w.messages.push_back({luaL_checkstring(L, 1), (float)luaL_optnumber(L, 2, 2)});
    if (w.messages.size() > 4) w.messages.erase(w.messages.begin());
    return 0;
}
int j_acao(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    ScriptHost* h = host(L);
    Json a = toJson(L, 1);
    int self = lua_isnoneornil(L, 2) ? h->self : indexOfUid(h->world(), L, 2);
    int other = lua_isnoneornil(L, 3) ? h->other : indexOfUid(h->world(), L, 3);
    if (!a.isObject() || a.getStr("type").empty()) return luaL_error(L, "jogo.acao precisa de {type = \"...\"}");
    h->world().runAction(a, self, other);
    return 0;
}
int j_jogador(lua_State* L) { pushUid(L, host(L)->world().playerIndex()); return 1; }
int j_objetos(lua_State* L) {
    World& w = host(L)->world();
    std::string name = luaL_optstring(L, 1, "");
    lua_newtable(L);
    int n = 0;
    for (auto& in : w.instances) {
        if (in.dead || in.type < 0) continue;
        const TypeRT& t = w.types[(size_t)in.type];
        if (!name.empty() && t.name != name && t.id != name) continue;
        lua_pushinteger(L, in.uid);
        lua_rawseti(L, -2, ++n);
    }
    return 1;
}
int j_tipo(lua_State* L) {
    Instance* in = inst(L, 1);
    if (!in || in->type < 0) { lua_pushnil(L); return 1; }
    lua_pushstring(L, host(L)->world().types[(size_t)in->type].name.c_str());
    return 1;
}
int j_posicao(lua_State* L) {
    Instance* in = inst(L, 1);
    if (!in) return 0;
    lua_pushnumber(L, in->x / ts(L));
    lua_pushnumber(L, in->y / ts(L));
    lua_pushnumber(L, in->z / ts(L));
    return 3;
}
int j_mover(lua_State* L) {
    Instance* in = inst(L, 1);
    if (!in) return 0;
    in->x = (float)luaL_checknumber(L, 2) * ts(L);
    in->y = (float)luaL_checknumber(L, 3) * ts(L);
    if (!lua_isnoneornil(L, 4)) in->z = (float)luaL_checknumber(L, 4) * ts(L);
    return 0;
}
int j_velocidade(lua_State* L) {
    Instance* in = inst(L, 1);
    if (!in) return 0;
    if (!lua_isnoneornil(L, 2)) {
        in->vx = (float)luaL_checknumber(L, 2) * ts(L);
        in->vy = (float)luaL_optnumber(L, 3, in->vy / ts(L)) * ts(L);
        if (in->vy < 0) in->onGround = false;
    }
    lua_pushnumber(L, in->vx / ts(L));
    lua_pushnumber(L, in->vy / ts(L));
    return 2;
}
int j_varobj(lua_State* L) {
    Instance* in = inst(L, 1);
    std::string n = luaL_checkstring(L, 2);
    if (!in) { lua_pushnumber(L, 0); return 1; }
    if (!lua_isnoneornil(L, 3)) in->vars[n] = luaL_checknumber(L, 3);
    auto it = in->vars.find(n);
    lua_pushnumber(L, it == in->vars.end() ? 0 : it->second);
    return 1;
}
int j_vida(lua_State* L) {
    Instance* in = inst(L, 1);
    if (!in) { lua_pushnumber(L, 0); return 1; }
    if (!lua_isnoneornil(L, 2)) in->hp = (float)luaL_checknumber(L, 2);
    lua_pushnumber(L, in->hp);
    return 1;
}
int j_remover(lua_State* L) {
    Instance* in = inst(L, 1);
    if (in) in->dead = true;
    return 0;
}
int j_criar(lua_State* L) {
    World& w = host(L)->world();
    std::string name = luaL_checkstring(L, 1);
    std::string id;
    for (auto& t : w.types) if (t.name == name || t.id == name) { id = t.id; break; }
    if (id.empty()) return luaL_error(L, "tipo de objeto \"%s\" não existe", name.c_str());
    Json a = Json::object();
    a["type"] = std::string("spawn");
    a["object"] = id;
    a["at"] = std::string("none");
    a["dx"] = 0; a["dy"] = 0;
    size_t before = w.pendingCount();
    w.runAction(a, -1, -1);
    if (w.pendingCount() == before) return 0;
    Instance& in = w.pendingBack();
    in.x = (float)luaL_checknumber(L, 2) * ts(L);
    in.y = (float)luaL_checknumber(L, 3) * ts(L);
    in.ox = in.x; in.oy = in.y;
    lua_pushinteger(L, in.uid);
    return 1;
}
int j_distancia(lua_State* L) {
    Instance* a = inst(L, 1);
    Instance* b = inst(L, 2);
    if (!a || !b) { lua_pushnumber(L, 1e9); return 1; }
    lua_pushnumber(L, std::sqrt((a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y)) / ts(L));
    return 1;
}
int j_tempo(lua_State* L) { lua_pushnumber(L, host(L)->world().time); return 1; }
int j_botao(lua_State* L) {
    int i = inputFromName(luaL_checkstring(L, 1));
    lua_pushboolean(L, i >= 0 && host(L)->world().inputHeld(i));
    return 1;
}
int j_print(lua_State* L) {
    std::string s;
    int n = lua_gettop(L);
    for (int i = 1; i <= n; ++i) {
        if (i > 1) s += "  ";
        s += luaL_tolstring(L, i, nullptr);
        lua_pop(L, 1);
    }
    auto& log = host(L)->log();
    log.push_back(s);
    if (log.size() > 50) log.erase(log.begin());
    return 0;
}

// ---- recursos novos: sinais, grupos, raios, textos, linhas do tempo, marcas e camadas
int j_sinal(lua_State* L) {
    ScriptHost* h = host(L);
    h->world().emitSignal(luaL_checkstring(L, 1), lua_isnoneornil(L, 2) ? h->self : indexOfUid(h->world(), L, 2));
    return 0;
}
int j_grupo(lua_State* L) {   // jogo.grupo(uid, "inimigos") -> verdadeiro/falso
    Instance* in = inst(L, 1);
    lua_pushboolean(L, in && in->type >= 0 && host(L)->world().inGroup(in->type, luaL_checkstring(L, 2)));
    return 1;
}
int j_doGrupo(lua_State* L) {   // jogo.doGrupo("inimigos") -> lista de uids
    World& w = host(L)->world();
    std::string g = luaL_checkstring(L, 1);
    lua_newtable(L);
    int n = 0;
    for (auto& in : w.instances) {
        if (in.dead || in.type < 0 || !w.inGroup(in.type, g)) continue;
        lua_pushinteger(L, in.uid);
        lua_rawseti(L, -2, ++n);
    }
    return 1;
}
int j_raio(lua_State* L) {   // jogo.raio(uid, dx, dy, alcance_tiles, "wall"|"player"|"object"|"group:x") -> acertou, uid, distância
    World& w = host(L)->world();
    int i = indexOfUid(w, L, 1);
    if (i < 0) { lua_pushboolean(L, 0); return 1; }
    const Instance& in = w.instances[(size_t)i];
    const TypeRT& t = w.types[(size_t)in.type];
    float dx = (float)luaL_checknumber(L, 2), dy = (float)luaL_checknumber(L, 3);
    float len = (float)luaL_optnumber(L, 4, 5) * ts(L);
    std::string what = luaL_optstring(L, 5, "wall");
    int hit = -1;
    float dist = 0;
    bool ok = w.raycast(in.x, in.y - t.h * 0.5f, dx, dy, len, what, i, &hit, &dist);
    lua_pushboolean(L, ok);
    pushUid(L, hit);
    lua_pushnumber(L, dist / ts(L));
    return 3;
}
int j_texto(lua_State* L) {   // jogo.texto("nome", "valor") define; jogo.texto("nome") lê
    World& w = host(L)->world();
    std::string k = luaL_checkstring(L, 1);
    if (lua_isnoneornil(L, 2)) {
        auto it = w.textVars.find(k);
        lua_pushstring(L, it == w.textVars.end() ? "" : it->second.c_str());
        return 1;
    }
    w.textVars[k] = std::string(luaL_tolstring(L, 2, nullptr)).substr(0, 200);
    lua_pop(L, 1);
    return 0;
}
int j_linhaDoTempo(lua_State* L) {   // jogo.linhaDoTempo("id ou nome", uid)
    ScriptHost* h = host(L);
    World& w = h->world();
    int target = lua_isnoneornil(L, 2) ? h->self : indexOfUid(w, L, 2);
    w.playTimeline(luaL_checkstring(L, 1), target, h->self);
    return 0;
}
int j_marca(lua_State* L) {   // jogo.marca(x, y, tamanho_tiles, "#cor", segundos)
    World& w = host(L)->world();
    Color c = Color::fromHex(luaL_optstring(L, 4, "#3a2a20"), Color(0.23f, 0.16f, 0.12f, 1));
    c.a = 0.8f;
    w.addDecal((float)luaL_checknumber(L, 1) * ts(L), (float)luaL_checknumber(L, 2) * ts(L), (float)luaL_optnumber(L, 3, 1) * ts(L),
               c, (float)luaL_optnumber(L, 5, 10));
    return 0;
}
int j_efeito(lua_State* L) {   // jogo.efeito(uid, "flash"|"tint"|"gray"|"dissolve"|"hologram"|"invert"|"none", segundos)
    ScriptHost* h = host(L);
    World& w = h->world();
    int i = indexOfUid(w, L, 1);
    if (i < 0) return 0;
    Json a = Json::object();
    a["type"] = "objectEffect"; a["target"] = "self";
    a["effect"] = std::string(luaL_optstring(L, 2, "flash"));
    a["seconds"] = (double)luaL_optnumber(L, 3, 1);
    a["amount"] = 1.0;
    w.runAction(a, i, -1);
    return 0;
}
int j_girar(lua_State* L) {   // jogo.girar(uid, graus) e jogo.girar(uid) -> graus
    Instance* in = inst(L, 1);
    if (!in) return 0;
    if (lua_isnoneornil(L, 2)) { lua_pushnumber(L, in->rot); return 1; }
    in->rot = (float)luaL_checknumber(L, 2);
    return 0;
}
int j_prender(lua_State* L) {   // jogo.prender(filho, pai) / jogo.prender(filho) solta
    World& w = host(L)->world();
    int c = indexOfUid(w, L, 1);
    if (c < 0) return 0;
    if (lua_isnoneornil(L, 2)) w.instances[(size_t)c].parentUid = 0;
    else { int p = indexOfUid(w, L, 2); if (p >= 0) w.attach(c, p); }
    return 0;
}

}  // namespace

ScriptHost::ScriptHost(World& w) : w_(w) {
    L_ = lua_newstate(luaAlloc, this);
    if (!L_) return;
    *static_cast<ScriptHost**>(lua_getextraspace(L_)) = this;
    // Só bibliotecas seguras.
    const luaL_Reg libs[] = {{LUA_GNAME, luaopen_base}, {LUA_STRLIBNAME, luaopen_string}, {LUA_TABLIBNAME, luaopen_table},
                             {LUA_MATHLIBNAME, luaopen_math}, {LUA_UTF8LIBNAME, luaopen_utf8}, {LUA_COLIBNAME, luaopen_coroutine}};
    for (auto& l : libs) {
        luaL_requiref(L_, l.name, l.func, 1);
        lua_pop(L_, 1);
    }
    for (const char* bad : {"dofile", "loadfile", "load", "require", "collectgarbage"}) {
        lua_pushnil(L_);
        lua_setglobal(L_, bad);
    }
    lua_pushcfunction(L_, j_print);
    lua_setglobal(L_, "print");
    const luaL_Reg api[] = {{"var", j_var}, {"definir", j_definir}, {"somar", j_somar}, {"mensagem", j_mensagem},
                            {"acao", j_acao}, {"jogador", j_jogador}, {"objetos", j_objetos}, {"tipo", j_tipo},
                            {"posicao", j_posicao}, {"mover", j_mover}, {"velocidade", j_velocidade}, {"varobj", j_varobj},
                            {"vida", j_vida}, {"remover", j_remover}, {"criar", j_criar}, {"distancia", j_distancia},
                            {"tempo", j_tempo}, {"botao", j_botao},
                            {"sinal", j_sinal}, {"grupo", j_grupo}, {"doGrupo", j_doGrupo}, {"raio", j_raio},
                            {"texto", j_texto}, {"linhaDoTempo", j_linhaDoTempo}, {"marca", j_marca}, {"efeito", j_efeito},
                            {"girar", j_girar}, {"prender", j_prender}, {nullptr, nullptr}};
    luaL_newlib(L_, api);
    lua_setglobal(L_, "jogo");
    lua_sethook(L_, countHook, LUA_MASKCOUNT, 1000);
}

ScriptHost::~ScriptHost() {
    if (L_) lua_close(L_);
}

void ScriptHost::addError(const std::string& e) {
    errors_.push_back(e);
    if (errors_.size() > 20) errors_.erase(errors_.begin());
    w_.lastError = "Script: " + e;
}

bool ScriptHost::pcall(int nargs, int nres, const char* what) {
    budget = kInstrBudget;
    if (lua_pcall(L_, nargs, nres, 0) != LUA_OK) {
        std::string msg = lua_tostring(L_, -1) ? lua_tostring(L_, -1) : "erro";
        lua_pop(L_, 1);
        addError(std::string(what) + ": " + msg);
        return false;
    }
    return true;
}

void ScriptHost::load(const Json& scripts) {
    if (!L_) { addError("sem memória para o Lua"); return; }
    for (auto& s : scripts.items()) {
        std::string code = s.getStr("code");
        if (code.empty()) continue;
        std::string name = "=" + s.getStr("name", s.getStr("id"));
        if (luaL_loadbufferx(L_, code.data(), code.size(), name.c_str(), "t") != LUA_OK) {
            addError(lua_tostring(L_, -1) ? lua_tostring(L_, -1) : "erro de sintaxe");
            lua_pop(L_, 1);
            continue;
        }
        pcall(0, 0, s.getStr("name", "script").c_str());
    }
}

bool ScriptHost::has(const std::string& name) {
    if (!L_) return false;
    lua_getglobal(L_, name.c_str());
    bool f = lua_isfunction(L_, -1);
    lua_pop(L_, 1);
    return f;
}

bool ScriptHost::call(const std::string& name, int s, int o, bool* ok) {
    if (ok) *ok = false;
    if (!L_ || name.empty()) return false;
    lua_getglobal(L_, name.c_str());
    if (!lua_isfunction(L_, -1)) {
        lua_pop(L_, 1);
        addError("função \"" + name + "\" não existe");
        return false;
    }
    int ps = self, po = other;
    self = s; other = o;
    pushUid(L_, s);
    pushUid(L_, o);
    bool r = false;
    if (pcall(2, 1, name.c_str())) {
        r = lua_toboolean(L_, -1) != 0;
        lua_pop(L_, 1);
        if (ok) *ok = true;
    }
    self = ps; other = po;
    return r;
}

void ScriptHost::start() {
    frameBroken_ = false;
    if (has("inicio")) call("inicio", -1, -1);
}

void ScriptHost::frame(float dt) {
    if (frameBroken_ || !L_) return;
    lua_getglobal(L_, "quadro");
    if (!lua_isfunction(L_, -1)) { lua_pop(L_, 1); return; }
    self = other = -1;
    lua_pushnumber(L_, dt);
    if (!pcall(1, 0, "quadro")) frameBroken_ = true;   // um erro por fase, não um por quadro
}

std::string scriptSyntaxCheck(const std::string& code, const std::string& name) {
    lua_State* L = luaL_newstate();
    if (!L) return "sem memória";
    std::string err;
    std::string chunk = "=" + name;
    if (luaL_loadbufferx(L, code.data(), code.size(), chunk.c_str(), "t") != LUA_OK)
        err = lua_tostring(L, -1) ? lua_tostring(L, -1) : "erro";
    lua_close(L);
    return err;
}

} // namespace mg
