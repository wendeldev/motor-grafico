#include "EngineApi.h"

#include "../studio/AssetStudio.h"
#include "../render/Model3D.h"
#include "../render/Image.h"

#include "../render/AssetLoader.h"

#include "../game/Assistant.h"

#include <cstdio>
#include "../render/Scene3D.h"

#include "../../third_party/stb_image.h"
#include "../game/Catalog.h"
#include "../game/Blueprint.h"
#include "../game/Project.h"

namespace mg {

using Lock = std::lock_guard<std::mutex>;

EngineApi& EngineApi::get() {
    static EngineApi api;
    return api;
}

std::string EngineApi::createProject(const std::string& dir, const std::string& name) {
    Lock l(m_);
    std::string err;
    return editor_.createProject(dir, name, err) ? "" : err;
}

std::string EngineApi::createDemo(const std::string& dir) {
    Lock l(m_);
    std::string err;
    return editor_.createDemo(dir, err) ? "" : err;
}

std::string EngineApi::createTemplate(const std::string& dir, const std::string& kind, const std::string& name) {
    Lock l(m_);
    std::string err;
    return editor_.createTemplate(dir, kind, name, err) ? "" : err;
}

std::string EngineApi::assistantPlan(const std::string& text, const std::string& defaultStyle) {
    Json plan = mg::assistantPlan(text, defaultStyle);
    plan["files"] = assistantFiles(plan);
    return plan.dump();
}

std::string EngineApi::createAssistant(const std::string& dir, const std::string& planJson, const std::string& name) {
    Lock l(m_);
    std::string err;
    Json plan = Json::parse(planJson, &err);
    if (!err.empty() || !plan.isObject()) return "plano inválido: " + err;
    if (!createAssistantProject(dir, plan, name, err)) return err;
    return editor_.openProject(dir, err) ? "" : err;
}

std::string EngineApi::openProject(const std::string& dir) {
    Lock l(m_);
    std::string err;
    return editor_.openProject(dir, err) ? "" : err;
}

std::string EngineApi::saveProject() {
    Lock l(m_);
    std::string err;
    return editor_.save(err) ? "" : err;
}

std::string EngineApi::getProject() {
    Lock l(m_);
    return editor_.project().dump();
}

std::string EngineApi::getProjectLite() {
    Lock l(m_);
    return editor_.projectLiteJson();
}

std::string EngineApi::setProject(const std::string& json) {
    Lock l(m_);
    std::string err;
    return editor_.setProjectJson(json, err) ? "" : err;
}

std::string EngineApi::catalogJson() { return catalog().dump(); }

std::string EngineApi::studio(const std::string& json) {
    Json q = Json::parse(json);
    std::string acao = q.getStr("acao");
    Json r = Json::object();
    std::string err;
    auto fail = [&](const std::string& e) { Json f = Json::object(); f["erro"] = e; return f.dump(); };
    // pasta de trabalho do Estúdio (prévias, arquivos exportados): dada pelo app, senão dentro do projeto
    std::string work = q.getStr("pasta");
    if (acao == "catalogo") return studioCatalog().dump();
    if (acao == "plano") return studioPlan(q.getStr("texto"), q.getStr("modo", "3d"), q.getStr("estilo"), q.getInt("semente", -1)).dump();
    if (acao == "normalizar") return studioNormalize(q.get("ficha")).dump();
    if (acao == "variar") return studioVariant(q.get("ficha")).dump();
    if (acao == "perfil") return studioDeviceProfile(q.getInt("memoriaMB", 3072)).dump();
    if (acao == "provedores") { r["provedores"] = studioProviders(); return r.dump(); }
    if (acao == "estimar") return studioEstimate(q.get("provedor"), q.getStr("operacao")).dump();
    if (acao == "orcamento") return studioCheckBudget(q.get("registro"), q.getNum("custo"), q.getStr("mes"), q.getBool("confirmado")).dump();
    if (acao == "gastar") {
        Json led = q.get("registro");
        studioRecordSpend(led, q.getNum("custo"), q.getStr("oque"), q.getStr("mes"));
        return led.dump();
    }
    if (acao == "cores") {
        Image img;
        if (!loadImage(q.getStr("imagem"), img) || !img.ok()) return fail("não abri a imagem");
        r["cores"] = studioReferenceColors(img, q.getInt("quantas", 4));
        return r.dump();
    }
    if (work.empty()) {
        Lock l(m_);
        if (editor_.dir().empty()) return fail("abra um projeto ou informe \"pasta\"");
        work = joinPath(editor_.dir(), "studio/.tmp");
    }
    makeDirs(work);
    if (acao == "gerar") {   // ficha -> .glb + prévia (não mexe no projeto)
        std::vector<uint8_t> glb;
        Json rep;
        if (!studioBuild(q.get("ficha"), glb, rep, err)) return fail(err);
        std::string base = joinPath(work, q.getStr("arquivo", "previa"));
        FILE* f = std::fopen((base + ".glb").c_str(), "wb");
        if (!f) return fail("não gravou a prévia");
        std::fwrite(glb.data(), 1, glb.size(), f);
        std::fclose(f);
        clearModelCache();
        Image img;
        Json po = Json::object();
        po["largura"] = q.getInt("largura", 320); po["altura"] = q.getInt("altura", 320);
        po["estilo"] = q.get("ficha").getStr("estilo", "lowpoly"); po["giro"] = q.getNum("giro", 30);
        if (studioRenderFrame(base + ".glb", po, img, err)) writePng(base + ".png", img.w, img.h, img.rgba.data());
        r["relatorio"] = rep;
        r["modelo"] = base + ".glb";
        r["imagem"] = base + ".png";
        return r.dump();
    }
    if (acao == "previa") {   // um quadro de um modelo (girar, animação, tempo)
        Image img;
        if (!studioRenderFrame(q.getStr("modelo"), q, img, err)) return fail(err);
        std::string out = q.getStr("saida", joinPath(work, "quadro.png"));
        if (!writePng(out, img.w, img.h, img.rgba.data())) return fail("não gravou " + out);
        r["imagem"] = out;
        return r.dump();
    }
    if (acao == "spritesheet") {
        Image img;
        Json meta;
        if (!studioBakeSheet(q.getStr("modelo"), q, img, meta, err)) return fail(err);
        std::string out = q.getStr("saida", joinPath(work, "spritesheet.png"));
        if (!writePng(out, img.w, img.h, img.rgba.data())) return fail("não gravou " + out);
        meta["imagem"] = out;
        return meta.dump();
    }
    if (acao == "autorig") {
        std::vector<uint8_t> glb;
        Json rep;
        if (!studioAutoRig(q.getStr("modelo"), q, glb, rep, err)) return fail(err);
        std::string out = q.getStr("saida", joinPath(work, "animado.glb"));
        FILE* f = std::fopen(out.c_str(), "wb");
        if (!f) return fail("não gravou " + out);
        std::fwrite(glb.data(), 1, glb.size(), f);
        std::fclose(f);
        clearModelCache();
        rep["modelo"] = out;
        return rep.dump();
    }
    if (acao == "exportar") {   // formato: glb (cópia), gltf (arquivo único), obj (+mtl+png), png (spritesheet)
        std::string fmt = q.getStr("formato", "glb"), src = q.getStr("modelo"), dest = q.getStr("destino", work);
        std::string name = q.getStr("nome", "modelo");
        makeDirs(dest);
        if (fmt == "obj") {
            Json rep;
            if (!studioExportObj(src, dest, name, rep, err)) return fail(err);
            rep["pasta"] = dest;
            return rep.dump();
        }
        std::vector<uint8_t> glb;
        {
            FILE* f = std::fopen(src.c_str(), "rb");
            if (!f) return fail("não abri " + src);
            int c;
            while ((c = std::fgetc(f)) != EOF) glb.push_back((uint8_t)c);
            std::fclose(f);
        }
        std::string out;
        if (fmt == "gltf") {
            std::string txt;
            if (!studioGlbToGltf(glb, txt, err)) return fail(err);
            out = joinPath(dest, name + ".gltf");
            if (!writeTextFile(out, txt)) return fail("não gravou " + out);
        } else if (fmt == "png") {
            Image img;
            Json meta;
            if (!studioBakeSheet(src, q, img, meta, err)) return fail(err);
            out = joinPath(dest, name + ".png");
            if (!writePng(out, img.w, img.h, img.rgba.data())) return fail("não gravou " + out);
            writeTextFile(joinPath(dest, name + ".json"), meta.dump(1));
            r["spritesheet"] = meta;
        } else {
            out = joinPath(dest, name + ".glb");
            FILE* f = std::fopen(out.c_str(), "wb");
            if (!f) return fail("não gravou " + out);
            std::fwrite(glb.data(), 1, glb.size(), f);
            std::fclose(f);
        }
        r["arquivo"] = out;
        return r.dump();
    }
    Lock l(m_);
    if (acao == "historico") { r["versoes"] = studioHistory(editor_.dir()); return r.dump(); }
    if (acao == "importar") {
        if (editor_.dir().empty()) return fail("abra um projeto antes");
        Json p = editor_.project();
        Json res;
        if (!studioImport(p, editor_.dir(), q, res, err)) return fail(err);
        if (!editor_.setProjectJson(p.dump(), err)) return fail(err);   // entra no desfazer
        editor_.save(err);
        return res.dump();
    }
    return fail("ação desconhecida: " + acao);
}

std::string EngineApi::blueprintCatalog() {
    Json r = Json::object();
    r["nodes"] = blueprintNodes();
    r["categories"] = blueprintCategories();
    return r.dump();
}

std::string EngineApi::blueprintCheck(const std::string& bpJson, const std::string& allJson) {
    Lock l(m_);
    Json p = Json::object();
    for (auto* k : {"objectTypes", "scenes", "sounds"}) p[k] = editor_.project().get(k);
    p["blueprints"] = Json::parse(allJson);
    if (!p["blueprints"].isArray()) p["blueprints"] = Json::array();
    return validateBlueprint(p, Json::parse(bpJson)).dump();
}

std::string EngineApi::blueprintRepair(const std::string& bpJson) {
    Lock l(m_);
    Json fixes;
    Json r = Json::object();
    r["blueprint"] = repairBlueprint(editor_.project(), Json::parse(bpJson), fixes);
    r["fixes"] = fixes;
    return r.dump();
}

std::string EngineApi::blueprintExamples() {
    Lock l(m_);
    return mg::blueprintExamples(editor_.project()).dump();
}

std::string EngineApi::command(const std::string& json) {
    Lock l(m_);
    std::string err;
    Json c = Json::parse(json, &err);
    if (!err.empty()) {
        Json r = Json::object();
        r["ok"] = false;
        r["error"] = err;
        return r.dump();
    }
    return editor_.command(c).dump();
}

void EngineApi::touch(int action, int id, float x, float y) {
    Lock l(m_);
    editor_.touch(action, id, x, y);
}

std::string EngineApi::surfaceCreated() {
    Lock l(m_);
    std::string err;
    return gl_.init(err) ? "" : err;
}

void EngineApi::surfaceChanged(int w, int h, float density) {
    Lock l(m_);
    w_ = w > 0 ? w : 1;
    h_ = h > 0 ? h : 1;
    density_ = density;
    editor_.setViewport(w_, h_, density_);
}

void EngineApi::buildFrame(DrawList& out, float dt) {
    if (World* p = editor_.play()) p->update(dt);
    editor_.buildDrawList(out);
}

bool EngineApi::buildFrame3D(DrawList3D& out, float dt) {
    if (!editor_.wants3D()) return false;
    if (World* p = editor_.play()) p->update(dt);
    editor_.buildDrawList3D(out);
    return true;
}

// Fase nova (começo do jogo ou troca): pede as imagens/modelos dela ao AssetLoader e, enquanto não ficam prontos,
// o jogo fica parado e a tela mostra a barra de carregamento (escura nos primeiros instantes, para não piscar).
bool EngineApi::loadingFrame(float dt) {
    AssetLoader& al = AssetLoader::get();
    al.pump(8);   // Web (sem threads): decodifica um pouco a cada quadro
    World* w = editor_.play();
    if (!w) { loading_ = false; loadSerial_ = -1; return false; }
    if (w->sceneSerial != loadSerial_) {
        loadSerial_ = w->sceneSerial;
        std::vector<std::string> images, models;
        w->sceneAssets(images, models);
        al.request(images, models);
        loading_ = al.busy();
        loadingT_ = 0;
    }
    if (!loading_) return false;
    loadingT_ += std::min(dt, 0.1f);
    if (!al.busy() || loadingT_ > 20.f) {   // pronto (ou demorou demais: segue carregando ao usar)
        loading_ = false;
        loadingShown_ = loadingT_;
        hasLast_ = false;                    // o primeiro passo do jogo não conta o tempo carregando
        return false;
    }
    DrawList& out = list_;
    out.clearAll();
    out.post = PostFx();
    out.lighting = Lighting2D();
    out.clear = Color(0.06f, 0.07f, 0.09f, 1);
    if (loadingT_ > 0.3f) {
        float bw = std::min(w_ * 0.6f, 520.f * std::max(1.f, density_ * 0.5f)), bh = std::max(6.f, 6.f * density_);
        float x = (w_ - bw) * 0.5f, y = h_ * 0.62f;
        out.rect(x - 2, y - 2, bw + 4, bh + 4, Color(1, 1, 1, 0.25f));
        out.rect(x, y, bw * std::max(0.02f, al.progress()), bh, Color(1.f, 0.82f, 0.38f, 1));
    }
    gl_.render(out, w_, h_);
    return true;
}

void EngineApi::drawFrame() {
    Lock l(m_);
    auto now = std::chrono::steady_clock::now();
    float dt = hasLast_ ? std::chrono::duration<float>(now - last_).count() : 1.f / 60;
    last_ = now;
    hasLast_ = true;
    if (editor_.takeTexturesDirty()) gl_.releaseTextures();
    if (loadingFrame(dt)) return;
    if (buildFrame3D(list3d_, dt)) {
        gl_.render3D(list3d_, w_, h_);
    } else {
        buildFrame(list_, dt);
        gl_.render(list_, w_, h_);
    }
    float work = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - now).count();
    frameMs_ += (dt * 1000.f - frameMs_) * 0.1f;
    workMs_ += (work - workMs_) * 0.1f;
}

