#include "Pack.h"

#include <dirent.h>

#include <cstdio>
#include <map>
#include <set>

#include "Project.h"

namespace mg {

namespace {

// Listas que viajam no pacote (as fases e caminhos ficam: são do mapa de cada projeto).
const char* kResLists[] = {"objectTypes", "sheets", "animations", "sounds", "models", "skills", "items", "quests", "dialogs",
                           "cutscenes", "prefabs", "shaders", "fonts", "uiScreens", "videos", "timelines", "skeletons"};

void collectStrings(const Json& j, std::vector<std::string>& out) {
    if (j.isString()) out.push_back(j.str());
    else if (j.isArray()) for (const Json& e : j.items()) collectStrings(e, out);
    else if (j.isObject()) for (const auto& m : j.members()) collectStrings(m.second, out);
}

void remapStrings(Json& j, const std::map<std::string, std::string>& remap) {
    if (j.isString()) {
        auto it = remap.find(j.str());
        if (it != remap.end()) j = Json(it->second);
    } else if (j.isArray()) {
        for (Json& e : j.items()) remapStrings(e, remap);
    } else if (j.isObject()) {
        for (auto& m : j.members()) remapStrings(m.second, remap);
    }
}

bool readBin(const std::string& path, std::string& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    out.clear();
    char buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    std::fclose(f);
    return true;
}

bool writeBin(const std::string& path, const std::string& data) {
    size_t slash = path.find_last_of('/');
    if (slash != std::string::npos) makeDirs(path.substr(0, slash));
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
    return std::fclose(f) == 0 && ok;
}

bool fileExists(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fclose(f);
    return true;
}

// Arquivos que acompanham um modelo (mesmo nome, outra extensão: .mtl do .obj, .bin do .gltf).
std::vector<std::string> companions(const std::string& dir, const std::string& rel) {
    std::vector<std::string> out{rel};
    size_t slash = rel.find_last_of('/');
    std::string sub = slash == std::string::npos ? "" : rel.substr(0, slash + 1);
    std::string base = rel.substr(sub.size());
    size_t dot = base.find_last_of('.');
    std::string stem = dot == std::string::npos ? base : base.substr(0, dot);
    if (stem.empty()) return out;
    if (DIR* d = opendir(joinPath(dir, sub).c_str())) {
        while (dirent* e = readdir(d)) {
            std::string n = e->d_name;
            if (n == base || n.size() <= stem.size() || n.compare(0, stem.size() + 1, stem + ".") != 0) continue;
            out.push_back(sub + n);
        }
        closedir(d);
    }
    return out;
}

bool safeRel(const std::string& rel) {
    return !rel.empty() && rel[0] != '/' && rel.find("..") == std::string::npos;
}

} // namespace

Json exportPack(const Json& project, const std::string& projectDir, const std::vector<std::string>& typeIds,
                const std::string& name, const std::string& outDir) {
    Json r = Json::object();
    // id -> (lista, índice)
    std::map<std::string, std::pair<std::string, size_t>> where;
    for (const char* l : kResLists) {
        const Json& list = project.get(l);
        for (size_t i = 0; i < list.size(); ++i) {
            std::string id = list[i].getStr("id");
            if (!id.empty()) where[id] = {l, i};
        }
    }
    std::set<std::string> inc;
    std::vector<std::string> work;
    for (const std::string& t : typeIds) {
        auto it = where.find(t);
        if (it == where.end() || it->second.first != "objectTypes") {
            r["ok"] = false;
            r["error"] = "Tipo de objeto não encontrado: " + t;
            return r;
        }
        if (inc.insert(t).second) work.push_back(t);
    }
    if (inc.empty()) { r["ok"] = false; r["error"] = "Escolha pelo menos um tipo de objeto."; return r; }
    const Json& events = project.get("events");
    std::vector<bool> evInc(events.size(), false);
    bool usesScripts = false;
    for (bool grew = true; grew;) {
        grew = false;
        // Fecha as dependências dos itens já incluídos.
        while (!work.empty()) {
            std::string id = work.back();
            work.pop_back();
            auto w = where.find(id);
            if (w == where.end()) continue;
            std::vector<std::string> strs;
            collectStrings(project.get(w->second.first)[(int)w->second.second], strs);
            for (const std::string& s : strs)
                if (s != id && where.count(s) && inc.insert(s).second) work.push_back(s);
        }
        // Regras que falam de algum tipo incluído (e as dependências delas).
        for (size_t e = 0; e < events.size(); ++e) {
            if (evInc[e]) continue;
            std::vector<std::string> strs;
            collectStrings(events[(int)e], strs);
            bool hit = false;
            for (const std::string& s : strs) {
                auto w = where.find(s);
                if (w != where.end() && w->second.first == "objectTypes" && inc.count(s)) hit = true;
            }
            if (!hit) continue;
            evInc[e] = grew = true;
            for (const std::string& s : strs)
                if (where.count(s) && inc.insert(s).second) work.push_back(s);
            std::string dump = events[(int)e].dump();
            if (dump.find("\"runScript\"") != std::string::npos || dump.find("\"scriptCheck\"") != std::string::npos)
                usesScripts = true;
        }
    }
    Json pack = Json::object();
    pack["format"] = 1;
    pack["name"] = name.empty() ? std::string("Pacote") : name;
    pack["tileSize"] = project.get("scenes").size() > 0 ? project.get("scenes")[0].getInt("tileSize", 32) : 32;
    Json lists = Json::object();
    std::vector<std::string> files;
    int count = 0;
    for (const char* l : kResLists) {
        const Json& list = project.get(l);
        Json out = Json::array();
        for (size_t i = 0; i < list.size(); ++i) {
            if (!inc.count(list[i].getStr("id"))) continue;
            out.push(list[i]);
            ++count;
            std::string f = list[i].getStr("file");
            if (safeRel(f)) for (const std::string& c : companions(projectDir, f)) files.push_back(c);
        }
        if (out.size() > 0) lists[l] = out;
    }
    Json evs = Json::array();
    for (size_t e = 0; e < events.size(); ++e) {
        if (!evInc[e]) continue;
        Json ev = events[(int)e];
        ev["scene"] = "";   // no outro projeto, vale em todas as fases
        evs.push(ev);
    }
    if (evs.size() > 0) lists["events"] = evs;
    if (usesScripts && project.get("scripts").size() > 0) lists["scripts"] = project.get("scripts");
    pack["lists"] = lists;
    // Arquivos: copiados para a pasta do pacote nos mesmos caminhos.
    makeDirs(outDir);
    Json fl = Json::array();
    std::set<std::string> seen;
    for (const std::string& f : files) {
        if (!seen.insert(f).second) continue;
        std::string data;
        if (!readBin(joinPath(projectDir, f), data)) continue;   // arquivo sumiu: o pacote vai sem ele
        if (!writeBin(joinPath(outDir, f), data)) { r["ok"] = false; r["error"] = "Não deu para gravar " + f; return r; }
        fl.push(f);
    }
    pack["files"] = fl;
    if (!writeTextFile(joinPath(outDir, "pack.json"), pack.dump(1))) {
        r["ok"] = false;
        r["error"] = "Não deu para gravar o pacote.";
        return r;
    }
    r["ok"] = true;
    r["types"] = lists.get("objectTypes").size() > 0 ? (int)lists.get("objectTypes").size() : 0;
    r["rules"] = (int)evs.size();
    r["files"] = (int)fl.size();
    r["items"] = count;
    return r;
}

Json importPack(Json& project, const std::string& projectDir, const std::string& packDir) {
    Json r = Json::object();
    std::string text, perr;
    if (!readTextFile(joinPath(packDir, "pack.json"), text)) { r["ok"] = false; r["error"] = "Pacote sem pack.json."; return r; }
    Json pack = Json::parse(text, &perr);
    if (!pack.isObject() || !pack.get("lists").isObject()) { r["ok"] = false; r["error"] = "Pacote inválido. " + perr; return r; }
    Json lists = pack.get("lists");
    std::map<std::string, std::string> remap;
    std::set<std::string> skip;   // já existe igualzinho no projeto: reaproveita
    // 1) Ids: repetido com conteúdo igual = reaproveita; diferente = id novo.
    for (const auto& m : lists.members()) {
        if (m.first == "events" || m.first == "scripts") continue;
        Json& target = project[m.first];
        for (const Json& it : m.second.items()) {
            std::string id = it.getStr("id");
            if (id.empty()) continue;
            const Json* have = findById(target, id);
            if (!have) continue;
            if (*have == it) { skip.insert(id); continue; }
            size_t us = id.find('_');
            remap[id] = makeId(project, us == std::string::npos ? id : id.substr(0, us));
        }
    }
    // 2) Arquivos: mesmo caminho com conteúdo diferente ganha outro nome.
    int files = 0, renamed = 0;
    std::map<std::string, std::string> fileRemap;
    for (const Json& f : pack.get("files").items()) {
        std::string rel = f.str("");
        if (!safeRel(rel)) continue;
        std::string data, old;
        if (!readBin(joinPath(packDir, rel), data)) continue;
        std::string dst = rel;
        for (int n = 2; fileExists(joinPath(projectDir, dst)) && n < 1000; ++n) {
            if (readBin(joinPath(projectDir, dst), old) && old == data) break;   // o mesmo arquivo já está lá
            size_t dot = rel.find_last_of('.'), slash = rel.find_last_of('/');
            if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) dot = rel.size();
            dst = rel.substr(0, dot) + "_" + std::to_string(n) + rel.substr(dot);
        }
        if (!writeBin(joinPath(projectDir, dst), data)) { r["ok"] = false; r["error"] = "Não deu para copiar " + rel; return r; }
        ++files;
        if (dst != rel) { fileRemap[rel] = dst; ++renamed; }
    }
    // 3) Junta tudo, já com os ids e arquivos novos.
    int types = 0, rules = 0;
    for (auto& m : lists.members()) {
        Json& target = project[m.first];
        if (!target.isArray()) target = Json::array();
        for (Json it : m.second.items()) {
            if (skip.count(it.getStr("id"))) continue;
            remapStrings(it, remap);
            if (it.has("file")) remapStrings(it["file"], fileRemap);
            if (m.first == "scripts") {
                // Scripts com o mesmo nome e código já existentes não são duplicados.
                bool dup = false;
                for (const Json& s : target.items()) dup = dup || (s.getStr("code") == it.getStr("code"));
                if (dup) continue;
                if (findById(target, it.getStr("id"))) it["id"] = makeId(project, "script");
            }
            if (m.first == "events") {
                it["id"] = makeId(project, "ev");
                ++rules;
            }
            if (m.first == "objectTypes") {
                std::string nm = it.getStr("name");
                for (int n = 2; n < 100; ++n) {
                    bool clash = false;
                    for (const Json& t : target.items()) clash = clash || t.getStr("name") == nm;
                    if (!clash) break;
                    nm = it.getStr("name") + " (" + std::to_string(n) + ")";
                }
                it["name"] = nm;
                ++types;
            }
            target.push(it);
        }
    }
    normalizeProject(project);
    r["ok"] = true;
    r["types"] = types;
    r["rules"] = rules;
    r["files"] = files;
    r["renamed"] = (int)remap.size() + renamed;
    r["name"] = pack.getStr("name");
    return r;
}

} // namespace mg