std::string EngineApi::startPlay(const std::string& sceneId) {
    Lock l(m_);
    std::string err;
    hasLast_ = false;
    loadSerial_ = -1;   // pré-carrega a fase inicial
    if (!editor_.startPlay(sceneId, err)) return err;
    editor_.play()->savePath = savePath_;
    return "";
}

void EngineApi::stopPlay() {
    Lock l(m_);
    editor_.stopPlay();
}

void EngineApi::setAxis(float x, float y) {
    Lock l(m_);
    if (World* p = editor_.play()) p->setAxis(x, y);
}

void EngineApi::setInput(const std::string& action, bool down) {
    Lock l(m_);
    if (World* p = editor_.play()) {
        // "p2:jump" = jogador 2 (segundo controle).
        if (action.compare(0, 3, "p2:") == 0) {
            int i = inputFromName(action.substr(3));
            if (i >= 0) p->setInput(100 + i, down);
        } else p->setInput(inputFromName(action), down);
    }
}

std::string EngineApi::pollGame() {
    Lock l(m_);
    Json r = Json::object();
    World* w = editor_.play();
    if (!w) {
        r["playing"] = false;
        return r.dump();
    }
    r["playing"] = true;
    // Carregando a fase em segundo plano: 0..1 (o app mostra "Carregando…"); -1 = pronto.
    r["loading"] = loading_ && loadingT_ > 0.3f ? std::round(AssetLoader::get().progress() * 100) / 100 : -1.0;
    r["scene"] = w->sceneId;
    r["sceneName"] = w->sceneName;
    r["firstPerson"] = w->is3d && w->cam3d.firstPerson;   // a tela mostra a mira e arrastar gira o olhar
    r["music"] = w->music;
    r["musicFade"] = w->musicFade;
    r["audioEffect"] = w->audioEffect;
    Json buses = Json::array();
    for (float b : w->bus) buses.push(std::round(b * 1000) / 1000);
    r["buses"] = buses;
    r["error"] = w->lastError;
    // Shader de tela com erro: mostra para quem está criando o jogo (a cena continua aparecendo sem ele).
    if (w->lastError.empty() && !gl_.shaderError().empty() && !w->post.shaderCode.empty())
        r["error"] = "Shader de tela \"" + w->post.shaderId + "\" com erro: " + gl_.shaderError();
    Json hud = Json::object();
    hud["loading"] = r.get("loading");
    int p = w->playerIndex();
    if (p >= 0) {
        const Instance& in = w->instances[(size_t)p];
        hud["health"] = in.hp;
        hud["maxHealth"] = w->effectiveMaxHp(in);
        // FPS: arma na mão, balas no pente / reserva e recarga (só quando a arma tem pente ou há mais de uma).
        const TypeRT& pt = w->types[(size_t)in.type];
        int k = w->weaponSlot(in, "");
        if (k >= 0) {
            const ShooterP& wp = pt.weapons[(size_t)k];
            int owned = 0;
            for (char o : in.wOwned) owned += o ? 1 : 0;
            if (wp.magazine > 0 || owned > 1) {
                Json wj = Json::object();
                wj["name"] = wp.name;
                wj["mag"] = wp.magazine > 0 ? in.wMag[(size_t)k] : -1;
                wj["magSize"] = wp.magazine;
                wj["reserve"] = in.wReserve[(size_t)k];
                wj["reload"] = in.reloadT > 0 && wp.reloadTime > 0 ? std::round((1 - in.reloadT / wp.reloadTime) * 100) / 100 : -1;
                wj["weapons"] = owned;
                hud["weapon"] = wj;
            }
        }
    } else {
        hud["health"] = 0;
        hud["maxHealth"] = 0;
    }
    // RPG: nível, EXP, MP e atributos.
    hud["rpg"] = w->rpg.enabled;
    if (w->rpg.enabled) {
        RpgStats s = w->rpgStats();
        const RpgClass* c = w->rpgClass();
        hud["level"] = w->state.level;
        hud["exp"] = std::floor(w->state.exp);
        hud["expNext"] = w->expToNext(w->state.level);
        hud["mp"] = std::floor(std::max(0.f, w->state.mp));
        hud["maxMp"] = std::round(s.maxMp);
        hud["atk"] = std::round(s.atk);
        hud["def"] = std::round(s.def);
        hud["crit"] = std::round(s.crit * 1000) / 10;
        hud["className"] = c ? c->name : std::string();
    }
    // Chefe por perto: nome e vida (barra no alto da tela).
    {
        int bi = w->bossIndex();
        if (bi >= 0) {
            const Instance& b = w->instances[(size_t)bi];
            Json bj = Json::object();
            bj["name"] = w->types[(size_t)b.type].name;
            bj["hp"] = std::max(0.f, std::ceil(b.hp));
            bj["max"] = b.maxHp;
            bj["enraged"] = b.enraged;
            hud["boss"] = bj;
        }
    }
    // Poderes nos botões Poder 1..4: recarga (0..1 restante), pronto, bloqueado pelo nível.
    {
        Json sk = Json::array();
        for (int s = 0; s < kSkillSlots; ++s) {
            const SkillDef* d = w->skillInSlot(s);
            Json o = Json::object();
            o["action"] = "skill" + std::to_string(s + 1);
            if (d) {
                auto it = w->skillCd.find(d->id);
                float cd = it == w->skillCd.end() ? 0.f : it->second;
                o["id"] = d->id;
                o["name"] = d->name;
                o["icon"] = d->icon;
                o["level"] = w->skillLevel(*d);
                o["cd"] = d->cooldown > 0 ? std::round(cd / d->cooldown * 100) / 100 : 0;
                o["locked"] = w->skillLocked(*d);
                o["unlock"] = d->unlock;
                o["ready"] = cd <= 0 && !w->skillLocked(*d) && (!w->rpg.enabled || w->state.mp >= d->mp);
            } else {
                o["id"] = "";
                // Modo escolhas: botão sem poder ainda (aparece quando aprender um poder manual).
                if (w->rpg.choices) o["hidden"] = true;
            }
            sk.push(o);
        }
        hud["skills"] = sk;
        // Poderes automáticos aprendidos (ícones com nível e recarga no HUD).
        Json auto_ = Json::array();
        for (auto& d : w->skills) {
            if (!d.autoCast || w->skillLevel(d) <= 0) continue;
            auto it = w->skillCd.find(d.id);
            float cd = it == w->skillCd.end() ? 0.f : it->second;
            Json o = Json::object();
            o["id"] = d.id; o["name"] = d.name; o["icon"] = d.icon; o["level"] = w->skillLevel(d);
            o["color"] = d.color.toHex();
            o["cd"] = d.cooldown > 0 ? std::round(std::min(1.f, cd / d.cooldown) * 100) / 100 : 0;
            auto_.push(o);
        }
        hud["autoSkills"] = auto_;
        if (w->hordeTime > 0 || w->kills > 0) {
            hud["time"] = std::floor(w->hordeTime);
            hud["kills"] = w->kills;
        }
    }
    // Menu de subir de nível (o jogo fica parado até escolher).
    if (w->levelUp.active) {
        Json lu = Json::object();
        lu["level"] = w->state.level;
        lu["pending"] = w->levelUp.pending;
        Json ops = Json::array();
        for (auto& c : w->levelUp.options) {
            Json o = Json::object();
            o["kind"] = c.kind; o["id"] = c.id; o["name"] = c.name; o["desc"] = c.desc; o["icon"] = c.icon;
            o["level"] = c.level; o["new"] = c.isNew; o["color"] = c.color.toHex();
            ops.push(o);
        }
        lu["options"] = ops;
        r["levelUp"] = lu;
    }
    // Números de dano desde a última consulta (posição na tela, fração 0..1).
    {
        Json pops = Json::array();
        float sc = w->camera.scale > 0 ? w->camera.scale : 1;
        View3D v3;
        if (w->is3d)
            v3 = gameView3D(*w, std::max(1, w_), std::max(1, h_));
        for (auto& pp : w->popups) {
            float fx, fy;
            if (w->is3d) {   // 3D: projeta o ponto acima do inimigo na tela
                float sx, sy, d;
                if (!v3.toScreen(World::to3D(pp.x, pp.y, 24), sx, sy, d)) continue;
                fx = sx / std::max(1, w_);
                fy = sy / std::max(1, h_);
                if (fx < -0.1f || fx > 1.1f || fy < -0.1f || fy > 1.1f) continue;
            } else {
                Vec2 sp = w->project(pp.x, pp.y);
                fx = (sp.x - w->camera.x) * sc / std::max(1, w->viewW());
                fy = (sp.y - w->camera.y) * sc / std::max(1, w->viewH());
            }
            Json o = Json::array();
            o.push(std::round(fx * 1000) / 1000);
            o.push(std::round(fy * 1000) / 1000);
            o.push(pp.value);
            o.push(pp.crit ? 1 : 0);
            o.push(pp.onPlayer ? 1 : 0);
            pops.push(o);
        }
        w->popups.clear();
        r["pops"] = pops;
    }
    const Json& proj = w->project();
    Json items = Json::array();
    for (auto& kv : w->state.items) {
        if (kv.second <= 0) continue;
        Json it = Json::object();
        const Json* def = w->itemDef(kv.first);
        it["id"] = kv.first;
        it["name"] = def ? def->getStr("name") : kv.first;
        it["count"] = kv.second;
        bool eq = false;
        for (auto& e : w->state.equipped) if (e.second == kv.first) eq = true;
        it["equipped"] = eq;
        it["usable"] = def && def->getBool("usable", false);
        it["slot"] = def ? def->getStr("slot") : "";
        // Atributos do equipamento para o inventário (ex.: "ATQ +12  DEF +3").
        std::string st;
        if (def) {
            auto add = [&](const char* lab, double v, bool pct) {
                if (v == 0) return;
                char b[48];
                if (pct) std::snprintf(b, sizeof b, "%s%s +%g%%", st.empty() ? "" : "  ", lab, std::round(v * 1000) / 10);
                else std::snprintf(b, sizeof b, "%s%s +%g", st.empty() ? "" : "  ", lab, v);
                st += b;
            };
            add("ATQ", def->getNum("damage") + def->getNum("atk"), false);
            add("DEF", def->getNum("def"), false);
            add("VIDA", def->getNum("maxHp"), false);
            add("MP", def->getNum("mp"), false);
            add("CRIT", def->getNum("crit"), true);
        }
        it["stats"] = st;
        if (def && def->getBool("loot")) {   // item gerado: raridade, cor, nível, preço e comparação com o equipado
            it["loot"] = true;
            it["rarity"] = def->getInt("rarity");
            it["rarityName"] = def->getStr("rarityName");
            it["color"] = def->getStr("color");
            it["level"] = def->getInt("level");
            it["icon"] = def->getStr("icon");
            it["price"] = def->getInt("price");
            auto e = w->state.equipped.find(def->getStr("slot"));
            const Json* cur = e == w->state.equipped.end() ? nullptr : w->itemDef(e->second);
            if (!eq) it["better"] = cur ? World::itemScore(*def) - World::itemScore(*cur) : World::itemScore(*def);
        }
        items.push(it);
    }
    hud["items"] = items;
    Json quests = Json::array();
    for (auto& kv : w->state.quests) {
        if (kv.second == 0) continue;
        Json q = Json::object();
        const Json* def = findById(proj.get("quests"), kv.first);
        q["id"] = kv.first;
        q["name"] = def ? def->getStr("name") : kv.first;
        q["description"] = def ? w->interpolate(def->getStr("description")) : std::string();
        q["done"] = kv.second == 2;
        // Objetivos com contador (ex.: Moedas 3/10).
        Json obs = Json::array();
        if (def)
            for (auto& o : def->get("objectives").items()) {
                Json oj = Json::object();
                double v = w->varValue(o.getStr("var")), tg = o.getNum("target", 1);
                oj["text"] = o.getStr("text");
                oj["value"] = std::min(v, tg);
                oj["target"] = tg;
                oj["done"] = kv.second == 2 || v >= tg;
                obs.push(oj);
            }
        q["objectives"] = obs;
        quests.push(q);
    }
    hud["quests"] = quests;
    Json globals = Json::object();
    for (auto& kv : w->state.globals) globals[kv.first] = kv.second;
    hud["globals"] = globals;
    r["hud"] = hud;
    // Diálogo aberto (o app mostra a caixa de texto e as escolhas).
    if (w->dialogJson()) {
        Json dj = Json::object();
        dj["id"] = w->dialog.id;
        dj["line"] = w->dialog.line;
        dj["speaker"] = w->dialogSpeaker();
        dj["text"] = w->dialogText();
        dj["last"] = w->dialogLastLine();
        Json ch = Json::array();
        for (auto& s : w->dialogChoiceTexts()) ch.push(s);
        dj["choices"] = ch;
        r["dialog"] = dj;
    } else {
        r["dialog"] = Json();
    }
    Json st = Json::object();
    st["fps"] = frameMs_ > 0 ? 1000.0 / frameMs_ : 0;
    st["frameMs"] = frameMs_;
    st["workMs"] = workMs_;          // CPU da engine por quadro (lógica + montagem + envio ao GL)
    st["stepMs"] = w->lastStepMs;
    st["drawCalls"] = gl_.drawCalls();
    st["quads"] = gl_.quads();
    st["instances"] = (int)w->instances.size();
    r["stats"] = st;
    r["ended"] = w->ended;
    r["paused"] = w->paused;
    // Telas de interface abertas: textos já com as variáveis e o valor das barras.
    Json screens = Json::array();
    for (auto& id : w->openScreens) {
        const Json* sc = findById(w->project().get("uiScreens"), id);
        if (!sc) continue;
        Json o = Json::object();
        o["id"] = id;
        Json texts = Json::array(), bars = Json::array();
        for (auto& wd : sc->get("widgets").items()) {
            texts.push(w->uiText(wd.getStr("text")));
            bars.push(wd.getStr("kind") == "bar" ? std::round(w->uiBar(wd) * 1000) / 1000 : 0.0);
        }
        o["texts"] = texts;
        o["bars"] = bars;
        screens.push(o);
    }
    r["screens"] = screens;
    if (!w->pendingVideo.empty()) {
        Json v = Json::object();
        v["file"] = w->pendingVideo;
        v["skippable"] = w->pendingVideoSkip;
        r["video"] = v;
        w->pendingVideo.clear();
    }
    r["cutscene"] = w->cutscene.active;
    r["cutsceneSkippable"] = w->cutscene.active && w->cutscene.skippable;
    r["fade"] = w->fade;
    {
        char hex[8];
        std::snprintf(hex, sizeof hex, "#%02x%02x%02x", (int)(w->fadeColor.r * 255), (int)(w->fadeColor.g * 255), (int)(w->fadeColor.b * 255));
        r["fadeColor"] = std::string(hex);
    }
    r["endedText"] = w->tr(w->endedText);
    {   // Minimapa: posição das marcas em células (a grade vem do comando "minimap").
        Json mm = Json::object();
        mm["scene"] = w->sceneId;
        mm["cols"] = w->cols;
        mm["rows"] = w->rows;
        mm["rev"] = w->exploredRev;
        Json marks = Json::array();
        for (auto& in : w->instances) {
            if (in.dead || in.type < 0) continue;
            int k = w->types[(size_t)in.type].mapMark;
            if (k == 0 || marks.size() > 400) continue;
            Json m = Json::array();
            m.push(std::round(in.x / w->tileSize * 10) / 10);
            m.push(std::round((in.y - w->types[(size_t)in.type].h * 0.5f) / w->tileSize * 10) / 10);
            m.push(k);
            marks.push(m);
        }
        mm["marks"] = marks;
        r["minimap"] = mm;
    }
    {   // Transição entre fases (o app desenha por cima do jogo).
        Json tj = Json::object();
        tj["type"] = w->transitioning() ? w->transition.type : std::string("none");
        tj["amount"] = w->transition.amount;
        tj["cx"] = w->transition.cx;
        tj["cy"] = w->transition.cy;
        char hex[8];
        const Color& c = w->transition.color;
        std::snprintf(hex, sizeof hex, "#%02x%02x%02x", (int)(c.r * 255), (int)(c.g * 255), (int)(c.b * 255));
        tj["color"] = std::string(hex);
        tj["closing"] = w->transition.phase == 1;
        r["transition"] = tj;
    }
    Json msgs = Json::array();
    for (auto& m : w->messages) msgs.push(w->tr(m.text));
    r["messages"] = msgs;
    Json snd = Json::array();
    for (auto& s : w->soundQueue) {
        Json o = Json::object();
        o["file"] = s.path;
        o["vol"] = std::round(s.vol * 100) / 100;
        o["pan"] = std::round(s.pan * 100) / 100;
        snd.push(o);
    }
    w->soundQueue.clear();
    Json loops = Json::array();
    for (auto& lc : w->ambientLoops()) {
        Json o = Json::object();
        o["id"] = lc.uid;
        o["file"] = lc.path;
        o["vol"] = std::round(lc.vol * 100) / 100;
        o["pan"] = std::round(lc.pan * 100) / 100;
        loops.push(o);
    }
    r["loops"] = loops;
    r["sounds"] = snd;
    Json vib = Json::array();
    for (int ms : w->vibrateQueue) vib.push(ms);
    w->vibrateQueue.clear();
    r["vibrate"] = vib;
    return r.dump();
}

std::string EngineApi::gameCommand(const std::string& json) {
    Lock l(m_);
    std::string err;
    Json c = Json::parse(json, &err);
    Json r = Json::object();
    r["ok"] = err.empty();
    if (!err.empty()) return r.dump();
    const std::string cmd = c.getStr("cmd");
    if (cmd == "graphics") {
        // Qualidade gráfica: vale para o jogo e para a vista 3D do editor; o renderer aplica no próximo quadro.
        setGraphicsQuality(c.getInt("quality", 2));
        gl_.setQuality(graphicsQuality());
        r["quality"] = graphicsQuality();
        return r.dump();
    }
    if (cmd == "setSavePath") {
        savePath_ = c.getStr("path");
        if (World* w = editor_.play()) w->savePath = savePath_;
        return r.dump();
    }
    World* w = editor_.play();
    if (!w) { r["ok"] = false; return r.dump(); }
    if (cmd == "look") {   // primeira pessoa: arrastar na tela gira o olhar (dx/dy = fração da tela)
        w->lookBy((float)c.getNum("dx", 0), (float)c.getNum("dy", 0));
        r["yaw"] = w->cam3d.yaw;
        r["look"] = w->cam3d.look;
    }
    else if (cmd == "pause") w->paused = c.getBool("on", true);
    else if (cmd == "setText") w->textVars[c.getStr("name", "nome")] = c.getStr("value").substr(0, 200);
    else if (cmd == "language") w->language = c.getStr("language");
    else if (cmd == "uiAction") r["ok"] = w->runUiButton(c.getStr("screen"), c.getInt("widget", -1));
    else if (cmd == "debugStep") { if (w->paused) w->step(1.f / 60); }   // pausado: avança um quadro
    else if (cmd == "debugSpeed") w->debugSpeed = clampf((float)c.getNum("speed", 1), 0.05f, 4.f);
    else if (cmd == "debugBoxes") w->debugBoxes = c.getBool("on", true);
    else if (cmd == "debug") {
        // Depurador: o que o jogo está "pensando" agora.
        Json vars = Json::object();
        for (auto& kv : w->state.globals) vars[kv.first] = kv.second;
        Json items = Json::object();
        for (auto& kv : w->state.items) items[kv.first] = kv.second;
        Json quests = Json::object();
        for (auto& kv : w->state.quests) quests[kv.first] = kv.second;
        Json log = Json::array();
        for (auto& l : w->ruleLog) log.push(l);
        r["vars"] = vars; r["items"] = items; r["quests"] = quests; r["log"] = log;
        r["time"] = w->time;
        r["objects"] = (int)w->instances.size();
        r["paused"] = w->paused;
        r["speed"] = w->debugSpeed;
        r["boxes"] = w->debugBoxes;
        int pi = w->playerIndex();
        if (pi >= 0) {
            const Instance& p = w->instances[(size_t)pi];
            Json pj = Json::object();
            float ts = (float)w->tileSize;
            pj["x"] = std::round(p.x / ts * 10) / 10; pj["y"] = std::round(p.y / ts * 10) / 10;
            pj["vx"] = std::round(p.vx); pj["vy"] = std::round(p.vy);
            pj["hp"] = p.hp; pj["onGround"] = p.onGround;
            pj["state"] = animStateName(p.state);
            Json iv = Json::object();
            for (auto& kv : p.vars) iv[kv.first] = kv.second;
            pj["vars"] = iv;
            r["player"] = pj;
        }
        // Medidor de desempenho: quanto cada parte do jogo leva por passo (ms, média).
        static const char* profNames[World::kProfParts] = {"Regras e scripts", "Movimento e IA", "Física", "Colisões e mortes",
                                                           "Partículas e câmera"};
        Json prof = Json::array();
        for (int k = 0; k < World::kProfParts; ++k) {
            Json e = Json::object();
            e["name"] = profNames[k];
            e["ms"] = std::round(w->prof[k] * 100) / 100;
            prof.push(e);
        }
        r["prof"] = prof;
        r["stepMs"] = std::round(w->lastStepMs * 100) / 100;
        r["particles"] = (int)w->particles.size();
        return r.dump();
    }
    else if (cmd == "inspectList") {
        // Objetos mais perto do jogador (ou do centro da câmera), para tocar e inspecionar.
        float cx = w->camera.x + w->viewHeight * 0.8f, cy = w->camera.y + w->viewHeight * 0.5f;
        int pi = w->playerIndex();
        if (pi >= 0) { cx = w->instances[(size_t)pi].x; cy = w->instances[(size_t)pi].y; }
        std::vector<std::pair<float, int>> near;
        for (size_t i = 0; i < w->instances.size(); ++i) {
            const Instance& in = w->instances[i];
            if (in.dead) continue;
            near.push_back({(in.x - cx) * (in.x - cx) + (in.y - cy) * (in.y - cy), (int)i});
        }
        std::sort(near.begin(), near.end());
        Json list = Json::array();
        float ts = (float)w->tileSize;
        for (size_t k = 0; k < near.size() && k < 40; ++k) {
            const Instance& in = w->instances[(size_t)near[k].second];
            Json o = Json::object();
            o["uid"] = in.uid;
            o["name"] = w->types[(size_t)in.type].name;
            o["dist"] = std::round(std::sqrt(near[k].first) / ts * 10) / 10;
            o["hp"] = in.hp;
            list.push(o);
        }
        r["objects"] = list;
        return r.dump();
    }
    else if (cmd == "inspect" || cmd == "setObject") {
        int uid = c.getInt("uid", 0);
        Instance* in = nullptr;
        for (auto& o : w->instances) if (o.uid == uid && !o.dead) in = &o;
        if (!in) { r["ok"] = false; return r.dump(); }
        float ts = (float)w->tileSize;
        if (cmd == "setObject") {
            // Mexer num objeto com o jogo rodando (só nesta partida; o projeto não muda).
            std::string f = c.getStr("field");
            float v = (float)c.getNum("value", 0);
            if (f == "x") in->x = v * ts;
            else if (f == "y") in->y = v * ts;
            else if (f == "z") in->z = v * ts;
            else if (f == "vx") in->vx = v * ts;
            else if (f == "vy") in->vy = v * ts;
            else if (f == "hp") in->hp = v;
            else if (f == "rot") in->rot = v;
            else if (f == "alpha") in->alpha = clampf(v, 0.f, 1.f);
            else if (f == "scale") in->look = std::max(0.05f, v);
            else if (f == "remove") in->dead = true;
            else if (f.compare(0, 4, "var:") == 0) in->vars[f.substr(4)] = v;
            else { r["ok"] = false; return r.dump(); }
            r["ok"] = true;
        }
        const TypeRT& t = w->types[(size_t)in->type];
        Json o = Json::object();
        o["uid"] = in->uid;
        o["name"] = t.name;
        auto R = [](float v) { return std::round(v * 100) / 100; };
        o["x"] = R(in->x / ts); o["y"] = R(in->y / ts); o["z"] = R(in->z / ts);
        o["vx"] = R(in->vx / ts); o["vy"] = R(in->vy / ts);
        o["hp"] = in->hp; o["rot"] = R(in->rot); o["alpha"] = R(in->alpha); o["scale"] = R(in->look);
        o["state"] = animStateName(in->state);
        o["onGround"] = in->onGround;
        o["parent"] = in->parentUid;
        Json groups = Json::array();
        for (auto& g : t.groups) groups.push(g);
        o["groups"] = groups;
        Json iv = Json::object();
        for (auto& kv : in->vars) iv[kv.first] = kv.second;
        o["vars"] = iv;
        r["object"] = o;
        return r.dump();
    }
    else if (cmd == "skipCutscene") w->skipCutscene();
    else if (cmd == "useItem") r["ok"] = w->useItem(c.getStr("item"));
    else if (cmd == "equip") r["ok"] = w->equipItem(c.getStr("item"), c.getBool("on", true));
    else if (cmd == "dialog") w->dialogAdvance(c.getInt("choice", -1));
    else if (cmd == "levelUp") r["ok"] = w->chooseLevelUp(c.getInt("choice", 0));
    else if (cmd == "sell") r["ok"] = w->sellItem(c.getStr("item"));
    else if (cmd == "load") r["ok"] = w->loadGame();
    else if (cmd == "save") r["ok"] = w->saveGame();
    else if (cmd == "hasSave") r["ok"] = w->hasSave();
    else if (cmd == "restart") w->newGame();
    else if (cmd == "minimap") {
        r["cols"] = w->cols;
        r["rows"] = w->rows;
        r["scene"] = w->sceneId;
        r["rev"] = w->exploredRev;
        r["grid"] = w->minimapGrid(c.getBool("explored", false));
    }
    else r["ok"] = false;
    return r.dump();
}

std::string EngineApi::imageInfo(const std::string& path) {
    int w = 0, h = 0, n = 0;
    Json r = Json::object();
    r["ok"] = stbi_info(path.c_str(), &w, &h, &n) != 0;
    r["w"] = w;
    r["h"] = h;
    return r.dump();
}

} // namespace mg
