// AssetStudio.cpp - ficha a partir do texto, gerador procedural de modelos com esqueleto, biblioteca de
// animações por nome de osso e escrita de .glb/.gltf. Ver AssetStudio.h.
#include "AssetStudio.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>

#include "StudioInternal.h"
#include "stb_image_write.h"

namespace mg {
using namespace studio;

namespace {

const float kPi = 3.14159265358979f;

// ------------------------------------------------------------------ texto

std::string fold(const std::string& s) {   // minúsculas e sem acentos (UTF-8 do português)
    static const char* from[] = {"á", "à", "â", "ã", "ä", "é", "è", "ê", "í", "ì", "î", "ó", "ò", "ô", "õ", "ö", "ú", "ù", "û", "ü", "ç",
                                 "Á", "À", "Â", "Ã", "É", "Ê", "Í", "Ó", "Ô", "Õ", "Ú", "Ç"};
    static const char to[] = "aaaaaeeeiiiooooouuuucaaaaeeiooouc";
    std::string out;
    for (size_t i = 0; i < s.size();) {
        bool done = false;
        if ((unsigned char)s[i] >= 0x80)
            for (size_t k = 0; k < sizeof(from) / sizeof(from[0]); ++k) {
                size_t L = std::strlen(from[k]);
                if (s.compare(i, L, from[k]) == 0) { out += to[k]; i += L; done = true; break; }
            }
        if (done) continue;
        unsigned char c = (unsigned char)s[i++];
        out += c < 0x80 ? (char)std::tolower(c) : (char)c;
    }
    return out;
}

std::vector<std::string> tokens(const std::string& folded) {
    std::vector<std::string> t;
    std::string cur;
    for (char c : folded) {
        if (std::isalnum((unsigned char)c) || c == '-') cur += c;
        else { if (!cur.empty()) t.push_back(cur); cur.clear(); }
    }
    if (!cur.empty()) t.push_back(cur);
    return t;
}

// Posição (em tokens) da primeira ocorrência de alguma das palavras ("a|b|c d"), -1 se não houver.
int findWord(const std::vector<std::string>& tk, const std::string& folded, const char* words) {
    int best = -1;
    std::string w;
    auto check = [&](const std::string& word) {
        if (word.empty()) return;
        if (word.find(' ') != std::string::npos) {
            size_t at = folded.find(word);
            if (at != std::string::npos) {
                int pos = 0;
                for (size_t i = 0; i < at; ++i) if (folded[i] == ' ') ++pos;
                if (best < 0 || pos < best) best = pos;
            }
            return;
        }
        for (size_t i = 0; i < tk.size(); ++i) {
            const std::string& t = tk[i];
            bool hit = t == word || t == word + "s" || t == word + "es" ||
                       (word.size() >= 5 && t.compare(0, word.size(), word) == 0);
            if (hit) { if (best < 0 || (int)i < best) best = (int)i; break; }
        }
    };
    for (const char* p = words;; ++p) {
        if (*p == '|' || *p == 0) { check(w); w.clear(); if (!*p) break; }
        else w += *p;
    }
    return best;
}

uint32_t hashStr(const std::string& s) {
    uint32_t h = 2166136261u;
    for (unsigned char c : s) { h ^= c; h *= 16777619u; }
    return h;
}

struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 1u) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float f() { return (next() & 0xFFFFFF) / float(0x1000000); }
    float range(float a, float b) { return a + (b - a) * f(); }
};

Color hex(const std::string& s, Color def) { return Color::fromHex(s.c_str(), def); }
Color mul(Color c, float k) { return Color(std::min(1.f, c.r * k), std::min(1.f, c.g * k), std::min(1.f, c.b * k), c.a); }

// ------------------------------------------------------------------ dicionário

struct KindDef {
    const char* id; const char* family; const char* name; const char* words; const char* role;
    const char* c1; const char* c2; const char* skin; const char* acc; float height;
};

const KindDef kKinds[] = {
    // humanoides
    {"cavaleiro", "humanoide", "Cavaleiro", "cavaleiro|paladino|soldado|guarda|templario", "jogador", "#9aa3ad", "#5b3d26", "#f0c39a", "espada,escudo,capacete", 1},
    {"guerreiro", "humanoide", "Guerreiro", "guerreiro|guerreira|barbaro|lutador|lutadora|viking|gladiador", "jogador", "#8a5a32", "#3f2d20", "#e8b48a", "machado", 1.05f},
    {"mago", "humanoide", "Mago", "mago|maga|feiticeiro|feiticeira|bruxo|bruxa|necromante|xama", "jogador", "#5a3fa8", "#2c2350", "#f0c39a", "cajado,chapeu", 1},
    {"arqueiro", "humanoide", "Arqueiro", "arqueiro|arqueira|cacador|cacadora|elfo|elfa|patrulheiro", "jogador", "#3f7a3a", "#5a4026", "#f0c39a", "arco", 1},
    {"ninja", "humanoide", "Ninja", "ninja|assassino|assassina|ladrao|ladra|samurai", "jogador", "#22252e", "#8a1f1f", "#e8b48a", "adaga", 1},
    {"zumbi", "humanoide", "Zumbi", "zumbi|morto vivo|morto-vivo|morta-viva|carnical", "inimigo", "#5a6b4a", "#3d3a33", "#8fb07a", "", 1},
    {"esqueleto", "humanoide", "Esqueleto", "esqueleto|caveira|ossada", "inimigo", "#e8e2cf", "#e8e2cf", "#e8e2cf", "espada", 1},
    {"orc", "humanoide", "Orc", "orc|orque|ogro|troll", "inimigo", "#6b4a2b", "#3a2a1c", "#6e9a4a", "machado", 1.15f},
    {"goblin", "humanoide", "Goblin", "goblin|duende|gnomo|kobold", "inimigo", "#7a5a32", "#4a3424", "#7fb04a", "adaga", 0.7f},
    {"robo", "humanoide", "Robô", "robo|androide|ciborgue|mecha|automato", "inimigo", "#8c99a8", "#39414d", "#8c99a8", "", 1},
    {"demonio", "humanoide", "Demônio", "demonio|diabo|capeta|diabrete|diabinho", "inimigo", "#3a1e1e", "#1e1010", "#c23a2a", "chifres,cauda", 1.1f},
    {"npc", "humanoide", "Aldeão", "npc|aldeao|aldea|campones|camponesa|vendedor|vendedora|comerciante|ferreiro|rei|rainha|princesa|principe|fazendeiro|fazendeira|velho|velha|crianca", "npc", "#b07a3a", "#5a4026", "#f0c39a", "", 1},
    {"humano", "humanoide", "Personagem", "humano|humana|humanoide|pessoa|homem|mulher|heroi|heroina|personagem|aventureiro|aventureira|menino|menina|garoto|garota", "jogador", "#3a6fc4", "#2b2f45", "#f0c39a", "", 1},
    // quadrúpedes
    {"lobo", "quadrupede", "Lobo", "lobo|loba|lobisomem|coiote", "inimigo", "#7d7f86", "#d8d4cc", "", "", 1},
    {"cachorro", "quadrupede", "Cachorro", "cachorro|cachorra|cao|cadela|cachorrinho|filhote de cachorro", "npc", "#b07a3a", "#f0e0c8", "", "", 1},
    {"gato", "quadrupede", "Gato", "gato|gata|gatinho|felino", "npc", "#e08a3a", "#f5e6d0", "", "", 1},
    {"tigre", "quadrupede", "Tigre", "tigre|leao|leoa|onca|pantera|leopardo", "inimigo", "#e0902a", "#f5e6d0", "", "", 1.6f},
    {"cavalo", "quadrupede", "Cavalo", "cavalo|egua|unicornio|ponei|burro|jumento", "npc", "#8a5a32", "#2a1f17", "", "", 1},
    {"urso", "quadrupede", "Urso", "urso|ursa|panda", "inimigo", "#6b4a2b", "#3a2a1c", "", "", 1},
    {"javali", "quadrupede", "Javali", "javali|porco|leitao|porca", "inimigo", "#6e5040", "#2a1f17", "", "", 1},
    {"raposa", "quadrupede", "Raposa", "raposa|chacal", "npc", "#d8682a", "#f5efe6", "", "", 1},
    {"vaca", "quadrupede", "Vaca", "vaca|boi|touro|bufalo", "npc", "#f2f0ea", "#2a2522", "", "chifres", 1},
    {"rato", "quadrupede", "Rato", "rato|ratazana|camundongo", "inimigo", "#8a8178", "#e8b0b0", "", "", 1},
    {"dragao", "quadrupede", "Dragão", "dragao|dragoa|serpe|wyvern|dinossauro|lagarto", "inimigo", "#2f7a46", "#d9c27a", "", "asas,chifres", 1.4f},
    // outros corpos
    {"aranha", "aranha", "Aranha", "aranha|tarantula|carrapato|escorpiao", "inimigo", "#2b2730", "#8a1f1f", "", "", 1},
    {"slime", "gosma", "Slime", "slime|gosma|geleia|blob|meleca|lodo", "inimigo", "#4ac25a", "#2a7a36", "", "", 1},
    {"morcego", "voador", "Morcego", "morcego|vampiro", "inimigo", "#3a3040", "#6a4a5a", "", "", 1},
    {"passaro", "voador", "Pássaro", "passaro|ave|corvo|aguia|coruja|papagaio|gaviao|pombo|galinha", "npc", "#3a6fc4", "#e8c33a", "", "", 1},
    // armas e armaduras
    {"espada", "item", "Espada", "espada|sabre|katana|montante", "item", "#c0c6cc", "#6b4a2b", "", "", 1},
    {"machado", "item", "Machado", "machado|machadinha|alabarda", "item", "#a8aeb5", "#6b4a2b", "", "", 1},
    {"lanca", "item", "Lança", "lanca|tridente|arpao|pique", "item", "#a8aeb5", "#7a5a32", "", "", 1},
    {"cajado", "item", "Cajado", "cajado|varinha|bastao magico|cetro", "item", "#7a5a32", "#7d3cc8", "", "", 1},
    {"martelo", "item", "Martelo", "martelo|marreta|maca|clava", "item", "#8a8f96", "#6b4a2b", "", "", 1},
    {"adaga", "item", "Adaga", "adaga|faca|punhal", "item", "#c0c6cc", "#3a2a1c", "", "", 1},
    {"arco", "item", "Arco", "arco|besta", "item", "#7a5a32", "#e8e2cf", "", "", 1},
    {"escudo", "item", "Escudo", "escudo|broquel", "item", "#9aa3ad", "#7a5a32", "", "", 1},
    {"capacete", "item", "Capacete", "capacete|elmo", "item", "#9aa3ad", "#8a1f1f", "", "", 1},
    {"armadura", "item", "Armadura", "armadura|peitoral|couraca|cota de malha", "item", "#9aa3ad", "#5b3d26", "", "", 1},
    // cenário e objetos
    {"pinheiro", "arvore", "Pinheiro", "pinheiro|abeto|conifera", "cenario", "#2f6b3a", "#6b4a2b", "", "", 1},
    {"arvore", "arvore", "Árvore", "arvore|carvalho|macieira|palmeira|floresta", "cenario", "#3f8f45", "#6b4a2b", "", "", 1},
    {"arbusto", "estatico", "Arbusto", "arbusto|moita|planta|folhagem", "cenario", "#3f8f45", "#2f6b3a", "", "", 1},
    {"pedra", "estatico", "Pedra", "pedra|rocha|pedregulho|rochedo", "cenario", "#8a8f96", "#6b6f75", "", "", 1},
    {"bau", "estatico", "Baú", "bau|tesouro|arca", "cenario", "#8a5a32", "#d4a017", "", "", 1},
    {"barril", "estatico", "Barril", "barril|tonel|pipa", "cenario", "#8a5a32", "#5a5f66", "", "", 1},
    {"caixa", "estatico", "Caixa", "caixa|caixote|engradado", "cenario", "#a8743f", "#6b4a2b", "", "", 1},
    {"casa", "estatico", "Casa", "casa|cabana|casinha|choupana|chale|loja|taverna", "cenario", "#c8b48a", "#a83a2a", "", "", 1},
    {"lampiao", "estatico", "Lampião", "lampiao|tocha|lampada|lanterna|poste|fogueira", "cenario", "#3a3a40", "#ffb030", "", "", 1},
    {"cerca", "estatico", "Cerca", "cerca|grade|muro", "cenario", "#8a5a32", "#6b4a2b", "", "", 1},
    {"cogumelo", "estatico", "Cogumelo", "cogumelo|fungo", "cenario", "#c0392b", "#f2ead8", "", "", 1},
    {"cristal", "item", "Cristal", "cristal|gema|diamante|joia|rubi|esmeralda|safira", "item", "#5ac8e8", "#2e6fd8", "", "", 1},
    {"moeda", "item", "Moeda", "moeda|dinheiro", "item", "#d4a017", "#b08010", "", "", 1},
    {"pocao", "item", "Poção", "pocao|frasco|elixir", "item", "#c0392b", "#8ab0c8", "", "", 1},
    {"chave", "item", "Chave", "chave", "item", "#d4a017", "#b08010", "", "", 1},
};

const KindDef* kindById(const std::string& id) {
    for (auto& k : kKinds) if (id == k.id) return &k;
    return nullptr;
}

struct ColorWord { const char* words; const char* hex; bool metal; };
const ColorWord kColors[] = {
    {"vermelho|vermelha|rubro|rubra|escarlate", "#c0392b", false}, {"azul|azulado|azulada", "#2e6fd8", false},
    {"verde|esverdeado|esverdeada", "#3a9a45", false}, {"amarelo|amarela", "#e8c33a", false},
    {"dourado|dourada|ouro", "#d4a017", true}, {"prateado|prateada|prata|aco", "#c0c6cc", true},
    {"preto|preta|negro|negra|sombrio|sombria", "#23252b", false}, {"branco|branca|alvo|alva", "#eeeeee", false},
    {"roxo|roxa|violeta|purpura|lilas", "#7d3cc8", false}, {"rosa|rosado|rosada", "#e57ab0", false},
    {"laranja|alaranjado|alaranjada", "#e8812a", false}, {"marrom|castanho|castanha", "#7a4f2b", false},
    {"cinza|cinzento|cinzenta", "#8a8f96", false}, {"bronze|cobre", "#b0703a", true},
    {"ciano|turquesa", "#2ab6b0", false}, {"bege|creme", "#d8c39a", false},
};

struct AccWord { const char* id; const char* words; };
const AccWord kAcc[] = {
    {"espada", "espada|sabre|katana"}, {"machado", "machado|machadinha"}, {"lanca", "lanca|tridente"},
    {"cajado", "cajado|varinha|cetro"}, {"martelo", "martelo|marreta|clava"}, {"adaga", "adaga|faca|punhal"},
    {"arco", "arco|besta"}, {"escudo", "escudo"}, {"capacete", "capacete|elmo"}, {"chapeu", "chapeu|cartola"},
    {"coroa", "coroa|rei|rainha|princesa|principe"}, {"capa", "capa|manto"}, {"chifres", "chifre|chifres"},
    {"asas", "asa|asas|alado|alada"}, {"cauda", "cauda|rabo"}, {"mochila", "mochila"}, {"barba", "barba|barbudo"},
};
const char* kAccOrder[] = {"espada", "machado", "lanca", "cajado", "martelo", "adaga", "arco", "escudo", "capacete",
                           "chapeu", "coroa", "capa", "chifres", "asas", "cauda", "mochila", "barba"};

bool hasAcc(const Json& spec, const char* id) {
    for (auto& a : spec.get("acessorios").items()) if (a.str("") == id) return true;
    return false;
}

std::string fmtNum(double v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.2f", v);
    return b;
}

// ------------------------------------------------------------------ construção da malha

struct Frame {   // sistema local: mundo = o + (x*lx + y*ly + z*lz) * s
    Vec3 o{0, 0, 0}, x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
    float s = 1;
    Vec3 pt(Vec3 l) const { return o + (x * l.x + y * l.y + z * l.z) * s; }
    Vec3 dir(Vec3 l) const { return (x * l.x + y * l.y + z * l.z).normalized(); }
};

struct Builder {
    SModel& m;
    int segs = 8;           // segmentos de cilindros/esferas
    bool flat = true;       // facetado (low poly)
    Frame F;
    explicit Builder(SModel& mm) : m(mm) {}

    int mat(const std::string& name, Color c, float metal = 0, float rough = 0.8f, Color emis = Color(0, 0, 0, 1)) {
        for (size_t i = 0; i < m.mats.size(); ++i) {
            const SMat& s = m.mats[i];
            if (s.name == name && s.image.empty()) return (int)i;
        }
        SMat s;
        s.name = name; s.color = c; s.metallic = metal; s.roughness = rough; s.emissive = emis;
        m.mats.push_back(s);
        return (int)m.mats.size() - 1;
    }
    SPrim& prim(int matIdx) {
        for (auto& p : m.prims) if (p.mat == matIdx) return p;
        m.prims.emplace_back();
        m.prims.back().mat = matIdx;
        return m.prims.back();
    }
    void vert(SPrim& p, Vec3 pos, Vec3 nrm, float u, float v, int bone) {
        p.p.push_back(pos); p.n.push_back(nrm);
        p.uv.push_back(u); p.uv.push_back(v);
        uint8_t b = (uint8_t)std::max(0, bone);
        p.j.push_back(b); p.j.push_back(0); p.j.push_back(0); p.j.push_back(0);
        p.w.push_back(1); p.w.push_back(0); p.w.push_back(0); p.w.push_back(0);
    }
    // Triângulo em coordenadas locais (F). Corrige o sentido para a face apontar para fora (normal dada).
    void tri(int matIdx, int bone, Vec3 a, Vec3 b, Vec3 c, Vec3 na, Vec3 nb, Vec3 nc,
             float ua = 0, float va = 0, float ub = 0, float vb = 0, float uc = 0, float vc = 0) {
        Vec3 A = F.pt(a), B = F.pt(b), C = F.pt(c);
        Vec3 NA = F.dir(na), NB = F.dir(nb), NC = F.dir(nc);
        Vec3 fn = (B - A).cross(C - A);
        if (fn.length() < 1e-9f) return;
        fn = fn.normalized();
        if (fn.dot(NA + NB + NC) < 0) { std::swap(B, C); std::swap(NB, NC); std::swap(ub, uc); std::swap(vb, vc); fn = fn * -1.f; }
        if (flat) NA = NB = NC = fn;
        SPrim& p = prim(matIdx);
        vert(p, A, NA, ua, va, bone); vert(p, B, NB, ub, vb, bone); vert(p, C, NC, uc, vc, bone);
    }
    void quad(int mt, int bone, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 n) {
        tri(mt, bone, a, b, c, n, n, n, 0, 1, 1, 1, 1, 0);
        tri(mt, bone, a, c, d, n, n, n, 0, 1, 1, 0, 0, 0);
    }
    // Caixa centrada em c (local), tamanho sz.
    void box(int mt, int bone, Vec3 c, Vec3 sz) {
        float x = sz.x / 2, y = sz.y / 2, z = sz.z / 2;
        auto P = [&](float a, float b, float d) { return c + Vec3(a, b, d); };
        bool keep = flat; flat = true;
        quad(mt, bone, P(-x, -y, z), P(x, -y, z), P(x, y, z), P(-x, y, z), {0, 0, 1});
        quad(mt, bone, P(x, -y, -z), P(-x, -y, -z), P(-x, y, -z), P(x, y, -z), {0, 0, -1});
        quad(mt, bone, P(x, -y, z), P(x, -y, -z), P(x, y, -z), P(x, y, z), {1, 0, 0});
        quad(mt, bone, P(-x, -y, -z), P(-x, -y, z), P(-x, y, z), P(-x, y, -z), {-1, 0, 0});
        quad(mt, bone, P(-x, y, z), P(x, y, z), P(x, y, -z), P(-x, y, -z), {0, 1, 0});
        quad(mt, bone, P(-x, -y, -z), P(x, -y, -z), P(x, -y, z), P(-x, -y, z), {0, -1, 0});
        flat = keep;
    }
    // Cilindro (ou tronco de cone) de a até b; flatten achata na direção v (profundidade); tampas.
    void cyl(int mt, int bone, Vec3 a, Vec3 b, float r0, float r1, int seg = 0, float flatten = 1, bool caps = true) {
        if (seg <= 0) seg = segs;
        Vec3 d = (b - a).normalized();
        Vec3 up = std::fabs(d.y) < 0.9f ? Vec3(0, 1, 0) : Vec3(0, 0, 1);
        Vec3 u = up.cross(d).normalized();
        Vec3 v = d.cross(u);
        if (std::fabs(d.y) > 0.9f) { u = Vec3(1, 0, 0); v = d.cross(u).normalized(); }
        float slope = (r0 - r1) / std::max(1e-4f, (b - a).length());
        for (int i = 0; i < seg; ++i) {
            float a0 = 2 * kPi * i / seg, a1 = 2 * kPi * (i + 1) / seg;
            Vec3 e0 = u * std::cos(a0) + v * (std::sin(a0) * flatten), e1 = u * std::cos(a1) + v * (std::sin(a1) * flatten);
            Vec3 n0 = (e0 + d * slope).normalized(), n1 = (e1 + d * slope).normalized();
            Vec3 p0 = a + e0 * r0, p1 = a + e1 * r0, q0 = b + e0 * r1, q1 = b + e1 * r1;
            float u0 = (float)i / seg, u1 = (float)(i + 1) / seg;
            tri(mt, bone, p0, p1, q1, n0, n1, n1, u0, 1, u1, 1, u1, 0);
            if (r1 > 1e-5f) tri(mt, bone, p0, q1, q0, n0, n1, n0, u0, 1, u1, 0, u0, 0);
            if (caps) {
                if (r0 > 1e-5f) tri(mt, bone, a, p1, p0, d * -1.f, d * -1.f, d * -1.f, .5f, .5f, u1, 1, u0, 1);
                if (r1 > 1e-5f) tri(mt, bone, b, q0, q1, d, d, d, .5f, .5f, u0, 0, u1, 0);
            }
        }
    }
    // Elipsoide centrado em c com raios r. disp: deslocamento radial por direção (pedras).
    template <class D>
    void sphereD(int mt, int bone, Vec3 c, Vec3 r, int seg, D disp, float vMin = 0, float vMax = 1) {
        if (seg <= 0) seg = segs;
        int rings = std::max(3, seg * 2 / 3);
        auto P = [&](int i, int k, Vec3& n) {
            float th = kPi * (vMin + (vMax - vMin) * (float)k / rings), ph = 2 * kPi * i / seg;
            Vec3 dir(std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
            float s = disp(dir);
            n = Vec3(dir.x / r.x, dir.y / r.y, dir.z / r.z).normalized();
            return c + Vec3(dir.x * r.x, dir.y * r.y, dir.z * r.z) * s;
        };
        for (int k = 0; k < rings; ++k)
            for (int i = 0; i < seg; ++i) {
                Vec3 n00, n10, n01, n11;
                Vec3 a = P(i, k, n00), b = P(i + 1, k, n10), cc = P(i, k + 1, n01), d = P(i + 1, k + 1, n11);
                float u0 = (float)i / seg, u1 = (float)(i + 1) / seg, v0 = (float)k / rings, v1 = (float)(k + 1) / rings;
                if (k > 0 || vMin > 0) tri(mt, bone, a, b, d, n00, n10, n11, u0, v0, u1, v0, u1, v1);
                tri(mt, bone, a, d, cc, n00, n11, n01, u0, v0, u1, v1, u0, v1);
            }
    }
    void sphere(int mt, int bone, Vec3 c, Vec3 r, int seg = 0) {
        sphereD(mt, bone, c, r, seg, [](Vec3) { return 1.f; });
    }
    void ball(int mt, int bone, Vec3 c, float r, int seg = 0) { sphere(mt, bone, c, Vec3(r, r, r), seg); }
    // Membrana dupla (asas, capa): visível dos dois lados.
    void sheet(int mt, int bone, Vec3 a, Vec3 b, Vec3 c) {
        Vec3 n = (b - a).cross(c - a).normalized();
        tri(mt, bone, a, b, c, n, n, n);
        tri(mt, bone, a, c, b, n * -1.f, n * -1.f, n * -1.f);
    }
};

// Textura de padrão (tons de cinza; o material multiplica pela cor).
std::vector<uint8_t> patternTexture(const std::string& pad, uint32_t seed) {
    const int N = 64;
    std::vector<uint8_t> px((size_t)N * N * 4, 255);
    Rng rng(seed ^ 0x9e3779b9u);
    std::vector<std::pair<float, float>> spots;
    for (int i = 0; i < 9; ++i) spots.push_back({rng.f() * N, rng.f() * N});
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            float v = 1;
            if (pad == "listras") v = ((y / 8) % 2) ? 0.62f : 1.f;
            else if (pad == "xadrez") v = (((x / 16) + (y / 16)) % 2) ? 0.6f : 1.f;
            else if (pad == "escamas") {
                float cx = std::fmod((float)x + ((y / 8) % 2) * 4.f, 8.f) - 4, cy = std::fmod((float)y, 8.f);
                v = 0.7f + 0.3f * std::min(1.f, std::sqrt(cx * cx + cy * cy) / 5.f);
            } else if (pad == "manchas") {
                for (auto& s : spots) {
                    float dx = std::fabs(x - s.first), dy = std::fabs(y - s.second);
                    dx = std::min(dx, N - dx); dy = std::min(dy, N - dy);
                    if (dx * dx + dy * dy < 36) v = 0.45f;
                }
            }
            uint8_t g = (uint8_t)(v * 255);
            uint8_t* p = &px[((size_t)y * N + x) * 4];
            p[0] = p[1] = p[2] = g;
        }
    return encodePng(N, N, px.data());
}

// ------------------------------------------------------------------ peças reutilizáveis

struct Look {
    Color c1, c2, skin, accent, eyes, hair, wood{0.48f, 0.33f, 0.2f, 1}, dark{0.16f, 0.12f, 0.1f, 1}, metal{0.72f, 0.75f, 0.79f, 1};
    bool metalBody = false, glowEyes = false, cartoon = false;
    std::string material = "tecido";
};

// Arma ou escudo no sistema local: cabo na origem, lâmina em +Y. Unidade = metros (antes de F.s).
void weaponGeom(Builder& B, const std::string& kind, const Look& L, int bone) {
    int wood = B.mat("madeira", L.wood, 0, 0.85f);
    int metal = B.mat("metal", L.metal, 0.9f, 0.3f);
    int acc = B.mat("detalhe", L.accent, 0.2f, 0.4f, mul(L.accent, 0.35f));
    if (kind == "espada" || kind == "adaga") {
        float k = kind == "adaga" ? 0.45f : 1.f;
        int grip = B.mat("cabo", L.dark, 0, 0.8f);
        B.cyl(grip, bone, {0, -0.02f * k, 0}, {0, 0.14f * k, 0}, 0.02f, 0.02f, 6);
        B.ball(metal, bone, {0, -0.03f * k, 0}, 0.03f, 6);
        B.box(metal, bone, {0, 0.15f * k, 0}, {0.2f * k, 0.03f, 0.05f});
        B.box(metal, bone, {0, 0.15f * k + 0.36f * k, 0}, {0.07f * k, 0.7f * k, 0.016f});
        B.cyl(metal, bone, {0, 0.86f * k, 0}, {0, 0.95f * k, 0}, 0.035f * k, 0, 4, 0.25f);
    } else if (kind == "machado") {
        B.cyl(wood, bone, {0, -0.05f, 0}, {0, 0.75f, 0}, 0.025f, 0.025f, 6);
        B.box(metal, bone, {0.1f, 0.64f, 0}, {0.16f, 0.12f, 0.03f});
        B.cyl(metal, bone, {0.17f, 0.56f, 0}, {0.17f, 0.74f, 0}, 0.04f, 0.04f, 6, 0.35f);
    } else if (kind == "lanca") {
        B.cyl(wood, bone, {0, -0.55f, 0}, {0, 0.9f, 0}, 0.022f, 0.022f, 6);
        B.cyl(metal, bone, {0, 0.88f, 0}, {0, 1.12f, 0}, 0.05f, 0, 4);
    } else if (kind == "cajado") {
        B.cyl(wood, bone, {0, -0.6f, 0}, {0, 0.7f, 0}, 0.025f, 0.03f, 6);
        B.cyl(wood, bone, {0, 0.7f, 0}, {0.05f, 0.8f, 0}, 0.03f, 0.02f, 5);
        B.ball(acc, bone, {0, 0.82f, 0}, 0.07f);
    } else if (kind == "martelo") {
        B.cyl(wood, bone, {0, -0.05f, 0}, {0, 0.62f, 0}, 0.025f, 0.025f, 6);
        B.box(metal, bone, {0, 0.62f, 0}, {0.3f, 0.15f, 0.15f});
    } else if (kind == "arco") {
        Vec3 prev;
        const int N = 8;
        for (int i = 0; i <= N; ++i) {
            float y = -0.5f + (float)i / N, z = 0.14f * (1 - 4 * y * y);
            Vec3 p(0, y * 1.0f, z);
            if (i > 0) B.cyl(wood, bone, prev, p, 0.018f, 0.018f, 5);
            prev = p;
        }
        int str = B.mat("corda", Color(0.9f, 0.88f, 0.8f, 1), 0, 0.9f);
        B.cyl(str, bone, {0, -0.5f, 0}, {0, 0.5f, 0}, 0.004f, 0.004f, 3, 1, false);
    } else if (kind == "escudo") {
        int face = B.mat("escudo", L.c1, L.metalBody ? 0.8f : 0.1f, L.metalBody ? 0.35f : 0.7f);
        B.cyl(face, bone, {0, 0, -0.02f}, {0, 0, 0.02f}, 0.26f, 0.26f);
        B.cyl(metal, bone, {0, 0, -0.025f}, {0, 0, 0.025f}, 0.275f, 0.275f, 0, 1, false);
        B.ball(acc, bone, {0, 0, 0.03f}, 0.06f, 6);
    }
}

// ------------------------------------------------------------------ arquétipos

struct Ctx {
    const Json& spec;
    Builder& B;
    Look L;
    Rng rng;
    std::string kind, family, style;
    float s = 1, w = 1, head = 1, arms = 1, legs = 1;
    std::vector<std::string> flags;
    std::vector<std::string> warnings;
};

int addBone(SModel& m, const std::string& name, int parent, Vec3 world) {
    SBone b; b.name = name; b.parent = parent; b.world = world;
    m.bones.push_back(b);
    return (int)m.bones.size() - 1;
}

void buildHumanoid(Ctx& C) {
    Builder& B = C.B; SModel& m = B.m; Look& L = C.L;
    const std::string& k = C.kind;
    float s = C.s, w = C.w;
    bool boxy = k == "robo", thin = k == "esqueleto", robe = k == "mago";
    if (k == "orc") w *= 1.3f;
    float headK = C.head * (L.cartoon ? 1.35f : C.style == "realista" ? 0.92f : 1.f) * (k == "goblin" ? 1.3f : 1.f);
    float fh = 0.06f * s;
    float legL = 0.8f * s * C.legs, uLeg = legL / 2;
    float hipY = fh + legL;
    float spineY = hipY + 0.08f * s, chestY = hipY + 0.3f * s, neckY = hipY + 0.55f * s;
    float headR = 0.12f * s * headK;
    float shX = 0.2f * s * w, hipX = 0.095f * s * w;
    float armL = 0.6f * s * C.arms, uArm = armL / 2;
    float armR = 0.048f * s * w * (L.cartoon ? 1.2f : 1.f) * (thin ? 0.45f : 1.f);
    float legR = 0.068f * s * w * (L.cartoon ? 1.15f : 1.f) * (thin ? 0.45f : 1.f);
    float shY = neckY - 0.05f * s;

    int hips = addBone(m, "Hips", -1, {0, hipY, 0});
    int spine = addBone(m, "Spine", hips, {0, spineY, 0});
    int chest = addBone(m, "Chest", spine, {0, chestY, 0});
    int headB = addBone(m, "Head", chest, {0, neckY, 0});
    int ua[2], la[2], ul[2], ll[2];
    for (int side = 0; side < 2; ++side) {
        float sg = side == 0 ? 1.f : -1.f;
        const char* sx = side == 0 ? ".L" : ".R";
        ua[side] = addBone(m, std::string("UpperArm") + sx, chest, {sg * shX, shY, 0});
        la[side] = addBone(m, std::string("LowerArm") + sx, ua[side], {sg * shX, shY - uArm, 0});
    }
    for (int side = 0; side < 2; ++side) {
        float sg = side == 0 ? 1.f : -1.f;
        const char* sx = side == 0 ? ".L" : ".R";
        ul[side] = addBone(m, std::string("UpperLeg") + sx, hips, {sg * hipX, hipY - 0.03f * s, 0});
        ll[side] = addBone(m, std::string("LowerLeg") + sx, ul[side], {sg * hipX, hipY - 0.03f * s - uLeg, 0});
    }

    float metalK = L.metalBody ? 0.85f : 0.f, roughK = L.metalBody ? 0.35f : 0.8f;
    int mBody = B.mat("principal", L.c1, metalK, roughK);
    int mPants = B.mat("secundaria", L.c2, 0, 0.85f);
    int mSkin = B.mat("pele", L.skin, boxy ? 0.8f : 0, boxy ? 0.35f : 0.7f);
    int mBoot = B.mat("botas", L.dark, 0, 0.8f);
    int mEye = B.mat("olhos", L.eyes, 0, 0.4f, L.glowEyes ? L.eyes : Color(0, 0, 0, 1));
    int mHair = B.mat("cabelo", L.hair, 0, 0.9f);
    if (C.spec.getStr("padrao", "liso") != "liso") {
        SMat& pm = m.mats[(size_t)mBody];
        pm.image = patternTexture(C.spec.getStr("padrao"), (uint32_t)C.spec.getInt("semente"));
    }

    auto limb = [&](int mt, int bone, Vec3 a, Vec3 b, float r0, float r1) {
        if (boxy) {
            Vec3 c = (a + b) * 0.5f;
            B.box(mt, bone, c, {r0 * 2, std::fabs(a.y - b.y) + 0.001f, r0 * 2});
        } else B.cyl(mt, bone, a, b, r0, r1);
    };

    // tronco
    if (boxy) {
        B.box(mPants, hips, {0, hipY, 0}, {0.3f * s * w, 0.14f * s, 0.2f * s * w});
        B.box(mBody, spine, {0, (spineY + chestY) / 2, 0}, {0.26f * s * w, chestY - spineY, 0.18f * s * w});
        B.box(mBody, chest, {0, (chestY + neckY) / 2, 0}, {0.4f * s * w, neckY - chestY, 0.24f * s * w});
        int glow = B.mat("luz", L.eyes, 0, 0.3f, L.eyes);
        B.box(glow, chest, {0, (chestY + neckY) / 2, 0.12f * s * w}, {0.1f * s, 0.06f * s, 0.01f * s});
    } else if (thin) {
        int bone = B.mat("osso", L.skin, 0, 0.8f);
        B.cyl(bone, spine, {0, hipY, 0}, {0, neckY, 0}, 0.025f * s, 0.025f * s);
        B.sphere(bone, hips, {0, hipY, 0}, {0.13f * s * w, 0.06f * s, 0.07f * s});
        for (int i = 0; i < 4; ++i) {
            float y = chestY - 0.05f * s + i * 0.07f * s;
            B.sphere(bone, chest, {0, y, 0}, {0.15f * s * w * (1 - i * 0.08f), 0.018f * s, 0.1f * s});
        }
    } else {
        B.cyl(mPants, hips, {0, hipY - 0.07f * s, 0}, {0, spineY + 0.02f * s, 0}, 0.15f * s * w, 0.145f * s * w, 0, 0.7f);
        B.cyl(mBody, spine, {0, spineY, 0}, {0, chestY, 0}, 0.14f * s * w, 0.16f * s * w, 0, 0.66f);
        B.cyl(mBody, chest, {0, chestY, 0}, {0, neckY - 0.03f * s, 0}, 0.16f * s * w, 0.19f * s * w, 0, 0.66f);
        B.sphere(mBody, chest, {0, neckY - 0.03f * s, 0}, {0.19f * s * w, 0.05f * s, 0.125f * s * w});
        int belt = B.mat("cinto", L.dark, 0, 0.7f);
        B.cyl(belt, hips, {0, spineY - 0.015f * s, 0}, {0, spineY + 0.02f * s, 0}, 0.152f * s * w, 0.152f * s * w, 0, 0.71f);
    }
    if (robe) {
        B.cyl(mBody, hips, {0, chestY, 0}, {0, fh + 0.04f * s, 0}, 0.17f * s * w, 0.33f * s * w, 0, 0.8f);
    }
    // cabeça
    float headY = neckY + 0.05f * s + headR * 0.92f;
    if (!boxy) B.cyl(thin ? B.mat("osso", L.skin) : mSkin, headB, {0, neckY - 0.02f * s, 0}, {0, neckY + 0.07f * s, 0}, 0.045f * s * (thin ? 0.6f : 1), 0.045f * s * (thin ? 0.6f : 1));
    if (boxy) {
        B.box(mSkin, headB, {0, headY, 0}, {headR * 1.8f, headR * 1.7f, headR * 1.7f});
        B.cyl(mSkin, headB, {0, headY + headR * 0.85f, 0}, {0, headY + headR * 1.4f, 0}, 0.01f * s, 0.01f * s, 4);
        B.ball(mEye, headB, {0, headY + headR * 1.45f, 0}, 0.025f * s, 6);
        B.box(mEye, headB, {0, headY + headR * 0.15f, headR * 0.86f}, {headR * 1.3f, headR * 0.28f, 0.02f * s});
    } else {
        B.sphere(thin ? B.mat("osso", L.skin) : mSkin, headB, {0, headY, 0}, {headR, headR * 1.05f, headR * 0.95f});
        float eyeR = headR * (L.cartoon ? 0.2f : 0.13f);
        for (int sd = -1; sd <= 1; sd += 2) {
            Vec3 ep(sd * headR * 0.38f, headY + headR * 0.1f, headR * 0.8f);
            if (L.cartoon && !thin) {
                int white = B.mat("olho branco", Color(0.97f, 0.97f, 0.97f, 1), 0, 0.4f);
                B.ball(white, headB, ep, eyeR);
                B.ball(mEye, headB, ep + Vec3(0, 0, eyeR * 0.65f), eyeR * 0.55f);
            } else {
                B.ball(mEye, headB, ep, eyeR);
            }
        }
        if (thin) B.box(B.mat("olhos", L.eyes), headB, {0, headY - headR * 0.6f, headR * 0.6f}, {headR * 0.9f, headR * 0.25f, headR * 0.5f});
        bool hair = k == "humano" || k == "npc" || k == "arqueiro" || k == "guerreiro" || k == "mago";
        if (hair && !hasAcc(C.spec, "capacete"))
            B.sphere(mHair, headB, {0, headY + headR * 0.12f, -headR * 0.28f}, {headR * 1.07f, headR * 0.98f, headR * 0.98f});
        if (k == "ninja") {
            int band = B.mat("faixa", L.c2, 0, 0.8f);
            B.cyl(band, headB, {0, headY + headR * 0.3f, 0}, {0, headY + headR * 0.5f, 0}, headR * 1.03f, headR * 1.03f, 0, 0.93f);
            B.sphere(B.mat("principal", L.c1), headB, {0, headY - headR * 0.35f, headR * 0.05f}, {headR * 1.02f, headR * 0.6f, headR * 0.96f});
        }
        if (k == "orc") {
            int tusk = B.mat("presas", Color(0.95f, 0.92f, 0.82f, 1), 0, 0.6f);
            for (int sd = -1; sd <= 1; sd += 2)
                B.cyl(tusk, headB, {sd * headR * 0.35f, headY - headR * 0.55f, headR * 0.75f}, {sd * headR * 0.42f, headY - headR * 0.15f, headR * 0.95f}, headR * 0.1f, 0, 5);
        }
        if (k == "goblin")
            for (int sd = -1; sd <= 1; sd += 2)
                B.cyl(mSkin, headB, {sd * headR * 0.85f, headY + headR * 0.1f, -headR * 0.1f}, {sd * headR * 1.9f, headY + headR * 0.45f, -headR * 0.3f}, headR * 0.28f, 0, 5, 0.4f);
    }
    // braços
    for (int side = 0; side < 2; ++side) {
        float sg = side == 0 ? 1.f : -1.f;
        Vec3 sh(sg * shX, shY, 0), el(sg * shX, shY - uArm, 0), wr(sg * shX, shY - armL, 0);
        int sleeve = thin ? B.mat("osso", L.skin) : (k == "robo" ? mSkin : mBody);
        int fore = thin ? sleeve : (L.metalBody || k == "robo" ? mBody : mSkin);
        if (!boxy) B.ball(sleeve, ua[side], sh, armR * 1.25f);
        limb(sleeve, ua[side], sh, el, armR, armR * 0.92f);
        if (!boxy) B.ball(fore, la[side], el, armR * 0.95f);
        limb(fore, la[side], el, wr, armR * 0.9f, armR * 0.8f);
        if (boxy) B.box(mSkin, la[side], wr + Vec3(0, -0.04f * s, 0), {armR * 2.2f, 0.08f * s, armR * 2.2f});
        else B.ball(thin ? fore : mSkin, la[side], wr + Vec3(0, -0.035f * s, 0), armR * 1.15f);
        if (L.metalBody && !boxy) {
            int pad = B.mat("ombreira", L.c1, 0.85f, 0.3f);
            B.sphere(pad, ua[side], sh + Vec3(sg * 0.01f * s, 0.02f * s, 0), {armR * 2.1f, armR * 1.4f, armR * 2.1f});
        }
    }
    // pernas
    for (int side = 0; side < 2; ++side) {
        float sg = side == 0 ? 1.f : -1.f;
        Vec3 hp(sg * hipX, hipY - 0.03f * s, 0), kn(sg * hipX, hipY - 0.03f * s - uLeg, 0), an(sg * hipX, fh + 0.02f * s, 0);
        int leg = thin ? B.mat("osso", L.skin) : (k == "robo" ? mSkin : mPants);
        limb(leg, ul[side], hp, kn, legR, legR * 0.9f);
        if (!boxy) B.ball(leg, ll[side], kn, legR * 0.9f);
        limb(leg, ll[side], kn, an, legR * 0.88f, legR * 0.75f);
        B.box(thin ? leg : mBoot, ll[side], {sg * hipX, fh * 0.5f + 0.01f * s, 0.035f * s}, {legR * 2.1f, fh + 0.04f * s, legR * 3.4f});
    }

    // acessórios
    Frame keep = B.F;
    auto handFrame = [&](int side, bool vertical) {
        float sg = side == 0 ? 1.f : -1.f;
        Frame f;
        f.o = Vec3(sg * shX, shY - armL - 0.035f * s, 0.01f * s);
        f.s = s;
        if (!vertical) { f.x = {1, 0, 0}; f.y = {0, 0, 1}; f.z = {0, -1, 0}; f.o = f.o + Vec3(0, 0, -0.05f * s); }
        return f;
    };
    const char* rightWeapons[] = {"espada", "machado", "martelo", "adaga", "lanca", "cajado"};
    for (const char* wk : rightWeapons)
        if (hasAcc(C.spec, wk)) {
            bool vertical = std::string(wk) == "lanca" || std::string(wk) == "cajado";
            B.F = handFrame(1, vertical);
            weaponGeom(B, wk, L, la[1]);
            B.F = keep;
            break;
        }
    if (hasAcc(C.spec, "arco")) { B.F = handFrame(0, true); weaponGeom(B, "arco", L, la[0]); B.F = keep; }
    if (hasAcc(C.spec, "escudo")) {
        Frame f;
        f.o = Vec3(shX + armR * 1.6f, shY - uArm - uArm * 0.5f, 0.02f * s);
        f.x = {0, 0, 1}; f.y = {0, 1, 0}; f.z = {1, 0, 0}; f.s = s * 0.85f;
        B.F = f; weaponGeom(B, "escudo", L, la[0]); B.F = keep;
    }
    if (hasAcc(C.spec, "capacete")) {
        int helm = B.mat("capacete", L.metalBody ? L.c1 : L.metal, 0.85f, 0.3f);
        B.sphere(helm, headB, {0, headY + headR * 0.18f, 0}, {headR * 1.12f, headR * 1.1f, headR * 1.1f});
        B.box(B.mat("viseira", Color(0.05f, 0.05f, 0.06f, 1), 0, 0.5f), headB, {0, headY + headR * 0.1f, headR * 1.08f}, {headR * 1.2f, headR * 0.16f, headR * 0.12f});
        B.box(B.mat("viseira", Color(0.05f, 0.05f, 0.06f, 1)), headB, {0, headY - headR * 0.25f, headR * 1.05f}, {headR * 0.14f, headR * 0.6f, headR * 0.12f});
        int plume = B.mat("pluma", L.accent, 0, 0.9f);
        B.box(plume, headB, {0, headY + headR * 1.25f, -headR * 0.1f}, {headR * 0.18f, headR * 0.35f, headR * 1.4f});
    }
    if (hasAcc(C.spec, "chapeu")) {
        int hat = B.mat(robe ? "principal" : "chapeu", robe ? L.c1 : L.wood, 0, 0.85f);
        float y0 = headY + headR * 0.55f;
        B.cyl(hat, headB, {0, y0, 0}, {0, y0 + 0.02f * s, 0}, headR * 1.75f, headR * 1.75f);
        if (robe) B.cyl(hat, headB, {0, y0, 0}, {0.03f * s, y0 + headR * 2.4f, -0.04f * s}, headR * 1.05f, 0);
        else B.cyl(hat, headB, {0, y0, 0}, {0, y0 + headR * 0.75f, 0}, headR * 1.0f, headR * 0.9f);
    }
    if (hasAcc(C.spec, "coroa")) {
        int gold = B.mat("ouro", Color(0.86f, 0.66f, 0.12f, 1), 0.95f, 0.25f);
        float y0 = headY + headR * 0.7f;
        B.cyl(gold, headB, {0, y0, 0}, {0, y0 + headR * 0.25f, 0}, headR * 0.75f, headR * 0.78f, 0, 1, false);
        for (int i = 0; i < 5; ++i) {
            float a = 2 * kPi * i / 5;
            Vec3 b(std::cos(a) * headR * 0.76f, y0 + headR * 0.22f, std::sin(a) * headR * 0.76f);
            B.cyl(gold, headB, b, b + Vec3(0, headR * 0.3f, 0), headR * 0.1f, 0, 4);
        }
    }
    if (hasAcc(C.spec, "capa")) {
        int cape = B.mat("capa", hasAcc(C.spec, "coroa") ? Color(0.6f, 0.1f, 0.12f, 1) : mul(L.c2, 1.1f), 0, 0.9f);
        float z = -0.13f * s * w, top = neckY - 0.02f * s, bot = hipY - 0.4f * s;
        B.sheet(cape, chest, {shX * 0.95f, top, z}, {-shX * 0.95f, top, z}, {-shX * 1.4f, bot, z - 0.12f * s});
        B.sheet(cape, chest, {shX * 0.95f, top, z}, {-shX * 1.4f, bot, z - 0.12f * s}, {shX * 1.4f, bot, z - 0.12f * s});
    }
    if (hasAcc(C.spec, "chifres")) {
        int horn = B.mat("chifres", k == "demonio" ? Color(0.15f, 0.1f, 0.1f, 1) : Color(0.9f, 0.86f, 0.75f, 1), 0, 0.6f);
        for (int sd = -1; sd <= 1; sd += 2)
            B.cyl(horn, headB, {sd * headR * 0.5f, headY + headR * 0.6f, 0}, {sd * headR * 0.95f, headY + headR * 1.6f, -headR * 0.2f}, headR * 0.22f, 0, 6);
    }
    if (hasAcc(C.spec, "mochila")) B.box(B.mat("mochila", L.wood, 0, 0.85f), chest, {0, chestY + 0.06f * s, -0.16f * s * w}, {0.26f * s * w, 0.3f * s, 0.12f * s});
    if (hasAcc(C.spec, "barba")) B.cyl(mHair, headB, {0, headY - headR * 0.3f, headR * 0.6f}, {0, headY - headR * 1.4f, headR * 0.7f}, headR * 0.55f, headR * 0.1f, 0, 0.6f);
    if (hasAcc(C.spec, "cauda")) {
        int tail = addBone(m, "Tail", hips, {0, hipY - 0.04f * s, -0.12f * s * w});
        Vec3 a(0, hipY - 0.04f * s, -0.12f * s * w), b(0, hipY - 0.3f * s, -0.55f * s);
        B.cyl(mSkin, tail, a, b, 0.035f * s, 0.012f * s, 6);
        B.cyl(mSkin, tail, b, b + Vec3(0, -0.04f * s, -0.1f * s), 0.06f * s, 0, 4, 0.3f);
    }
    if (hasAcc(C.spec, "asas")) {
        int mw = B.mat("asas", k == "demonio" ? Color(0.25f, 0.08f, 0.08f, 1) : mul(L.accent, 0.9f), 0, 0.8f);
        for (int side = 0; side < 2; ++side) {
            float sg = side == 0 ? 1.f : -1.f;
            Vec3 root(sg * 0.08f * s, chestY + 0.12f * s, -0.14f * s * w);
            int wb = addBone(m, side == 0 ? "Wing.L" : "Wing.R", chest, root);
            Vec3 tip = root + Vec3(sg * 0.75f * s, 0.35f * s, -0.15f * s);
            Vec3 mid = root + Vec3(sg * 0.55f * s, -0.2f * s, -0.12f * s);
            Vec3 low = root + Vec3(sg * 0.2f * s, -0.3f * s, -0.06f * s);
            B.cyl(B.mat("osso asa", L.dark), wb, root, tip, 0.015f * s, 0.008f * s, 4);
            B.sheet(mw, wb, root, tip, mid);
            B.sheet(mw, wb, root, mid, low);
        }
        C.flags.push_back("asas");
    }
    if (k == "zumbi") C.flags.push_back("zumbi");
}

struct QSpec { float L, r, leg, neck, head, snout, tail, ear; bool mane, tusks, horns; };

void buildQuadruped(Ctx& C) {
    Builder& B = C.B; SModel& m = B.m; Look& L = C.L;
    const std::string& k = C.kind;
    std::map<std::string, QSpec> qs = {
        {"lobo", {0.9f, 0.2f, 0.45f, 0.2f, 0.14f, 0.17f, 0.42f, 0.1f, false, false, false}},
        {"cachorro", {0.7f, 0.17f, 0.36f, 0.15f, 0.13f, 0.12f, 0.3f, 0.08f, false, false, false}},
        {"gato", {0.6f, 0.13f, 0.3f, 0.12f, 0.12f, 0.05f, 0.5f, 0.08f, false, false, false}},
        {"tigre", {0.62f, 0.15f, 0.3f, 0.12f, 0.12f, 0.07f, 0.5f, 0.06f, false, false, false}},
        {"cavalo", {1.3f, 0.28f, 0.9f, 0.55f, 0.15f, 0.3f, 0.5f, 0.1f, true, false, false}},
        {"urso", {1.1f, 0.35f, 0.45f, 0.15f, 0.2f, 0.14f, 0.1f, 0.07f, false, false, false}},
        {"javali", {0.9f, 0.27f, 0.3f, 0.1f, 0.17f, 0.15f, 0.15f, 0.08f, false, true, false}},
        {"raposa", {0.65f, 0.13f, 0.3f, 0.15f, 0.11f, 0.16f, 0.45f, 0.12f, false, false, false}},
        {"vaca", {1.3f, 0.32f, 0.6f, 0.2f, 0.18f, 0.16f, 0.5f, 0.07f, false, false, true}},
        {"rato", {0.3f, 0.08f, 0.1f, 0.05f, 0.06f, 0.07f, 0.35f, 0.06f, false, false, false}},
        {"dragao", {1.6f, 0.32f, 0.55f, 0.5f, 0.2f, 0.3f, 1.0f, 0.0f, false, false, true}},
    };
    QSpec q = qs.count(k) ? qs[k] : qs["lobo"];
    float s = C.s;
    float Lb = q.L * s, r = q.r * s * C.w, legL = q.leg * s * C.legs;
    float bodyY = legL + r * 0.8f;
    float hr = q.head * s * C.head * (L.cartoon ? 1.3f : 1.f);
    int root = addBone(m, "Root", -1, {0, bodyY, 0});
    int spine = addBone(m, "Spine", root, {0, bodyY, Lb * 0.3f});
    Vec3 headP(0, bodyY + std::max(0.1f * s, q.neck * s * 0.8f), Lb * 0.5f + q.neck * s * 0.45f);
    int headB = addBone(m, "Head", spine, headP);
    Vec3 tailP(0, bodyY + r * 0.3f, -Lb * 0.5f);
    int tail = addBone(m, "Tail", root, tailP);
    const char* legNames[4] = {"Leg.FL", "Leg.FR", "Leg.BL", "Leg.BR"};
    int legB[4];
    Vec3 legRoot[4];
    for (int i = 0; i < 4; ++i) {
        float sg = (i % 2 == 0) ? 1.f : -1.f, z = i < 2 ? Lb * 0.33f : -Lb * 0.33f;
        legRoot[i] = Vec3(sg * r * 0.6f, bodyY - r * 0.3f, z);
        legB[i] = addBone(m, legNames[i], i < 2 ? spine : root, legRoot[i]);
    }
    int body = B.mat("principal", L.c1, 0, 0.85f);
    int belly = B.mat("secundaria", L.c2, 0, 0.85f);
    int dark = B.mat("escuro", L.dark, 0, 0.7f);
    int eye = B.mat("olhos", L.eyes, 0, 0.4f, L.glowEyes ? L.eyes : Color(0, 0, 0, 1));
    if (C.spec.getStr("padrao", "liso") != "liso")
        m.mats[(size_t)body].image = patternTexture(C.spec.getStr("padrao"), (uint32_t)C.spec.getInt("semente"));
    else if (k == "tigre") m.mats[(size_t)body].image = patternTexture("listras", 7);
    else if (k == "vaca") m.mats[(size_t)body].image = patternTexture("manchas", 11);

    B.sphere(body, root, {0, bodyY, -Lb * 0.13f}, {r, r * 0.95f, Lb * 0.4f});
    B.sphere(body, spine, {0, bodyY + 0.02f * s, Lb * 0.22f}, {r * 1.05f, r, Lb * 0.33f});
    B.sphere(belly, root, {0, bodyY - r * 0.35f, 0}, {r * 0.8f, r * 0.6f, Lb * 0.45f});
    B.cyl(body, spine, {0, bodyY + r * 0.2f, Lb * 0.38f}, headP + Vec3(0, -hr * 0.2f, -hr * 0.3f), r * 0.55f, hr * 0.7f);
    B.sphere(body, headB, headP, {hr, hr * 0.95f, hr * 1.05f});
    Vec3 snA = headP + Vec3(0, -hr * 0.25f, hr * 0.55f), snB = snA + Vec3(0, -hr * 0.1f, q.snout * s + hr * 0.2f);
    B.cyl(belly, headB, snA, snB, hr * 0.55f, hr * 0.42f);
    B.ball(dark, headB, snB + Vec3(0, hr * 0.12f, 0), hr * 0.16f, 6);
    for (int sd = -1; sd <= 1; sd += 2) {
        B.ball(eye, headB, headP + Vec3(sd * hr * 0.45f, hr * 0.25f, hr * 0.78f), hr * (L.cartoon ? 0.2f : 0.13f), 6);
        if (q.ear > 0)
            B.cyl(body, headB, headP + Vec3(sd * hr * 0.5f, hr * 0.6f, -hr * 0.1f), headP + Vec3(sd * hr * 0.65f, hr * 0.6f + q.ear * s * 1.3f, -hr * 0.15f), hr * 0.3f, 0, 4, 0.5f);
        if (q.tusks)
            B.cyl(B.mat("presas", Color(0.95f, 0.92f, 0.82f, 1), 0, 0.6f), headB, snB + Vec3(sd * hr * 0.3f, -hr * 0.2f, -hr * 0.2f), snB + Vec3(sd * hr * 0.45f, hr * 0.2f, hr * 0.05f), hr * 0.08f, 0, 4);
        if (q.horns || hasAcc(C.spec, "chifres"))
            B.cyl(B.mat("chifres", Color(0.9f, 0.86f, 0.75f, 1), 0, 0.6f), headB, headP + Vec3(sd * hr * 0.55f, hr * 0.65f, 0), headP + Vec3(sd * hr * 1.1f, hr * 1.4f, -hr * 0.5f), hr * 0.16f, 0, 5);
    }
    if (q.mane)
        B.box(dark, spine, (Vec3(0, bodyY + r * 0.9f, Lb * 0.35f) + headP) * 0.5f + Vec3(0, r * 0.25f, -0.03f * s), {0.05f * s, (headP.y - bodyY) * 0.9f + 0.1f * s, 0.12f * s});
    float legR = r * 0.3f;
    for (int i = 0; i < 4; ++i) {
        Vec3 foot(legRoot[i].x, 0.04f * s, legRoot[i].z);
        B.cyl(body, legB[i], legRoot[i], foot + Vec3(0, legR * 0.4f, 0), legR, legR * 0.75f);
        B.sphere(dark, legB[i], foot + Vec3(0, 0, legR * 0.3f), {legR * 0.95f, legR * 0.6f, legR * 1.2f});
    }
    Vec3 tipP = tailP + Vec3(0, q.tail * s * 0.25f, -q.tail * s);
    if (q.tail > 0.12f) B.cyl(k == "cavalo" ? dark : body, tail, tailP, tipP, r * 0.18f * (k == "dragao" ? 2.5f : 1.f), r * 0.05f, 6);
    else B.ball(body, tail, tailP, r * 0.2f, 6);
    if (hasAcc(C.spec, "asas") || k == "dragao") {
        int mw = B.mat("asas", mul(L.c2, 0.8f), 0, 0.8f);
        for (int side = 0; side < 2; ++side) {
            float sg = side == 0 ? 1.f : -1.f;
            Vec3 wr(sg * r * 0.5f, bodyY + r * 0.7f, Lb * 0.2f);
            int wb = addBone(m, side == 0 ? "Wing.L" : "Wing.R", spine, wr);
            Vec3 tip = wr + Vec3(sg * Lb * 0.75f, Lb * 0.35f, -Lb * 0.1f), back = wr + Vec3(sg * Lb * 0.5f, 0, -Lb * 0.55f);
            B.cyl(dark, wb, wr, tip, 0.02f * s, 0.01f * s, 4);
            B.sheet(mw, wb, wr, tip, back);
            B.sheet(mw, wb, wr, back, wr + Vec3(0, 0, -Lb * 0.35f));
        }
        C.flags.push_back("asas");
    }
}

void buildSpider(Ctx& C) {
    Builder& B = C.B; SModel& m = B.m; Look& L = C.L;
    float s = C.s * C.w;
    float bodyY = 0.28f * s;
    int root = addBone(m, "Root", -1, {0, bodyY, 0});
    int headB = addBone(m, "Head", root, {0, bodyY, 0.12f * s});
    int body = B.mat("principal", L.c1, 0, 0.7f);
    int mark = B.mat("secundaria", L.c2, 0, 0.7f);
    int eye = B.mat("olhos", L.eyes, 0, 0.3f, L.eyes);
    B.sphere(body, root, {0, bodyY + 0.04f * s, -0.24f * s}, {0.22f * s, 0.18f * s, 0.27f * s});
    B.sphere(mark, root, {0, bodyY + 0.2f * s, -0.26f * s}, {0.08f * s, 0.03f * s, 0.1f * s});
    B.sphere(body, headB, {0, bodyY, 0.08f * s}, {0.15f * s, 0.11f * s, 0.15f * s});
    for (int i = 0; i < 4; ++i) {
        float x = (i % 2 ? 1 : -1) * (0.03f + 0.04f * (i / 2)) * s;
        B.ball(eye, headB, {x, bodyY + 0.06f * s - (i / 2) * 0.03f * s, 0.21f * s}, 0.022f * s, 5);
    }
    for (int sd = -1; sd <= 1; sd += 2)
        B.cyl(mark, headB, {sd * 0.04f * s, bodyY - 0.04f * s, 0.2f * s}, {sd * 0.03f * s, bodyY - 0.12f * s, 0.24f * s}, 0.02f * s, 0, 4);
    for (int side = 0; side < 2; ++side)
        for (int i = 0; i < 4; ++i) {
            float sg = side == 0 ? 1.f : -1.f, z = (0.16f - 0.09f * i) * s;
            Vec3 a(sg * 0.1f * s, bodyY, z), knee(sg * 0.36f * s, bodyY + 0.16f * s, z * 1.6f), foot(sg * 0.58f * s, 0.01f * s, z * 2.3f);
            std::string n = std::string("Leg.") + (side == 0 ? "L" : "R") + std::to_string(i + 1);
            int lb = addBone(m, n, root, a);
            B.cyl(body, lb, a, knee, 0.03f * s, 0.025f * s, 5);
            B.ball(body, lb, knee, 0.027f * s, 5);
            B.cyl(body, lb, knee, foot, 0.025f * s, 0.008f * s, 5);
        }
}

void buildSlime(Ctx& C) {
    Builder& B = C.B; SModel& m = B.m; Look& L = C.L;
    float s = C.s;
    int root = addBone(m, "Root", -1, {0, 0, 0});
    int body = addBone(m, "Body", root, {0, 0, 0});
    int mb = B.mat("principal", L.c1, 0, 0.2f, mul(L.c1, 0.12f));
    int eye = B.mat("olhos", L.dark, 0, 0.3f);
    int white = B.mat("olho branco", Color(0.97f, 0.97f, 0.97f, 1), 0, 0.3f);
    float R = 0.38f * s * C.w, H = 0.32f * s * C.head;
    B.sphereD(mb, body, {0, H * 0.92f, 0}, {R, H, R}, 0, [](Vec3 d) { return d.y < -0.2f ? 1.f - (-0.2f - d.y) * 0.9f : 1.f; });
    for (int sd = -1; sd <= 1; sd += 2) {
        Vec3 e(sd * R * 0.35f, H * 1.15f, R * 0.78f);
        B.ball(white, body, e, R * 0.17f);
        B.ball(eye, body, e + Vec3(0, 0, R * 0.12f), R * 0.09f);
    }
    B.box(eye, body, {0, H * 0.75f, R * 0.93f}, {R * 0.3f, R * 0.05f, R * 0.05f});
}

void buildFlyer(Ctx& C) {
    Builder& B = C.B; SModel& m = B.m; Look& L = C.L;
    float s = C.s;
    bool bird = C.kind == "passaro";
    float y = 0.9f * s;
    int root = addBone(m, "Root", -1, {0, y, 0});
    int headB = addBone(m, "Head", root, {0, y + 0.08f * s, 0.12f * s});
    int tail = addBone(m, "Tail", root, {0, y, -0.15f * s});
    int body = B.mat("principal", L.c1, 0, 0.85f);
    int sec = B.mat("secundaria", L.c2, 0, 0.8f);
    int eye = B.mat("olhos", L.eyes, 0, 0.3f, L.glowEyes ? L.eyes : Color(0, 0, 0, 1));
    B.sphere(body, root, {0, y, 0}, {0.11f * s, 0.11f * s, 0.18f * s});
    B.ball(body, headB, {0, y + 0.1f * s, 0.16f * s}, 0.09f * s * C.head);
    for (int sd = -1; sd <= 1; sd += 2) {
        B.ball(eye, headB, {sd * 0.04f * s, y + 0.13f * s, 0.23f * s}, 0.018f * s, 5);
        if (!bird) B.cyl(body, headB, {sd * 0.05f * s, y + 0.16f * s, 0.15f * s}, {sd * 0.08f * s, y + 0.27f * s, 0.13f * s}, 0.035f * s, 0, 4, 0.5f);
    }
    if (bird) B.cyl(sec, headB, {0, y + 0.09f * s, 0.23f * s}, {0, y + 0.07f * s, 0.33f * s}, 0.03f * s, 0, 4);
    B.cyl(bird ? body : sec, tail, {0, y, -0.15f * s}, {0, y + 0.03f * s, -0.33f * s}, 0.05f * s, bird ? 0.07f * s : 0.01f * s, 5, bird ? 0.3f : 1.f);
    int mw = B.mat("asas", bird ? L.c1 : mul(L.c2, 0.9f), 0, 0.85f);
    for (int side = 0; side < 2; ++side) {
        float sg = side == 0 ? 1.f : -1.f;
        Vec3 wr(sg * 0.08f * s, y + 0.04f * s, 0.02f * s);
        int wb = addBone(m, side == 0 ? "Wing.L" : "Wing.R", root, wr);
        Vec3 tip = wr + Vec3(sg * 0.55f * s, 0.05f * s, -0.05f * s), back = wr + Vec3(sg * 0.35f * s, -0.02f * s, -0.22f * s);
        B.sheet(mw, wb, wr, tip, back);
        B.sheet(mw, wb, wr, back, wr + Vec3(0, 0, -0.15f * s));
    }
    if (bird)
        for (int sd = -1; sd <= 1; sd += 2)
            B.cyl(sec, root, {sd * 0.04f * s, y - 0.08f * s, 0}, {sd * 0.04f * s, y - 0.2f * s, 0.01f * s}, 0.012f * s, 0.01f * s, 4);
    C.flags.push_back("asas");
}

void buildTree(Ctx& C) {
    Builder& B = C.B; SModel& m = B.m; Look& L = C.L;
    float s = C.s;
    float trunkH = (C.kind == "pinheiro" ? 0.7f : 1.1f) * s * C.legs;
    int trunk = addBone(m, "Trunk", -1, {0, 0, 0});
    int crown = addBone(m, "Crown", trunk, {0, trunkH, 0});
    int wood = B.mat("tronco", L.c2, 0, 0.9f);
    int leaf = B.mat("folhas", L.c1, 0, 0.85f);
    B.cyl(wood, trunk, {0, 0, 0}, {0, trunkH * 0.6f, 0}, 0.13f * s * C.w, 0.1f * s * C.w, 7);
    B.cyl(wood, crown, {0, trunkH * 0.6f, 0}, {0, trunkH + 0.2f * s, 0}, 0.1f * s * C.w, 0.06f * s * C.w, 7);
    if (C.kind == "pinheiro") {
        for (int i = 0; i < 3; ++i) {
            float y0 = trunkH * 0.75f + i * 0.45f * s, r = (0.65f - i * 0.17f) * s * C.w;
            B.cyl(leaf, crown, {0, y0, 0}, {0, y0 + 0.7f * s, 0}, r, 0, 8);
        }
    } else {
        int n = 3 + (int)(C.rng.f() * 3);
        B.ball(leaf, crown, {0, trunkH + 0.35f * s, 0}, 0.55f * s * C.w);
        for (int i = 0; i < n; ++i) {
            float a = 2 * kPi * i / n + C.rng.f();
            B.ball(leaf, crown, {std::cos(a) * 0.4f * s * C.w, trunkH + C.rng.range(0.15f, 0.55f) * s, std::sin(a) * 0.4f * s * C.w}, C.rng.range(0.3f, 0.42f) * s * C.w);
        }
    }
}

void buildStatic(Ctx& C) {
    Builder& B = C.B; SModel& m = B.m; Look& L = C.L;
    const std::string& k = C.kind;
    float s = C.s;
    int p = B.mat("principal", L.c1, L.metalBody ? 0.85f : 0, L.metalBody ? 0.3f : 0.85f);
    int q = B.mat("secundaria", L.c2, 0, 0.8f);
    if (C.spec.getStr("padrao", "liso") != "liso")
        m.mats[(size_t)p].image = patternTexture(C.spec.getStr("padrao"), (uint32_t)C.spec.getInt("semente"));
    int metal = B.mat("metal", L.metal, 0.9f, 0.35f);
    if (k == "pedra") {
        Rng r2 = C.rng;
        float a1 = r2.range(0, 6), a2 = r2.range(0, 6), a3 = r2.range(0, 6);
        bool fl = B.flat; B.flat = true;
        B.sphereD(p, -1, {0, 0.3f * s, 0}, {0.55f * s * C.w, 0.4f * s, 0.45f * s * C.w}, 9,
                  [&](Vec3 d) { return 0.82f + 0.12f * std::sin(d.x * 5 + a1) * std::cos(d.z * 4 + a2) + 0.08f * std::sin(d.y * 7 + a3); });
        B.flat = fl;
    } else if (k == "arbusto") {
        for (int i = 0; i < 5; ++i) {
            float a = 2 * kPi * i / 5 + C.rng.f();
            B.ball(p, -1, {std::cos(a) * 0.25f * s, 0.25f * s + C.rng.f() * 0.1f * s, std::sin(a) * 0.25f * s}, C.rng.range(0.22f, 0.32f) * s);
        }
        B.ball(q, -1, {0, 0.38f * s, 0}, 0.3f * s);
    } else if (k == "bau") {
        int wood = B.mat("madeira", L.c1, 0, 0.85f);
        int gold = B.mat("ferragens", L.c2, 0.9f, 0.3f);
        B.box(wood, -1, {0, 0.22f * s, 0}, {0.8f * s, 0.44f * s, 0.5f * s});
        B.cyl(wood, -1, {-0.4f * s, 0.44f * s, 0}, {0.4f * s, 0.44f * s, 0}, 0.25f * s, 0.25f * s, 8, 1);
        for (int i = -1; i <= 1; i += 2) B.box(gold, -1, {i * 0.3f * s, 0.35f * s, 0}, {0.06f * s, 0.72f * s, 0.54f * s});
        B.box(gold, -1, {0, 0.42f * s, 0.26f * s}, {0.1f * s, 0.14f * s, 0.04f * s});
    } else if (k == "barril") {
        int wood = B.mat("madeira", L.c1, 0, 0.85f);
        B.cyl(wood, -1, {0, 0, 0}, {0, 0.4f * s, 0}, 0.26f * s, 0.31f * s, 10);
        B.cyl(wood, -1, {0, 0.4f * s, 0}, {0, 0.8f * s, 0}, 0.31f * s, 0.26f * s, 10);
        for (float y : {0.12f, 0.68f}) B.cyl(metal, -1, {0, y * s, 0}, {0, (y + 0.05f) * s, 0}, 0.3f * s, 0.3f * s, 10, 1, false);
    } else if (k == "caixa") {
        B.box(p, -1, {0, 0.3f * s, 0}, {0.6f * s, 0.6f * s, 0.6f * s});
        for (int i = -1; i <= 1; i += 2) {
            B.box(q, -1, {0, 0.3f * s + i * 0.27f * s, 0.305f * s}, {0.62f * s, 0.06f * s, 0.02f * s});
            B.box(q, -1, {i * 0.27f * s, 0.3f * s, 0.305f * s}, {0.06f * s, 0.62f * s, 0.02f * s});
        }
    } else if (k == "casa") {
        int wall = B.mat("parede", L.c1, 0, 0.9f), roof = B.mat("telhado", L.c2, 0, 0.8f);
        int door = B.mat("porta", Color(0.4f, 0.26f, 0.15f, 1), 0, 0.8f);
        int win = B.mat("janela", Color(0.55f, 0.75f, 0.9f, 1), 0.2f, 0.2f, Color(0.15f, 0.2f, 0.25f, 1));
        float W = 2.0f * s * C.w, H = 1.4f * s * C.legs, D = 1.8f * s;
        B.box(wall, -1, {0, H / 2, 0}, {W, H, D});
        Vec3 a(-W / 2 - 0.1f * s, H, D / 2 + 0.1f * s), b(W / 2 + 0.1f * s, H, D / 2 + 0.1f * s), top(0, H + 0.9f * s, 0);
        Vec3 a2(-W / 2 - 0.1f * s, H, -D / 2 - 0.1f * s), b2(W / 2 + 0.1f * s, H, -D / 2 - 0.1f * s);
        Vec3 tl(-W / 2 - 0.1f * s, H + 0.9f * s, 0), tr(W / 2 + 0.1f * s, H + 0.9f * s, 0);
        B.quad(roof, -1, a, b, tr, tl, {0, 0.7f, 0.7f});
        B.quad(roof, -1, b2, a2, tl, tr, {0, 0.7f, -0.7f});
        B.tri(wall, -1, {-W / 2, H, D / 2}, {-W / 2, H, -D / 2}, {-W / 2, H + 0.85f * s, 0}, {-1, 0, 0}, {-1, 0, 0}, {-1, 0, 0});
        B.tri(wall, -1, {W / 2, H, -D / 2}, {W / 2, H, D / 2}, {W / 2, H + 0.85f * s, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0});
        (void)top;
        B.box(door, -1, {0, 0.45f * s, D / 2 + 0.01f * s}, {0.45f * s, 0.9f * s, 0.04f * s});
        for (int i = -1; i <= 1; i += 2) B.box(win, -1, {i * W * 0.3f, H * 0.6f, D / 2 + 0.01f * s}, {0.35f * s, 0.32f * s, 0.04f * s});
        B.box(B.mat("chamine", Color(0.5f, 0.35f, 0.3f, 1), 0, 0.9f), -1, {W * 0.28f, H + 0.75f * s, -D * 0.2f}, {0.22f * s, 0.6f * s, 0.22f * s});
    } else if (k == "lampiao") {
        int flame = B.mat("chama", L.c2, 0, 0.5f, L.c2);
        B.cyl(p, -1, {0, 0, 0}, {0, 0.08f * s, 0}, 0.15f * s, 0.12f * s, 8);
        B.cyl(p, -1, {0, 0.08f * s, 0}, {0, 1.3f * s, 0}, 0.04f * s, 0.035f * s, 6);
        B.box(p, -1, {0, 1.32f * s, 0}, {0.22f * s, 0.04f * s, 0.22f * s});
        B.cyl(flame, -1, {0, 1.34f * s, 0}, {0, 1.6f * s, 0}, 0.08f * s, 0, 6);
        B.box(p, -1, {0, 1.62f * s, 0}, {0.24f * s, 0.04f * s, 0.24f * s});
    } else if (k == "cerca") {
        for (int i = -1; i <= 1; ++i) B.box(p, -1, {i * 0.6f * s, 0.4f * s, 0}, {0.1f * s, 0.8f * s, 0.1f * s});
        for (float y : {0.3f, 0.62f}) B.box(q, -1, {0, y * s, 0.06f * s}, {1.35f * s, 0.08f * s, 0.04f * s});
    } else if (k == "cogumelo") {
        B.cyl(q, -1, {0, 0, 0}, {0, 0.35f * s, 0}, 0.1f * s, 0.08f * s, 8);
        B.sphereD(p, -1, {0, 0.32f * s, 0}, {0.32f * s, 0.24f * s, 0.32f * s}, 0, [](Vec3) { return 1.f; }, 0, 0.5f);
        for (int i = 0; i < 5; ++i) {
            float a = 2 * kPi * i / 5;
            B.ball(q, -1, {std::cos(a) * 0.2f * s, 0.47f * s, std::sin(a) * 0.2f * s}, 0.04f * s, 5);
        }
        B.ball(q, -1, {0, 0.56f * s, 0}, 0.045f * s, 5);
    }
}

void buildItem(Ctx& C) {
    Builder& B = C.B; Look& L = C.L;
    L.metal = L.c1;   // arma sozinha: a cor principal é a da lâmina
    if (C.kind == "arco" || C.kind == "cajado") L.wood = L.c1;
    const std::string& k = C.kind;
    float s = C.s;
    B.F.s = s;
    B.F.o = Vec3(0, 0.1f * s, 0);
    if (k == "espada" || k == "adaga" || k == "machado" || k == "martelo" || k == "arco") weaponGeom(B, k, L, -1);
    else if (k == "lanca" || k == "cajado") { B.F.o = Vec3(0, 0.7f * s, 0); weaponGeom(B, k, L, -1); }
    else if (k == "escudo") { B.F.o = Vec3(0, 0.3f * s, 0); weaponGeom(B, "escudo", L, -1); }
    else {
        B.F = Frame();
        int p = B.mat("principal", L.c1, L.metalBody ? 0.85f : 0.1f, L.metalBody ? 0.3f : 0.6f);
        int q = B.mat("secundaria", L.c2, 0.3f, 0.5f);
        if (k == "capacete") {
            B.sphereD(p, -1, {0, 0.05f * s, 0}, {0.16f * s, 0.18f * s, 0.17f * s}, 0, [](Vec3) { return 1.f; }, 0, 0.6f);
            B.box(B.mat("viseira", Color(0.05f, 0.05f, 0.06f, 1)), -1, {0, 0.06f * s, 0.165f * s}, {0.18f * s, 0.03f * s, 0.03f * s});
            B.box(q, -1, {0, 0.25f * s, -0.02f * s}, {0.03f * s, 0.07f * s, 0.24f * s});
        } else if (k == "armadura") {
            B.cyl(p, -1, {0, 0, 0}, {0, 0.45f * s, 0}, 0.16f * s, 0.2f * s, 0, 0.66f);
            for (int sd = -1; sd <= 1; sd += 2) B.sphere(p, -1, {sd * 0.24f * s, 0.43f * s, 0}, {0.1f * s, 0.07f * s, 0.1f * s});
            B.box(q, -1, {0, 0.03f * s, 0}, {0.34f * s, 0.05f * s, 0.23f * s});
        } else if (k == "cristal") {
            int cr = B.mat("cristal", L.c1, 0.1f, 0.12f, mul(L.c1, 0.35f));
            bool fl = B.flat; B.flat = true;
            B.cyl(cr, -1, {0, 0.25f * s, 0}, {0, 0.6f * s, 0}, 0.12f * s, 0, 6);
            B.cyl(cr, -1, {0, 0.25f * s, 0}, {0, 0.02f * s, 0}, 0.12f * s, 0, 6);
            B.flat = fl;
        } else if (k == "moeda") {
            B.cyl(p, -1, {0, 0.25f * s, -0.02f * s}, {0, 0.25f * s, 0.02f * s}, 0.2f * s, 0.2f * s, 12);
            B.box(q, -1, {0, 0.25f * s, 0.022f * s}, {0.07f * s, 0.18f * s, 0.01f * s});
        } else if (k == "pocao") {
            int glass = B.mat("vidro", Color(0.85f, 0.92f, 0.95f, 1), 0.1f, 0.1f);
            int liq = B.mat("liquido", L.c1, 0, 0.3f, mul(L.c1, 0.3f));
            B.ball(liq, -1, {0, 0.17f * s, 0}, 0.15f * s);
            B.cyl(glass, -1, {0, 0.28f * s, 0}, {0, 0.4f * s, 0}, 0.05f * s, 0.05f * s, 8);
            B.cyl(B.mat("rolha", Color(0.6f, 0.45f, 0.3f, 1)), -1, {0, 0.4f * s, 0}, {0, 0.46f * s, 0}, 0.055f * s, 0.05f * s, 8);
        } else if (k == "chave") {
            for (int i = 0; i < 10; ++i) {
                float a0 = 2 * kPi * i / 10, a1 = 2 * kPi * (i + 1) / 10;
                B.cyl(p, -1, {std::cos(a0) * 0.08f * s, 0.5f * s + std::sin(a0) * 0.08f * s, 0}, {std::cos(a1) * 0.08f * s, 0.5f * s + std::sin(a1) * 0.08f * s, 0}, 0.02f * s, 0.02f * s, 5);
            }
            B.cyl(p, -1, {0, 0.42f * s, 0}, {0, 0.05f * s, 0}, 0.025f * s, 0.025f * s, 6);
            B.box(p, -1, {0.05f * s, 0.08f * s, 0}, {0.08f * s, 0.04f * s, 0.03f * s});
            B.box(p, -1, {0.04f * s, 0.16f * s, 0}, {0.06f * s, 0.04f * s, 0.03f * s});
        }
    }
    B.F = Frame();
    std::string role = C.spec.getStr("papel");
    if (role == "item" || k == "moeda" || k == "cristal" || k == "pocao" || k == "chave") C.flags.push_back("giro");
}

// ------------------------------------------------------------------ biblioteca de animações

struct V3 { float x, y, z; };

struct AnimMaker {
    SModel& m;
    SAnim a;
    const std::map<std::string, V3>* base = nullptr;   // pose base por osso (graus)
    AnimMaker(SModel& mm, const char* name) : m(mm) { a.name = name; }
    void rot(const std::string& bone, std::vector<float> t, std::vector<V3> deg) {
        int b = m.findBone(bone);
        if (b < 0) return;
        V3 o{0, 0, 0};
        if (base) { auto it = base->find(bone); if (it != base->end()) o = it->second; }
        SChan c; c.bone = b; c.path = 1; c.times = t;
        for (auto& d : deg) {
            float q[4];
            quatFromEuler(d.x + o.x, d.y + o.y, d.z + o.z, q);
            c.values.insert(c.values.end(), q, q + 4);
        }
        a.ch.push_back(c);
    }
    void pos(const std::string& bone, std::vector<float> t, std::vector<V3> off) {
        int b = m.findBone(bone);
        if (b < 0) return;
        const SBone& B = m.bones[(size_t)b];
        Vec3 local = B.parent >= 0 ? B.world - m.bones[(size_t)B.parent].world : B.world;
        SChan c; c.bone = b; c.path = 0; c.times = t;
        for (auto& d : off) { c.values.push_back(local.x + d.x); c.values.push_back(local.y + d.y); c.values.push_back(local.z + d.z); }
        a.ch.push_back(c);
    }
    void scl(const std::string& bone, std::vector<float> t, std::vector<V3> sc) {
        int b = bone.empty() ? -1 : m.findBone(bone);
        if (b < 0 && !bone.empty()) return;
        SChan c; c.bone = b; c.path = 2; c.times = t;
        for (auto& d : sc) { c.values.push_back(d.x); c.values.push_back(d.y); c.values.push_back(d.z); }
        a.ch.push_back(c);
    }
    bool has(const std::string& bone) const {
        int b = m.findBone(bone);
        for (auto& c : a.ch) if (c.bone == b && c.path == 1) return true;
        return false;
    }
    void finish() {
        if (base)
            for (auto& kv : *base)
                if (!has(kv.first)) rot(kv.first, {0, 1}, {{0, 0, 0}, {0, 0, 0}});
        if (!a.ch.empty()) m.anims.push_back(a);
    }
};

std::vector<V3> xs(std::initializer_list<float> v, float k = 1) { std::vector<V3> r; for (float f : v) r.push_back({f * k, 0, 0}); return r; }
std::vector<V3> ys(std::initializer_list<float> v, float k = 1) { std::vector<V3> r; for (float f : v) r.push_back({0, f * k, 0}); return r; }
std::vector<V3> zs(std::initializer_list<float> v, float k = 1) { std::vector<V3> r; for (float f : v) r.push_back({0, 0, f * k}); return r; }
std::vector<V3> dy(std::initializer_list<float> v) { std::vector<V3> r; for (float f : v) r.push_back({0, f, 0}); return r; }

void wings(AnimMaker& A, float period, float amp, float lo) {
    std::vector<float> t = {0, period * 0.5f, period};
    A.rot("Wing.L", t, zs({amp, lo, amp}));
    A.rot("Wing.R", t, zs({-amp, -lo, -amp}));
}

void humanoidAnims(SModel& m, const std::vector<std::string>& flags) {
    bool zombie = std::find(flags.begin(), flags.end(), "zumbi") != flags.end();
    bool hasWings = std::find(flags.begin(), flags.end(), "asas") != flags.end();
    std::map<std::string, V3> base;
    if (zombie) { base["UpperArm.L"] = {-80, 0, 0}; base["UpperArm.R"] = {-80, 0, 0}; }
    float hipY = m.bones[0].world.y, H = std::max(0.3f, hipY * 2.1f);
    float u = H / 1.8f;   // escala dos deslocamentos
    {
        AnimMaker A(m, "Idle"); A.base = &base;
        std::vector<float> t = {0, 1, 2};
        A.rot("Chest", t, xs({0, 3, 0}));
        A.rot("Head", {0, 0.5f, 1.5f, 2}, ys({0, 6, -6, 0}));
        A.pos("Hips", t, dy({0, -0.012f * u, 0}));
        A.rot("UpperArm.L", t, zs({4, 7, 4}));
        A.rot("UpperArm.R", t, zs({-4, -7, -4}));
        A.rot("Tail", t, ys({-12, 12, -12}));
        if (hasWings) wings(A, 2, 15, -5);
        A.finish();
    }
    auto walk = [&](const char* name, float T, float leg, float knee, float arm, float elbow, float lean, float bob) {
        AnimMaker A(m, name); A.base = &base;
        std::vector<float> t = {0, T * 0.25f, T * 0.5f, T * 0.75f, T};
        A.rot("UpperLeg.L", t, xs({-leg, 0, leg, 0, -leg}));
        A.rot("UpperLeg.R", t, xs({leg, 0, -leg, 0, leg}));
        A.rot("LowerLeg.L", t, xs({5, 8, 12, knee, 5}));
        A.rot("LowerLeg.R", t, xs({12, knee, 5, 8, 12}));
        if (!zombie) {
            A.rot("UpperArm.L", t, xs({arm, 0, -arm, 0, arm}));
            A.rot("UpperArm.R", t, xs({-arm, 0, arm, 0, -arm}));
        }
        A.rot("LowerArm.L", t, xs({-elbow, -elbow, -elbow, -elbow, -elbow}));
        A.rot("LowerArm.R", t, xs({-elbow, -elbow, -elbow, -elbow, -elbow}));
        A.rot("Spine", t, {{lean, 4, 0}, {lean, 0, 0}, {lean, -4, 0}, {lean, 0, 0}, {lean, 4, 0}});
        A.pos("Hips", t, dy({0, bob * u, 0, bob * u, 0}));
        A.rot("Tail", t, ys({-15, 15, -15, 15, -15}));
        if (hasWings) wings(A, T, 20, -10);
        A.finish();
    };
    walk("Walk", 1.0f, 28, 40, 24, 12, 3, 0.03f);
    walk("Run", 0.62f, 45, 75, 50, 70, 14, 0.06f);
    {
        AnimMaker A(m, "Jump"); A.base = &base;
        std::vector<float> t = {0, 0.15f, 0.4f, 0.8f};
        A.pos("Hips", t, dy({0, -0.12f * u, 0.05f * u, 0}));
        A.rot("UpperLeg.L", t, xs({0, -50, -25, 0}));
        A.rot("UpperLeg.R", t, xs({0, -50, -10, 0}));
        A.rot("LowerLeg.L", t, xs({0, 80, 45, 0}));
        A.rot("LowerLeg.R", t, xs({0, 80, 25, 0}));
        A.rot("UpperArm.L", t, {{0, 0, 0}, {25, 0, 10}, {-150, 0, 20}, {0, 0, 0}});
        A.rot("UpperArm.R", t, {{0, 0, 0}, {25, 0, -10}, {-150, 0, -20}, {0, 0, 0}});
        A.rot("Spine", t, xs({0, 15, -5, 0}));
        if (hasWings) wings(A, 0.8f, 50, -30);
        A.finish();
    }
    {
        AnimMaker A(m, "Attack"); A.base = &base;
        std::vector<float> t = {0, 0.15f, 0.3f, 0.5f};
        A.rot("UpperArm.R", t, {{0, 0, 0}, {-160, 0, -10}, {-40, 0, 5}, {0, 0, 0}});
        A.rot("LowerArm.R", t, xs({0, -35, -5, 0}));
        A.rot("Chest", t, ys({0, 22, -28, 0}));
        A.rot("Spine", t, xs({0, -6, 14, 0}));
        A.rot("UpperLeg.L", t, xs({0, 0, -25, 0}));
        A.rot("LowerLeg.L", t, xs({0, 0, 25, 0}));
        A.pos("Hips", t, {{0, 0, 0}, {0, 0, -0.02f * u}, {0, -0.04f * u, 0.06f * u}, {0, 0, 0}});
        A.finish();
    }
    {
        AnimMaker A(m, "Defend"); A.base = &base;
        std::vector<float> t = {0, 0.15f, 0.6f};
        A.rot("UpperArm.L", t, {{0, 0, 0}, {-75, -30, 0}, {-75, -30, 0}});
        A.rot("LowerArm.L", t, xs({0, -55, -55}));
        A.rot("UpperArm.R", t, xs({0, -25, -25}));
        A.rot("UpperLeg.L", t, xs({0, -18, -18}));
        A.rot("UpperLeg.R", t, xs({0, -10, -10}));
        A.rot("LowerLeg.L", t, xs({0, 30, 30}));
        A.rot("LowerLeg.R", t, xs({0, 22, 22}));
        A.pos("Hips", t, dy({0, -0.06f * u, -0.06f * u}));
        A.rot("Spine", t, xs({0, 10, 10}));
        A.finish();
    }
    {
        AnimMaker A(m, "Hit"); A.base = &base;
        std::vector<float> t = {0, 0.1f, 0.4f};
        A.rot("Spine", t, xs({0, -20, 0}));
        A.rot("Head", t, xs({0, -18, 0}));
        A.rot("UpperArm.L", t, zs({0, 25, 0}));
        A.rot("UpperArm.R", t, zs({0, -25, 0}));
        A.pos("Hips", t, {{0, 0, 0}, {0, 0, -0.06f * u}, {0, 0, 0}});
        A.finish();
    }
    {
        AnimMaker A(m, "Die"); A.base = &base;
        std::vector<float> t = {0, 0.3f, 0.9f, 1.2f};
        float lie = 0.16f * u;   // cai de lado: compacto visto de perfil (spritesheet)
        A.rot("Hips", t, {{0, 0, 0}, {-8, 0, -12}, {-5, 0, -80}, {0, 0, -90}});
        A.pos("Hips", t, dy({0, -0.08f * u, -(hipY - lie) * 0.8f, -(hipY - lie)}));
        A.rot("UpperLeg.L", t, xs({0, -10, -20, -25}));
        A.rot("LowerLeg.L", t, xs({0, 10, 35, 40}));
        A.rot("UpperArm.L", t, xs({0, -20, -50, -60}));
        A.rot("UpperArm.R", t, zs({0, -20, -10, 0}));
        A.rot("Head", t, zs({0, 0, 15, 20}));
        A.finish();
    }
    {
        AnimMaker A(m, "Special"); A.base = &base;
        std::vector<float> t = {0, 0.25f, 0.5f, 0.75f, 1.0f};
        A.rot("Hips", t, ys({0, 90, 180, 270, 360}));
        A.pos("Hips", t, dy({0, 0.15f * u, 0.25f * u, 0.15f * u, 0}));
        A.rot("UpperArm.L", t, zs({0, 80, 80, 80, 0}));
        A.rot("UpperArm.R", t, zs({0, -80, -80, -80, 0}));
        A.rot("UpperLeg.L", t, xs({0, -30, -30, -30, 0}));
        A.rot("LowerLeg.L", t, xs({0, 50, 50, 50, 0}));
        A.finish();
    }
    {
        AnimMaker A(m, "Climb"); A.base = &base;
        std::vector<float> t = {0, 0.4f, 0.8f};
        A.rot("UpperArm.L", t, xs({-160, -100, -160}));
        A.rot("UpperArm.R", t, xs({-100, -160, -100}));
        A.rot("LowerArm.L", t, xs({-10, -50, -10}));
        A.rot("LowerArm.R", t, xs({-50, -10, -50}));
        A.rot("UpperLeg.L", t, xs({-50, -10, -50}));
        A.rot("UpperLeg.R", t, xs({-10, -50, -10}));
        A.rot("LowerLeg.L", t, xs({60, 20, 60}));
        A.rot("LowerLeg.R", t, xs({20, 60, 20}));
        A.finish();
    }
}

void quadrupedAnims(SModel& m, const std::vector<std::string>& flags) {
    bool hasWings = std::find(flags.begin(), flags.end(), "asas") != flags.end();
    float bodyY = m.bones[0].world.y, u = std::max(0.2f, bodyY);
    {
        AnimMaker A(m, "Idle");
        std::vector<float> t = {0, 1, 2};
        A.pos("Root", t, dy({0, -0.015f * u, 0}));
        A.rot("Head", {0, 0.6f, 1.4f, 2}, {{0, 0, 0}, {6, 10, 0}, {6, -10, 0}, {0, 0, 0}});
        A.rot("Tail", t, ys({-15, 15, -15}));
        if (hasWings) wings(A, 2, 10, -5);
        A.finish();
    }
    {
        AnimMaker A(m, "Walk");
        float T = 1.0f;
        std::vector<float> t = {0, T * 0.25f, T * 0.5f, T * 0.75f, T};
        A.rot("Leg.FL", t, xs({-25, 0, 25, 0, -25}));
        A.rot("Leg.BR", t, xs({-25, 0, 25, 0, -25}));
        A.rot("Leg.FR", t, xs({25, 0, -25, 0, 25}));
        A.rot("Leg.BL", t, xs({25, 0, -25, 0, 25}));
        A.pos("Root", t, dy({0, 0.025f * u, 0, 0.025f * u, 0}));
        A.rot("Head", t, xs({0, 4, 0, 4, 0}));
        A.rot("Tail", t, ys({-12, 12, -12, 12, -12}));
        if (hasWings) wings(A, T, 15, -5);
        A.finish();
    }
    {
        AnimMaker A(m, "Run");
        float T = 0.5f;
        std::vector<float> t = {0, T * 0.25f, T * 0.5f, T * 0.75f, T};
        A.rot("Leg.FL", t, xs({-45, -10, 40, 10, -45}));
        A.rot("Leg.FR", t, xs({-35, 0, 45, 0, -35}));
        A.rot("Leg.BL", t, xs({40, 10, -45, -10, 40}));
        A.rot("Leg.BR", t, xs({45, 0, -35, 0, 45}));
        A.rot("Root", t, xs({-6, 0, 6, 0, -6}));
        A.pos("Root", t, dy({0, 0.08f * u, 0, 0.08f * u, 0}));
        A.rot("Tail", t, xs({-20, 0, 20, 0, -20}));
        if (hasWings) wings(A, T, 30, -15);
        A.finish();
    }
    {
        AnimMaker A(m, "Jump");
        std::vector<float> t = {0, 0.15f, 0.45f, 0.8f};
        A.pos("Root", t, dy({0, -0.06f * u, 0.45f * u, 0}));
        A.rot("Root", t, xs({0, 8, -10, 0}));
        A.rot("Leg.FL", t, xs({0, 20, -55, 0}));
        A.rot("Leg.FR", t, xs({0, 20, -55, 0}));
        A.rot("Leg.BL", t, xs({0, -20, 45, 0}));
        A.rot("Leg.BR", t, xs({0, -20, 45, 0}));
        if (hasWings) wings(A, 0.8f, 55, -35);
        A.finish();
    }
    {
        AnimMaker A(m, "Attack");
        std::vector<float> t = {0, 0.15f, 0.3f, 0.5f};
        A.rot("Head", t, xs({0, -22, 28, 0}));
        A.rot("Root", t, xs({0, -8, 6, 0}));
        A.pos("Root", t, {{0, 0, 0}, {0, 0.02f * u, -0.06f * u}, {0, -0.02f * u, 0.2f * u}, {0, 0, 0}});
        A.rot("Leg.FL", t, xs({0, -30, 15, 0}));
        A.rot("Leg.FR", t, xs({0, -20, 20, 0}));
        A.finish();
    }
    {
        AnimMaker A(m, "Defend");
        std::vector<float> t = {0, 0.15f, 0.6f};
        A.pos("Root", t, dy({0, -0.08f * u, -0.08f * u}));
        A.rot("Head", t, xs({0, 18, 18}));
        A.rot("Leg.FL", t, xs({0, -15, -15}));
        A.rot("Leg.FR", t, xs({0, -15, -15}));
        A.rot("Tail", t, xs({0, 30, 30}));
        A.finish();
    }
    {
        AnimMaker A(m, "Hit");
        std::vector<float> t = {0, 0.1f, 0.4f};
        A.rot("Root", t, zs({0, 12, 0}));
        A.rot("Head", t, xs({0, -18, 0}));
        A.pos("Root", t, {{0, 0, 0}, {0, 0, -0.08f * u}, {0, 0, 0}});
        A.finish();
    }
    {
        AnimMaker A(m, "Die");
        std::vector<float> t = {0, 0.3f, 0.9f, 1.2f};
        float r = 0;
        for (auto& p : m.prims) for (auto& v : p.p) r = std::max(r, std::fabs(v.x));
        A.rot("Root", t, zs({0, 15, 80, 90}));
        A.pos("Root", t, dy({0, -0.05f * u, -(bodyY - r * 0.8f) * 0.9f, -(bodyY - r * 0.8f)}));
        A.rot("Head", t, xs({0, -10, 15, 20}));
        A.rot("Tail", t, ys({0, 10, 20, 20}));
        A.finish();
    }
    {
        AnimMaker A(m, "Special");
        std::vector<float> t = {0, 0.3f, 0.5f, 0.7f, 1.0f};
        A.rot("Root", t, xs({0, -35, -35, -35, 0}));
        A.pos("Root", t, dy({0, 0.12f * u, 0.12f * u, 0.12f * u, 0}));
        A.rot("Leg.FL", t, xs({0, -60, -20, -60, 0}));
        A.rot("Leg.FR", t, xs({0, -20, -60, -20, 0}));
        A.rot("Head", t, xs({0, -25, -30, -25, 0}));
        if (hasWings) wings(A, 1.0f, 60, -40);
        A.finish();
    }
}

void spiderAnims(SModel& m) {
    auto legs = [&](AnimMaker& A, std::vector<float> t, float swing, float lift) {
        for (int side = 0; side < 2; ++side)
            for (int i = 1; i <= 4; ++i) {
                std::string n = std::string("Leg.") + (side == 0 ? "L" : "R") + std::to_string(i);
                bool grp = ((i + side) % 2) == 0;
                float sg = side == 0 ? 1.f : -1.f, ph = grp ? 1.f : -1.f;
                std::vector<V3> v;
                for (size_t k = 0; k < t.size(); ++k) {
                    float c = (k % 4 == 0) ? 1.f : (k % 4 == 2) ? -1.f : 0.f;
                    float up = (k % 4 == (grp ? 1u : 3u)) ? lift : 0.f;
                    v.push_back({0, swing * c * ph, sg * up});
                }
                A.rot(n, t, v);
            }
    };
    { AnimMaker A(m, "Idle"); A.pos("Root", {0, 1, 2}, dy({0, -0.01f, 0})); A.rot("Head", {0, 1, 2}, ys({-5, 5, -5})); A.finish(); }
    { AnimMaker A(m, "Walk"); legs(A, {0, 0.15f, 0.3f, 0.45f, 0.6f}, 14, 20); A.pos("Root", {0, 0.3f, 0.6f}, dy({0, 0.01f, 0})); A.finish(); }
    { AnimMaker A(m, "Run"); legs(A, {0, 0.08f, 0.16f, 0.24f, 0.32f}, 20, 28); A.finish(); }
    {
        AnimMaker A(m, "Jump");
        std::vector<float> t = {0, 0.15f, 0.45f, 0.8f};
        A.pos("Root", t, dy({0, -0.08f, 0.35f, 0}));
        for (int i = 1; i <= 4; ++i) { A.rot("Leg.L" + std::to_string(i), t, zs({0, -20, 30, 0})); A.rot("Leg.R" + std::to_string(i), t, zs({0, 20, -30, 0})); }
        A.finish();
    }
    {
        AnimMaker A(m, "Attack");
        std::vector<float> t = {0, 0.15f, 0.3f, 0.5f};
        A.rot("Leg.L1", t, {{0, 0, 0}, {0, -20, 55}, {0, 10, 5}, {0, 0, 0}});
        A.rot("Leg.R1", t, {{0, 0, 0}, {0, 20, -55}, {0, -10, -5}, {0, 0, 0}});
        A.rot("Root", t, xs({0, -15, 10, 0}));
        A.pos("Root", t, {{0, 0, 0}, {0, 0.05f, -0.05f}, {0, 0, 0.15f}, {0, 0, 0}});
        A.finish();
    }
    { AnimMaker A(m, "Defend"); std::vector<float> t = {0, 0.15f, 0.6f}; A.pos("Root", t, dy({0, -0.08f, -0.08f})); A.rot("Leg.L1", t, zs({0, 40, 40})); A.rot("Leg.R1", t, zs({0, -40, -40})); A.finish(); }
    { AnimMaker A(m, "Hit"); std::vector<float> t = {0, 0.1f, 0.4f}; A.rot("Root", t, xs({0, -15, 0})); A.pos("Root", t, {{0, 0, 0}, {0, 0, -0.06f}, {0, 0, 0}}); A.finish(); }
    {
        AnimMaker A(m, "Die");
        std::vector<float> t = {0, 0.4f, 1.0f};
        A.pos("Root", t, dy({0, -0.1f, -0.2f}));
        for (int i = 1; i <= 4; ++i) { A.rot("Leg.L" + std::to_string(i), t, zs({0, 40, 70})); A.rot("Leg.R" + std::to_string(i), t, zs({0, -40, -70})); }
        A.finish();
    }
    { AnimMaker A(m, "Special"); std::vector<float> t = {0, 0.25f, 0.5f, 0.75f, 1}; A.rot("Root", t, ys({0, 90, 180, 270, 360})); A.finish(); }
}

void slimeAnims(SModel& m) {
    { AnimMaker A(m, "Idle"); A.scl("Body", {0, 0.75f, 1.5f}, {{1, 1, 1}, {1.06f, 0.92f, 1.06f}, {1, 1, 1}}); A.finish(); }
    auto hop = [&](const char* n, float T, float h) {
        AnimMaker A(m, n);
        std::vector<float> t = {0, T * 0.2f, T * 0.5f, T * 0.8f, T};
        A.scl("Body", t, {{1.15f, 0.8f, 1.15f}, {0.9f, 1.2f, 0.9f}, {0.95f, 1.08f, 0.95f}, {1.2f, 0.75f, 1.2f}, {1.15f, 0.8f, 1.15f}});
        A.pos("Body", t, dy({0, h * 0.5f, h, 0.02f, 0}));
        A.finish();
    };
    hop("Walk", 0.8f, 0.15f);
    hop("Run", 0.5f, 0.2f);
    hop("Jump", 0.9f, 0.6f);
    {
        AnimMaker A(m, "Attack");
        std::vector<float> t = {0, 0.15f, 0.3f, 0.5f};
        A.scl("Body", t, {{1, 1, 1}, {1.2f, 0.8f, 0.9f}, {0.85f, 0.9f, 1.5f}, {1, 1, 1}});
        A.pos("Body", t, {{0, 0, 0}, {0, 0, -0.05f}, {0, 0.05f, 0.25f}, {0, 0, 0}});
        A.finish();
    }
    { AnimMaker A(m, "Defend"); A.scl("Body", {0, 0.15f, 0.6f}, {{1, 1, 1}, {1.25f, 0.7f, 1.25f}, {1.25f, 0.7f, 1.25f}}); A.finish(); }
    { AnimMaker A(m, "Hit"); A.scl("Body", {0, 0.1f, 0.25f, 0.4f}, {{1, 1, 1}, {1.3f, 0.7f, 1.3f}, {0.9f, 1.1f, 0.9f}, {1, 1, 1}}); A.finish(); }
    { AnimMaker A(m, "Die"); A.scl("Body", {0, 0.3f, 1.0f}, {{1, 1, 1}, {1.3f, 0.6f, 1.3f}, {1.6f, 0.08f, 1.6f}}); A.finish(); }
    { AnimMaker A(m, "Special"); std::vector<float> t = {0, 0.25f, 0.5f, 0.75f, 1}; A.rot("Body", t, ys({0, 90, 180, 270, 360})); A.scl("Body", t, {{1, 1, 1}, {0.8f, 1.3f, 0.8f}, {1, 1, 1}, {0.8f, 1.3f, 0.8f}, {1, 1, 1}}); A.finish(); }
}

void flyerAnims(SModel& m) {
    float y = m.bones[0].world.y;
    { AnimMaker A(m, "Idle"); wings(A, 0.5f, 40, -30); A.pos("Root", {0, 0.25f, 0.5f}, dy({0, 0.04f, 0})); A.finish(); }
    { AnimMaker A(m, "Walk"); wings(A, 0.35f, 45, -35); A.rot("Root", {0, 1}, xs({10, 10})); A.pos("Root", {0, 0.175f, 0.35f}, dy({0, 0.05f, 0})); A.finish(); }
    { AnimMaker A(m, "Run"); wings(A, 0.25f, 50, -40); A.rot("Root", {0, 1}, xs({20, 20})); A.finish(); }
    { AnimMaker A(m, "Jump"); wings(A, 0.3f, 55, -40); A.pos("Root", {0, 0.4f, 0.8f}, dy({0, 0.25f, 0})); A.finish(); }
    {
        AnimMaker A(m, "Attack");
        std::vector<float> t = {0, 0.15f, 0.3f, 0.5f};
        A.rot("Root", t, xs({0, -20, 35, 0}));
        A.pos("Root", t, {{0, 0, 0}, {0, 0.08f, -0.05f}, {0, -0.12f, 0.25f}, {0, 0, 0}});
        A.rot("Wing.L", t, zs({30, 60, -40, 30}));
        A.rot("Wing.R", t, zs({-30, -60, 40, -30}));
        A.finish();
    }
    { AnimMaker A(m, "Defend"); std::vector<float> t = {0, 0.15f, 0.6f}; A.rot("Wing.L", t, {{0, 0, 0}, {0, -70, 20}, {0, -70, 20}}); A.rot("Wing.R", t, {{0, 0, 0}, {0, 70, -20}, {0, 70, -20}}); A.finish(); }
    { AnimMaker A(m, "Hit"); std::vector<float> t = {0, 0.1f, 0.4f}; A.rot("Root", t, zs({0, 25, 0})); wings(A, 0.4f, 20, -20); A.finish(); }
    {
        AnimMaker A(m, "Die");
        std::vector<float> t = {0, 0.4f, 1.0f};
        A.pos("Root", t, dy({0, -y * 0.5f, -y + 0.1f}));
        A.rot("Root", t, zs({0, 60, 90}));
        A.rot("Wing.L", t, zs({0, -40, -60}));
        A.rot("Wing.R", t, zs({0, 40, 60}));
        A.finish();
    }
    { AnimMaker A(m, "Special"); std::vector<float> t = {0, 0.25f, 0.5f, 0.75f, 1}; A.rot("Root", t, ys({0, 90, 180, 270, 360})); wings(A, 0.25f, 50, -40); A.finish(); }
}

} // namespace

// ------------------------------------------------------------------ API interna

namespace studio {

void quatFromEuler(float xDeg, float yDeg, float zDeg, float q[4]) {
    float hx = xDeg * kPi / 360.f, hy = yDeg * kPi / 360.f, hz = zDeg * kPi / 360.f;
    float qx[4] = {std::sin(hx), 0, 0, std::cos(hx)}, qy[4] = {0, std::sin(hy), 0, std::cos(hy)}, qz[4] = {0, 0, std::sin(hz), std::cos(hz)};
    auto mulq = [](const float* a, const float* b, float* o) {
        o[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
        o[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
        o[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
        o[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    };
    float t[4];
    mulq(qz, qy, t);
    mulq(t, qx, q);
}

void addLibraryAnims(SModel& m, const std::string& family, const std::vector<std::string>& flags) {
    if (family == "humanoide") humanoidAnims(m, flags);
    else if (family == "quadrupede") quadrupedAnims(m, flags);
    else if (family == "aranha") spiderAnims(m);
    else if (family == "gosma") slimeAnims(m);
    else if (family == "voador") flyerAnims(m);
    else if (family == "arvore") {
        { AnimMaker A(m, "Idle"); std::vector<float> t = {0, 1.5f, 3}; A.rot("Trunk", t, zs({-1.5f, 1.5f, -1.5f})); A.rot("Crown", t, {{-2, 0, -3}, {2, 0, 3}, {-2, 0, -3}}); A.finish(); }
        { AnimMaker A(m, "Hit"); std::vector<float> t = {0, 0.08f, 0.2f, 0.32f, 0.45f}; A.rot("Crown", t, zs({0, 8, -6, 3, 0})); A.finish(); }
    } else if (std::find(flags.begin(), flags.end(), "giro") != flags.end()) {
        AnimMaker A(m, "Idle");
        SChan c; c.bone = -1; c.path = 1; c.times = {0, 0.5f, 1.0f, 1.5f, 2.0f};
        for (float a : {0.f, 90.f, 180.f, 270.f, 360.f}) { float q[4]; quatFromEuler(0, a, 0, q); c.values.insert(c.values.end(), q, q + 4); }
        A.a.ch.push_back(c);
        A.finish();
    }
}

std::vector<uint8_t> encodePng(int w, int h, const uint8_t* rgba) {
    std::vector<uint8_t> out;
    stbi_write_png_to_func([](void* ctx, void* data, int size) {
        auto* v = (std::vector<uint8_t>*)ctx;
        v->insert(v->end(), (uint8_t*)data, (uint8_t*)data + size);
    }, &out, w, h, 4, rgba, w * 4);
    return out;
}

std::vector<uint8_t> writeGlb(const SModel& m) {
    std::vector<uint8_t> bin;
    Json views = Json::array(), accs = Json::array();
    auto align = [&]() { while (bin.size() % 4) bin.push_back(0); };
    auto view = [&](const void* data, size_t len, int target) {
        align();
        Json v = Json::object();
        v["buffer"] = 0; v["byteOffset"] = (int64_t)bin.size(); v["byteLength"] = (int64_t)len;
        if (target) v["target"] = target;
        bin.insert(bin.end(), (const uint8_t*)data, (const uint8_t*)data + len);
        views.push(v);
        return (int)views.size() - 1;
    };
    auto accF = [&](const std::vector<float>& f, int comps, const char* type, int target, bool minmax) {
        int v = view(f.data(), f.size() * 4, target);
        Json a = Json::object();
        a["bufferView"] = v; a["componentType"] = 5126; a["count"] = (int64_t)(f.size() / (size_t)comps); a["type"] = type;
        if (minmax && !f.empty()) {
            Json mn = Json::array(), mx = Json::array();
            for (int c = 0; c < comps; ++c) {
                float lo = f[(size_t)c], hi = f[(size_t)c];
                for (size_t i = (size_t)c; i < f.size(); i += (size_t)comps) { lo = std::min(lo, f[i]); hi = std::max(hi, f[i]); }
                mn.push(lo); mx.push(hi);
            }
            a["min"] = mn; a["max"] = mx;
        }
        accs.push(a);
        return (int)accs.size() - 1;
    };
    bool skinned = !m.bones.empty();
    // materiais e imagens
    Json mats = Json::array(), images = Json::array(), textures = Json::array();
    for (auto& s : m.mats) {
        Json mt = Json::object();
        mt["name"] = s.name;
        Json pbr = Json::object();
        Json bc = Json::array(); bc.push(s.color.r); bc.push(s.color.g); bc.push(s.color.b); bc.push(s.color.a);
        pbr["baseColorFactor"] = bc;
        pbr["metallicFactor"] = s.metallic; pbr["roughnessFactor"] = s.roughness;
        if (!s.image.empty()) {
            Json img = Json::object();
            img["bufferView"] = view(s.image.data(), s.image.size(), 0);
            img["mimeType"] = s.mime;
            images.push(img);
            Json tx = Json::object(); tx["source"] = (int)images.size() - 1; tx["sampler"] = 0;
            textures.push(tx);
            Json ti = Json::object(); ti["index"] = (int)textures.size() - 1;
            pbr["baseColorTexture"] = ti;
        }
        mt["pbrMetallicRoughness"] = pbr;
        if (s.emissive.r + s.emissive.g + s.emissive.b > 0.001f) {
            Json e = Json::array(); e.push(s.emissive.r); e.push(s.emissive.g); e.push(s.emissive.b);
            mt["emissiveFactor"] = e;
        }
        if (s.color.a < 0.999f) mt["alphaMode"] = "BLEND";
        mats.push(mt);
    }
    if (mats.size() == 0) { Json mt = Json::object(); mt["name"] = "padrao"; mats.push(mt); }
    Json prims = Json::array();
    for (auto& p : m.prims) {
        if (p.p.empty()) continue;
        std::vector<float> pos, nrm;
        for (auto& v : p.p) { pos.push_back(v.x); pos.push_back(v.y); pos.push_back(v.z); }
        for (auto& v : p.n) { Vec3 n = v.normalized(); nrm.push_back(n.x); nrm.push_back(n.y); nrm.push_back(n.z); }
        Json at = Json::object();
        at["POSITION"] = accF(pos, 3, "VEC3", 34962, true);
        at["NORMAL"] = accF(nrm, 3, "VEC3", 34962, false);
        if (p.uv.size() == p.p.size() * 2) at["TEXCOORD_0"] = accF(p.uv, 2, "VEC2", 34962, false);
        if (skinned) {
            int v = view(p.j.data(), p.j.size(), 34962);
            Json a = Json::object();
            a["bufferView"] = v; a["componentType"] = 5121; a["count"] = (int64_t)(p.j.size() / 4); a["type"] = "VEC4";
            accs.push(a);
            at["JOINTS_0"] = (int)accs.size() - 1;
            at["WEIGHTS_0"] = accF(p.w, 4, "VEC4", 34962, false);
        }
        Json pr = Json::object();
        pr["attributes"] = at;
        pr["material"] = p.mat >= 0 && p.mat < (int)m.mats.size() ? p.mat : 0;
        prims.push(pr);
    }
    Json mesh = Json::object(); mesh["name"] = m.name; mesh["primitives"] = prims;
    Json meshes = Json::array(); meshes.push(mesh);
    Json nodes = Json::array(), sceneNodes = Json::array();
    Json n0 = Json::object(); n0["name"] = m.name.empty() ? "Modelo" : m.name; n0["mesh"] = 0;
    if (skinned) n0["skin"] = 0;
    nodes.push(n0);
    sceneNodes.push(0);
    Json skins = Json::array();
    if (skinned) {
        std::vector<Json> kids(m.bones.size(), Json::array());
        for (size_t i = 0; i < m.bones.size(); ++i) if (m.bones[i].parent >= 0) kids[(size_t)m.bones[i].parent].push((int)i + 1);
        std::vector<float> ibm;
        Json joints = Json::array();
        // matrizes de repouso globais (posição + rotação de repouso acumulada)
        std::vector<Mat4> world(m.bones.size());
        for (size_t i = 0; i < m.bones.size(); ++i) {
            const SBone& b = m.bones[i];
            Vec3 lt = b.parent >= 0 ? b.world - m.bones[(size_t)b.parent].world : b.world;
            if (b.parent >= 0) {   // translação no sistema do pai (que pode ter rotação de repouso)
                const Mat4& P = world[(size_t)b.parent];
                Vec3 d = lt;
                lt = Vec3(P.m[0] * d.x + P.m[1] * d.y + P.m[2] * d.z, P.m[4] * d.x + P.m[5] * d.y + P.m[6] * d.z,
                          P.m[8] * d.x + P.m[9] * d.y + P.m[10] * d.z);
            }
            float x = b.rest[0], y = b.rest[1], z = b.rest[2], w = b.rest[3];
            Mat4 L = Mat4::identity();
            L.m[0] = 1 - 2 * (y * y + z * z); L.m[1] = 2 * (x * y + z * w); L.m[2] = 2 * (x * z - y * w);
            L.m[4] = 2 * (x * y - z * w); L.m[5] = 1 - 2 * (x * x + z * z); L.m[6] = 2 * (y * z + x * w);
            L.m[8] = 2 * (x * z + y * w); L.m[9] = 2 * (y * z - x * w); L.m[10] = 1 - 2 * (x * x + y * y);
            L.m[12] = lt.x; L.m[13] = lt.y; L.m[14] = lt.z;
            world[i] = b.parent >= 0 ? world[(size_t)b.parent] * L : L;
            Json n = Json::object();
            n["name"] = b.name;
            Json t = Json::array(); t.push(lt.x); t.push(lt.y); t.push(lt.z);
            n["translation"] = t;
            if (std::fabs(w - 1) > 1e-6f) { Json r = Json::array(); r.push(x); r.push(y); r.push(z); r.push(w); n["rotation"] = r; }
            if (kids[i].size()) n["children"] = kids[i];
            nodes.push(n);
            joints.push((int)i + 1);
            if (b.parent < 0) sceneNodes.push((int)i + 1);
        }
        for (auto& W : world) {
            // inversa de rotação+translação: R^T e -R^T t
            Mat4 inv = Mat4::identity();
            for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) inv.m[c * 4 + r] = W.m[r * 4 + c];
            for (int r = 0; r < 3; ++r) inv.m[12 + r] = -(inv.m[r] * W.m[12] + inv.m[4 + r] * W.m[13] + inv.m[8 + r] * W.m[14]);
            ibm.insert(ibm.end(), inv.m, inv.m + 16);
        }
        Json sk = Json::object();
        sk["joints"] = joints;
        sk["inverseBindMatrices"] = accF(ibm, 16, "MAT4", 0, false);
        sk["skeleton"] = 1;
        skins.push(sk);
    }
    Json anims = Json::array();
    for (auto& a : m.anims) {
        Json samplers = Json::array(), channels = Json::array();
        for (auto& c : a.ch) {
            if (c.times.empty()) continue;
            int comps = c.path == 1 ? 4 : 3;
            Json sm = Json::object();
            sm["input"] = accF(c.times, 1, "SCALAR", 0, true);
            sm["output"] = accF(c.values, comps, comps == 4 ? "VEC4" : "VEC3", 0, false);
            sm["interpolation"] = "LINEAR";
            samplers.push(sm);
            Json ch = Json::object(), tg = Json::object();
            ch["sampler"] = (int)samplers.size() - 1;
            tg["node"] = c.bone < 0 ? 0 : c.bone + 1;
            tg["path"] = c.path == 0 ? "translation" : c.path == 1 ? "rotation" : "scale";
            ch["target"] = tg;
            channels.push(ch);
        }
        if (channels.size() == 0) continue;
        Json an = Json::object(); an["name"] = a.name; an["samplers"] = samplers; an["channels"] = channels;
        anims.push(an);
    }
    align();
    Json doc = Json::object();
    Json asset = Json::object(); asset["version"] = "2.0"; asset["generator"] = "Motor Grafico - Estudio de Criacao";
    doc["asset"] = asset;
    doc["scene"] = 0;
    Json scene = Json::object(); scene["nodes"] = sceneNodes;
    Json scenes = Json::array(); scenes.push(scene);
    doc["scenes"] = scenes;
    doc["nodes"] = nodes;
    doc["meshes"] = meshes;
    doc["materials"] = mats;
    if (images.size()) {
        doc["images"] = images; doc["textures"] = textures;
        Json smp = Json::object(); smp["magFilter"] = 9729; smp["minFilter"] = 9987; smp["wrapS"] = 10497; smp["wrapT"] = 10497;
        Json smps = Json::array(); smps.push(smp);
        doc["samplers"] = smps;
    }
    if (skins.size()) doc["skins"] = skins;
    if (anims.size()) doc["animations"] = anims;
    doc["accessors"] = accs;
    doc["bufferViews"] = views;
    Json buf = Json::object(); buf["byteLength"] = (int64_t)bin.size();
    Json bufs = Json::array(); bufs.push(buf);
    doc["buffers"] = bufs;
    std::string js = doc.dump();
    while (js.size() % 4) js += ' ';
    std::vector<uint8_t> out;
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) out.push_back((uint8_t)(v >> (8 * i))); };
    u32(0x46546C67); u32(2); u32((uint32_t)(12 + 8 + js.size() + 8 + bin.size()));
    u32((uint32_t)js.size()); u32(0x4E4F534A);
    out.insert(out.end(), js.begin(), js.end());
    u32((uint32_t)bin.size()); u32(0x004E4942);
    out.insert(out.end(), bin.begin(), bin.end());
    return out;
}

} // namespace studio

// ------------------------------------------------------------------ API pública

Json studioCatalog() {
    Json c = Json::object();
    Json kinds = Json::array();
    for (auto& k : kKinds) {
        Json e = Json::object();
        e["id"] = k.id; e["nome"] = k.name; e["familia"] = k.family; e["papel"] = k.role;
        kinds.push(e);
    }
    c["tipos"] = kinds;
    Json styles = Json::array();
    for (const char* s : {"lowpoly", "cartoon", "realista", "pixel"}) styles.push(s);
    c["estilos"] = styles;
    Json colors = Json::array();
    for (auto& cw : kColors) {
        Json e = Json::object();
        std::string w = cw.words;
        e["nome"] = w.substr(0, w.find('|'));
        e["cor"] = cw.hex;
        colors.push(e);
    }
    c["cores"] = colors;
    Json acc = Json::array();
    for (const char* a : kAccOrder) acc.push(a);
    c["acessorios"] = acc;
    Json mats = Json::array();
    for (const char* m : {"tecido", "metal", "madeira", "pedra", "cristal", "organico"}) mats.push(m);
    c["materiais"] = mats;
    Json pads = Json::array();
    for (const char* p : {"liso", "listras", "xadrez", "escamas", "manchas"}) pads.push(p);
    c["padroes"] = pads;
    Json anims = Json::array();
    for (const char* a : {"Idle", "Walk", "Run", "Jump", "Attack", "Defend", "Hit", "Die", "Special", "Climb"}) anims.push(a);
    c["animacoes"] = anims;
    Json roles = Json::array();
    for (const char* r : {"jogador", "inimigo", "npc", "item", "cenario"}) roles.push(r);
    c["papeis"] = roles;
    return c;
}

Json studioPlan(const std::string& text, const std::string& mode, const std::string& style, int seed) {
    std::string f = fold(text);
    auto tk = tokens(f);
    // tipo: a primeira palavra conhecida no texto é o assunto
    const KindDef* kind = nullptr;
    int bestPos = 1 << 30;
    for (auto& k : kKinds) {
        int p = findWord(tk, f, k.words);
        if (p >= 0 && p < bestPos) { bestPos = p; kind = &k; }
    }
    Json spec = Json::object();
    spec["versaoFicha"] = 1;
    spec["pedido"] = text;
    bool guessed = kind == nullptr;
    if (!kind) kind = kindById("humano");
    spec["tipo"] = kind->id;
    spec["familia"] = kind->family;
    std::string m = mode == "2d" ? "2d" : "3d";
    spec["modo"] = m;
    std::string st = style;
    if (st.empty()) {
        if (findWord(tk, f, "pixel|pixelado|pixelada|retro|8 bits|16 bits|8-bit|16-bit") >= 0) st = "pixel";
        else if (findWord(tk, f, "cartoon|desenho|fofo|fofa|chibi|kawaii|infantil") >= 0) st = "cartoon";
        else if (findWord(tk, f, "realista|realismo|detalhado|detalhada") >= 0) st = "realista";
        else if (findWord(tk, f, "low poly|lowpoly|poligonal") >= 0) st = "lowpoly";
        else st = m == "2d" ? "cartoon" : "lowpoly";
    }
    spec["estilo"] = st;
    // papel
    std::string role = kind->role;
    if (findWord(tk, f, "inimigo|inimiga|monstro|chefe|chefao|vilao|vila") >= 0) role = "inimigo";
    else if (findWord(tk, f, "jogador|jogadora|protagonista|principal") >= 0) role = "jogador";
    else if (findWord(tk, f, "npc|aliado|aliada|ajudante") >= 0) role = "npc";
    else if (findWord(tk, f, "coletavel|item") >= 0) role = "item";
    else if (findWord(tk, f, "cenario|decoracao|enfeite") >= 0) role = "cenario";
    spec["papel"] = role;
    // cores
    Color c1 = hex(kind->c1, Color()), c2 = hex(kind->c2, Color()), skin = hex(kind->skin[0] ? kind->skin : "#f0c39a", Color());
    std::vector<std::pair<int, const ColorWord*>> found;
    for (auto& cw : kColors) { int p = findWord(tk, f, cw.words); if (p >= 0) found.push_back({p, &cw}); }
    std::sort(found.begin(), found.end(), [](const std::pair<int, const ColorWord*>& a, const std::pair<int, const ColorWord*>& b) { return a.first < b.first; });
    std::string material;
    if (!found.empty()) { c1 = hex(found[0].second->hex, c1); if (found[0].second->metal) material = "metal"; }
    if (found.size() > 1) c2 = hex(found[1].second->hex, c2);
    Color accent = Color(0.85f, 0.2f, 0.2f, 1);
    std::string elem;
    if (findWord(tk, f, "fogo|chamas|flamejante|lava|vulcanico|vulcanica|inferno") >= 0) { elem = "fogo"; accent = hex("#ff7a1a", accent); }
    else if (findWord(tk, f, "gelo|congelado|congelada|neve|glacial|inverno") >= 0) { elem = "gelo"; accent = hex("#8fe3ff", accent); if (found.empty()) c1 = hex("#b8e4f5", c1); }
    else if (findWord(tk, f, "veneno|venenoso|venenosa|toxico|toxica|acido") >= 0) { elem = "veneno"; accent = hex("#7dff3a", accent); }
    else if (findWord(tk, f, "sombra|sombrio|sombria|trevas|escuridao|maldito|maldita") >= 0) { elem = "sombra"; accent = hex("#a050ff", accent); if (found.empty()) c1 = hex("#2a2236", c1); }
    else if (findWord(tk, f, "sagrado|sagrada|luz|celestial|divino|divina|anjo") >= 0) { elem = "luz"; accent = hex("#ffe680", accent); }
    else if (findWord(tk, f, "eletrico|eletrica|raio|trovao|relampago") >= 0) { elem = "raio"; accent = hex("#5ad8ff", accent); }
    Json cores = Json::object();
    cores["principal"] = c1.toHex(); cores["secundaria"] = c2.toHex(); cores["pele"] = skin.toHex(); cores["detalhe"] = accent.toHex();
    spec["cores"] = cores;
    spec["elemento"] = elem;
    // proporções
    float alt = kind->height, larg = 1, cab = 1, bra = 1, per = 1;
    if (findWord(tk, f, "gigante|enorme|colossal|titan|chefe|chefao") >= 0) alt *= 1.5f;
    else if (findWord(tk, f, "grande") >= 0) alt *= 1.25f;
    if (findWord(tk, f, "pequeno|pequena|mini|filhote|bebe|minusculo|minuscula") >= 0) alt *= 0.65f;
    if (findWord(tk, f, "alto|alta") >= 0) per *= 1.15f;
    if (findWord(tk, f, "baixo|baixinho|baixinha|atarracado") >= 0) per *= 0.85f;
    if (findWord(tk, f, "gordo|gorda|forte|robusto|robusta|musculoso|musculosa|parrudo|corpulento") >= 0) larg *= 1.3f;
    if (findWord(tk, f, "magro|magra|esguio|esguia|fino|fina") >= 0) larg *= 0.8f;
    if (findWord(tk, f, "cabecudo|cabecuda|chibi") >= 0) cab *= 1.4f;
    Json pr = Json::object();
    pr["altura"] = alt; pr["largura"] = larg; pr["cabeca"] = cab; pr["bracos"] = bra; pr["pernas"] = per;
    spec["proporcoes"] = pr;
    // acessórios: os do tipo + os pedidos ("sem escudo" remove)
    std::vector<std::string> acc;
    {
        std::string d = kind->acc, cur;
        for (char ch : d + ",") { if (ch == ',') { if (!cur.empty()) acc.push_back(cur); cur.clear(); } else cur += ch; }
    }
    std::string fam = kind->family;
    bool canWear = fam == "humanoide" || fam == "quadrupede";
    if (canWear)
        for (auto& a : kAcc) {
            if (std::string(a.id) == kind->id) continue;
            int p = findWord(tk, f, a.words);
            if (p < 0 || p == bestPos) continue;
            bool sem = p > 0 && (tk[(size_t)p - 1] == "sem" || (p > 1 && tk[(size_t)p - 2] == "sem"));
            auto it = std::find(acc.begin(), acc.end(), a.id);
            if (sem) { if (it != acc.end()) acc.erase(it); }
            else if (it == acc.end()) {
                if (fam == "quadrupede" && std::string(a.id) != "asas" && std::string(a.id) != "chifres") continue;
                // uma arma só na mão direita
                const char* weapons[] = {"espada", "machado", "lanca", "cajado", "martelo", "adaga"};
                bool isW = false;
                for (const char* w : weapons) if (std::string(a.id) == w) isW = true;
                if (isW) for (const char* w : weapons) { auto j = std::find(acc.begin(), acc.end(), w); if (j != acc.end()) acc.erase(j); }
                acc.push_back(a.id);
            }
        }
    Json accJ = Json::array();
    for (auto& a : acc) accJ.push(a);
    spec["acessorios"] = accJ;
    if (material.empty()) {
        if (findWord(tk, f, "metal|metalico|metalica|aco|ferro|armadura|blindado|blindada") >= 0) material = "metal";
        else if (findWord(tk, f, "madeira") >= 0) material = "madeira";
        else if (findWord(tk, f, "pedra|rocha|granito") >= 0 && fam != "estatico") material = "pedra";
        else if (findWord(tk, f, "cristal|vidro") >= 0) material = "cristal";
        else if (std::string(kind->id) == "cavaleiro" || std::string(kind->id) == "robo") material = "metal";
        else material = fam == "humanoide" ? "tecido" : "organico";
    }
    spec["material"] = material;
    std::string pad = "liso";
    if (findWord(tk, f, "listrado|listrada|listras|zebrado") >= 0) pad = "listras";
    else if (findWord(tk, f, "xadrez|quadriculado|quadriculada") >= 0) pad = "xadrez";
    else if (findWord(tk, f, "escamas|escamoso|escamosa|reptil") >= 0) pad = "escamas";
    else if (findWord(tk, f, "manchas|manchado|manchada|malhado|malhada|pintado|pintada") >= 0) pad = "manchas";
    spec["padrao"] = pad;
    // nome: tipo + primeira cor/elemento como escrito
    std::string name = kind->name;
    if (guessed && !tk.empty()) name = "Personagem";
    if (!found.empty()) {   // adjetivo no gênero do nome ("Espada dourada", "Lobo dourado")
        std::string words = found[0].second->words, w1 = words.substr(0, words.find('|')), w2;
        size_t bar = words.find('|');
        if (bar != std::string::npos) w2 = words.substr(bar + 1, words.find('|', bar + 1) - bar - 1);
        bool fem = name.size() > 1 && name.back() == 'a';
        std::string w = w1;
        if (fem && !w2.empty() && w2.back() == 'a' && w2.compare(0, w1.size() - 1, w1, 0, w1.size() - 1) == 0) w = w2;
        name += " " + w;
    } else if (!elem.empty()) name += " de " + elem;
    spec["nome"] = name;
    spec["semente"] = seed >= 0 ? seed : (int)(hashStr(f) & 0x7fffffff);
    spec["qualidade"] = 1;
    spec["versao"] = 1;
    if (guessed) spec["aviso"] = "Não reconheci o tipo no pedido; comecei de um personagem. Troque o tipo na lista.";
    return studioNormalize(spec);
}

Json studioNormalize(const Json& in) {
    Json s = in.isObject() ? in : Json::object();
    const KindDef* k = kindById(s.getStr("tipo"));
    if (!k) { k = kindById("humano"); s["tipo"] = k->id; }
    s["familia"] = k->family;
    if (s.getStr("modo") != "2d") s["modo"] = "3d";
    std::string st = s.getStr("estilo");
    if (st != "lowpoly" && st != "cartoon" && st != "realista" && st != "pixel") s["estilo"] = s.getStr("modo") == "2d" ? "cartoon" : "lowpoly";
    std::string role = s.getStr("papel");
    if (role != "jogador" && role != "inimigo" && role != "npc" && role != "item" && role != "cenario") s["papel"] = k->role;
    Json cores = s.get("cores").isObject() ? s.get("cores") : Json::object();
    const char* defs[4][2] = {{"principal", k->c1}, {"secundaria", k->c2}, {"pele", k->skin[0] ? k->skin : "#f0c39a"}, {"detalhe", "#d93333"}};
    for (auto& d : defs) {
        std::string v = cores.getStr(d[0]);
        bool ok = v.size() == 7 && v[0] == '#';
        for (size_t i = 1; ok && i < v.size(); ++i) ok = std::isxdigit((unsigned char)v[i]) != 0;
        if (!ok) cores[d[0]] = d[1];
    }
    s["cores"] = cores;
    Json pr = s.get("proporcoes").isObject() ? s.get("proporcoes") : Json::object();
    for (const char* key : {"altura", "largura", "cabeca", "bracos", "pernas"}) {
        double v = pr.getNum(key, 1);
        if (!(v > 0)) v = 1;
        pr[key] = std::max(0.4, std::min(2.5, v));
    }
    s["proporcoes"] = pr;
    Json acc = Json::array();
    for (auto& a : s.get("acessorios").items()) {
        std::string id = a.str("");
        bool known = false;
        for (const char* o : kAccOrder) if (id == o) known = true;
        bool dup = false;
        for (auto& b : acc.items()) if (b.str("") == id) dup = true;
        if (known && !dup) acc.push(id);
    }
    s["acessorios"] = acc;
    std::string mat = s.getStr("material");
    if (mat != "tecido" && mat != "metal" && mat != "madeira" && mat != "pedra" && mat != "cristal" && mat != "organico") s["material"] = "tecido";
    std::string pad = s.getStr("padrao");
    if (pad != "liso" && pad != "listras" && pad != "xadrez" && pad != "escamas" && pad != "manchas") s["padrao"] = "liso";
    s["qualidade"] = std::max(0, std::min(2, s.getInt("qualidade", 1)));
    if (!s.get("semente").isNumber()) s["semente"] = (int)(hashStr(s.getStr("pedido", k->id)) & 0x7fffffff);
    if (s.getStr("nome").empty()) s["nome"] = k->name;
    if (!s.get("versao").isNumber()) s["versao"] = 1;
    s["versaoFicha"] = 1;
    return s;
}

Json studioVariant(const Json& spec) {
    Json s = studioNormalize(spec);
    uint32_t seed = (uint32_t)s.getInt("semente") * 1103515245u + 12345u;
    s["semente"] = (int)(seed & 0x7fffffff);
    s["versao"] = s.getInt("versao", 1) + 1;
    return s;
}

bool studioBuild(const Json& specIn, std::vector<uint8_t>& glb, Json& report, std::string& err) {
    Json spec = studioNormalize(specIn);
    SModel m;
    m.name = spec.getStr("nome");
    Builder B(m);
    int q = spec.getInt("qualidade", 1);
    std::string style = spec.getStr("estilo");
    B.segs = q == 0 ? 6 : q == 1 ? 9 : 13;
    if (style == "realista") B.segs += 3;
    if (style == "lowpoly" || style == "pixel") B.segs = std::min(B.segs, 8);
    B.flat = style == "lowpoly" || style == "pixel";
    Ctx C{spec, B, Look(), Rng((uint32_t)spec.getInt("semente") + 1u), spec.getStr("tipo"), spec.getStr("familia"), style, 1, 1, 1, 1, 1, {}, {}};
    const Json& cores = spec.get("cores");
    C.L.c1 = hex(cores.getStr("principal"), Color(0.5f, 0.5f, 0.5f, 1));
    C.L.c2 = hex(cores.getStr("secundaria"), Color(0.3f, 0.3f, 0.3f, 1));
    C.L.skin = hex(cores.getStr("pele"), Color(0.94f, 0.76f, 0.6f, 1));
    C.L.accent = hex(cores.getStr("detalhe"), Color(0.85f, 0.2f, 0.2f, 1));
    C.L.cartoon = style == "cartoon";
    C.L.material = spec.getStr("material");
    C.L.metalBody = C.L.material == "metal";
    C.L.eyes = Color(0.08f, 0.07f, 0.07f, 1);
    std::string elem = spec.getStr("elemento");
    if (C.kind == "zumbi" || C.kind == "demonio" || C.kind == "robo" || C.kind == "esqueleto" || !elem.empty() || C.kind == "aranha") {
        C.L.glowEyes = true;
        C.L.eyes = !elem.empty() ? C.L.accent : C.kind == "robo" ? Color(0.3f, 0.9f, 1, 1) : C.kind == "demonio" ? Color(1, 0.85f, 0.2f, 1) : Color(1, 0.2f, 0.15f, 1);
    }
    {
        static const char* hairs[] = {"#3a2618", "#1c1410", "#8a5a2a", "#d8b060", "#a83a1a", "#6a6a6a"};
        C.L.hair = hex(hairs[C.rng.next() % 6], Color(0.2f, 0.15f, 0.1f, 1));
        if (C.kind == "mago") C.L.hair = Color(0.85f, 0.85f, 0.85f, 1);
    }
    if (C.L.material == "madeira") C.L.wood = C.L.c1;
    const Json& pr = spec.get("proporcoes");
    C.s = (float)pr.getNum("altura", 1); C.w = (float)pr.getNum("largura", 1); C.head = (float)pr.getNum("cabeca", 1);
    C.arms = (float)pr.getNum("bracos", 1); C.legs = (float)pr.getNum("pernas", 1);
    // pequena variação pela semente (cada versão sai um pouco diferente)
    C.w *= 1.f + (C.rng.f() - 0.5f) * 0.08f;
    C.head *= 1.f + (C.rng.f() - 0.5f) * 0.08f;
    const std::string& fam = C.family;
    if (fam == "humanoide") buildHumanoid(C);
    else if (fam == "quadrupede") buildQuadruped(C);
    else if (fam == "aranha") buildSpider(C);
    else if (fam == "gosma") buildSlime(C);
    else if (fam == "voador") buildFlyer(C);
    else if (fam == "arvore") buildTree(C);
    else if (fam == "item") buildItem(C);
    else buildStatic(C);
    if (m.prims.empty()) { err = "não consegui montar o modelo"; return false; }
    // objetos sem esqueleto: tira os ossos fictícios (bone -1 -> 0) quando não há ossos
    addLibraryAnims(m, fam, C.flags);
    // centraliza no chão (pés em y = 0, centro em x/z = 0) para itens e cenário
    if (m.bones.empty()) {
        Vec3 mn(1e9f, 1e9f, 1e9f), mx(-1e9f, -1e9f, -1e9f);
        for (auto& p : m.prims) for (auto& v : p.p) { mn = Vec3(std::min(mn.x, v.x), std::min(mn.y, v.y), std::min(mn.z, v.z)); mx = Vec3(std::max(mx.x, v.x), std::max(mx.y, v.y), std::max(mx.z, v.z)); }
        Vec3 off(-(mn.x + mx.x) / 2, -mn.y, -(mn.z + mx.z) / 2);
        for (auto& p : m.prims) for (auto& v : p.p) v = v + off;
    }
    glb = writeGlb(m);
    Vec3 mn(1e9f, 1e9f, 1e9f), mx(-1e9f, -1e9f, -1e9f);
    for (auto& p : m.prims) for (auto& v : p.p) { mn = Vec3(std::min(mn.x, v.x), std::min(mn.y, v.y), std::min(mn.z, v.z)); mx = Vec3(std::max(mx.x, v.x), std::max(mx.y, v.y), std::max(mx.z, v.z)); }
    report = Json::object();
    report["nome"] = m.name;
    report["tipo"] = C.kind;
    report["familia"] = fam;
    report["triangulos"] = (int64_t)m.triangles();
    report["ossos"] = (int)m.bones.size();
    report["materiais"] = (int)m.mats.size();
    Json an = Json::array();
    for (auto& a : m.anims) an.push(a.name);
    report["animacoes"] = an;
    Json bn = Json::array();
    for (auto& b : m.bones) bn.push(b.name);
    report["esqueleto"] = bn;
    Json size = Json::array(); size.push(mx.x - mn.x); size.push(mx.y - mn.y); size.push(mx.z - mn.z);
    report["tamanho"] = size;
    report["bytes"] = (int64_t)glb.size();
    report["local"] = true;
    report["custo"] = 0;
    report["gerador"] = "procedural (no aparelho, sem rede)";
    return true;
}

bool studioGlbToGltf(const std::vector<uint8_t>& glb, std::string& gltf, std::string& err) {
    auto rd = [&](size_t at) -> uint32_t { return at + 4 <= glb.size() ? (uint32_t)glb[at] | (uint32_t)glb[at + 1] << 8 | (uint32_t)glb[at + 2] << 16 | (uint32_t)glb[at + 3] << 24 : 0; };
    if (glb.size() < 20 || rd(0) != 0x46546C67) { err = "não é um .glb"; return false; }
    uint32_t jl = rd(12);
    if (rd(16) != 0x4E4F534A || 20 + (size_t)jl > glb.size()) { err = ".glb inválido"; return false; }
    std::string js((const char*)&glb[20], jl);
    std::string perr;
    Json doc = Json::parse(js, &perr);
    if (!perr.empty()) { err = "JSON do .glb inválido: " + perr; return false; }
    size_t at = 20 + jl;
    std::vector<uint8_t> bin;
    if (at + 8 <= glb.size() && rd(at + 4) == 0x004E4942) {
        uint32_t bl = rd(at);
        if (at + 8 + bl <= glb.size()) bin.assign(glb.begin() + (long)(at + 8), glb.begin() + (long)(at + 8 + bl));
    }
    static const char* b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string enc;
    enc.reserve((bin.size() + 2) / 3 * 4);
    for (size_t i = 0; i < bin.size(); i += 3) {
        uint32_t v = (uint32_t)bin[i] << 16 | (i + 1 < bin.size() ? (uint32_t)bin[i + 1] << 8 : 0) | (i + 2 < bin.size() ? bin[i + 2] : 0);
        enc += b64[(v >> 18) & 63]; enc += b64[(v >> 12) & 63];
        enc += i + 1 < bin.size() ? b64[(v >> 6) & 63] : '=';
        enc += i + 2 < bin.size() ? b64[v & 63] : '=';
    }
    if (doc.get("buffers").isArray() && doc.get("buffers").size() > 0) {
        Json& b0 = doc["buffers"][0];
        b0["uri"] = "data:application/octet-stream;base64," + enc;
        b0["byteLength"] = (int64_t)bin.size();
    }
    gltf = doc.dump(1);
    return true;
}

Json studioDeviceProfile(int ramMB) {
    Json p = Json::object();
    bool high = ramMB >= 4096;
    p["memoriaMB"] = ramMB;
    p["qualidade"] = high ? 2 : 1;
    p["nomeQualidade"] = high ? "alta" : "normal";
    p["triangulosMax"] = high ? 12000 : 6000;
    p["quadroMax"] = high ? 128 : 96;
    p["quadrosPorAnimacao"] = high ? 8 : 6;
    p["geracaoLocal"] = true;          // gerador procedural: leve, roda em qualquer aparelho
    p["iaNeuralLocal"] = false;        // modelos neurais no aparelho: não incluídos (tamanho e memória)
    p["texto"] = high ? "Aparelho com 4 GB ou mais: qualidade alta." : "Aparelho com menos de 4 GB: qualidade normal.";
    return p;
}

Json studioReferenceColors(const Image& img, int n) {
    Json out = Json::array();
    if (!img.ok()) return out;
    // histograma em cubos de 4 bits por canal; ignora transparente e quase cinza claro de fundo
    std::map<int, std::pair<int, std::array<long, 3>>> bins;
    int step = std::max(1, (int)std::sqrt((double)img.w * img.h / 40000.0));
    for (int y = 0; y < img.h; y += step)
        for (int x = 0; x < img.w; x += step) {
            const uint8_t* p = &img.rgba[((size_t)y * img.w + x) * 4];
            if (p[3] < 128) continue;
            int key = (p[0] >> 4) << 8 | (p[1] >> 4) << 4 | (p[2] >> 4);
            auto& b = bins[key];
            b.first++;
            b.second[0] += p[0]; b.second[1] += p[1]; b.second[2] += p[2];
        }
    // canto superior esquerdo = fundo provável
    const uint8_t* c0 = img.rgba.data();
    int bgKey = (c0[0] >> 4) << 8 | (c0[1] >> 4) << 4 | (c0[2] >> 4);
    std::vector<std::pair<int, Color>> v;
    for (auto& kv : bins) {
        if (kv.first == bgKey) continue;
        float k = 1.f / (255.f * kv.second.first);
        v.push_back({kv.second.first, Color(kv.second.second[0] * k, kv.second.second[1] * k, kv.second.second[2] * k, 1)});
    }
    std::sort(v.begin(), v.end(), [](const std::pair<int, Color>& a, const std::pair<int, Color>& b) { return a.first > b.first; });
    std::vector<Color> picked;
    for (auto& e : v) {
        bool near = false;
        for (auto& c : picked) {
            float d = std::fabs(c.r - e.second.r) + std::fabs(c.g - e.second.g) + std::fabs(c.b - e.second.b);
            if (d < 0.25f) near = true;
        }
        if (near) continue;
        picked.push_back(e.second);
        out.push(e.second.toHex());
        if ((int)picked.size() >= n) break;
    }
    return out;
}

Json studioProviders() {
    Json list = Json::array();
    Json local = Json::object();
    local["id"] = "local";
    local["nome"] = "Gerador local (no aparelho)";
    local["nuvem"] = false;
    local["precisaChave"] = false;
    local["operacoes"] = Json::parse(R"({"texto3d":0,"imagem3d":0,"rig":0,"animar":0,"spritesheet":0})");
    local["descricao"] = "Procedural por regras: grátis, sem internet e sem conta. Não usa rede neural.";
    list.push(local);
    // Provedor de nuvem opcional. Endpoints e custos ficam aqui (e no arquivo studio_providers.json do app,
    // que pode ser trocado sem reconstruir o aplicativo). A chave é do usuário e fica só no aparelho dele.
    Json tripo = Json::parse(R"J({
      "id": "tripo", "nome": "Tripo AI (nuvem, opcional)", "nuvem": true, "precisaChave": true,
      "site": "https://www.tripo3d.ai", "base": "https://api.tripo3d.ai/v2/openapi",
      "cabecalhoChave": "Authorization", "prefixoChave": "Bearer ",
      "criar": {"metodo": "POST", "caminho": "/task"}, "idTarefa": "data.task_id",
      "consultar": {"metodo": "GET", "caminho": "/task/{id}", "status": "data.status", "pronto": "success",
                    "falhou": ["failed", "cancelled", "unknown", "banned", "expired"],
                    "arquivo": ["data.output.pbr_model", "data.output.model", "data.result.pbr_model.url", "data.result.model.url"]},
      "corpos": {
        "texto3d": {"type": "text_to_model", "prompt": "{prompt}"},
        "imagem3d": {"type": "image_to_model", "file": {"type": "png", "file_token": "{arquivo}"}},
        "rig": {"type": "animate_rig", "original_model_task_id": "{tarefa}", "out_format": "glb"},
        "animar": {"type": "animate_retarget", "original_model_task_id": "{tarefa}", "animation": "{animacao}", "out_format": "glb"}
      },
      "operacoes": {"texto3d": 30, "imagem3d": 30, "rig": 25, "animar": 10},
      "unidade": "créditos Tripo (estimativa; confira a tabela atual no site)",
      "descricao": "Gera na nuvem com a SUA chave da Tripo AI (conta própria). Cobra créditos da sua conta. Precisa de internet."
    })J");
    list.push(tripo);
    return list;
}

Json studioEstimate(const Json& provider, const std::string& operation) {
    Json r = Json::object();
    double c = provider.get("operacoes").getNum(operation, -1);
    bool cloud = provider.getBool("nuvem");
    r["operacao"] = operation;
    r["nuvem"] = cloud;
    r["disponivel"] = c >= 0;
    r["creditos"] = c < 0 ? 0 : c;
    std::string unit = provider.getStr("unidade", "créditos");
    if (c < 0) r["texto"] = provider.getStr("nome") + " não faz \"" + operation + "\".";
    else if (!cloud || c == 0) r["texto"] = "Grátis: roda no aparelho, sem internet.";
    else r["texto"] = "Custo estimado: " + fmtNum(c) + " " + unit + ". Usa processamento em nuvem (internet) e a sua conta em " + provider.getStr("nome") + ".";
    return r;
}

Json studioCheckBudget(const Json& ledger, double cost, const std::string& month, bool userConfirmed) {
    Json r = Json::object();
    double spent = ledger.getStr("mes") == month ? ledger.getNum("gastoMes", 0) : 0;
    double perMonth = ledger.getNum("limiteMes", 100), perGen = ledger.getNum("limiteGeracao", 40);
    r["gastoMes"] = spent;
    r["limiteMes"] = perMonth;
    r["restante"] = std::max(0.0, perMonth - spent);
    if (cost <= 0) { r["permitido"] = true; r["precisaConfirmar"] = false; r["motivo"] = "Sem custo."; return r; }
    if (ledger.getBool("bloqueado")) { r["permitido"] = false; r["precisaConfirmar"] = false; r["motivo"] = "Gastos na nuvem desligados nas configurações do Estúdio."; return r; }
    if (cost > perGen) { r["permitido"] = false; r["precisaConfirmar"] = false; r["motivo"] = "Passa do limite por geração (" + fmtNum(perGen) + ")."; return r; }
    if (spent + cost > perMonth) { r["permitido"] = false; r["precisaConfirmar"] = false; r["motivo"] = "Passa do limite do mês (" + fmtNum(spent) + " de " + fmtNum(perMonth) + " já usados)."; return r; }
    r["precisaConfirmar"] = !userConfirmed;
    r["permitido"] = userConfirmed;
    r["motivo"] = userConfirmed ? "Confirmado pelo usuário." : "Operação paga: confirme antes (custo estimado " + fmtNum(cost) + ").";
    return r;
}

void studioRecordSpend(Json& ledger, double cost, const std::string& what, const std::string& month) {
    if (!ledger.isObject()) ledger = Json::object();
    if (ledger.getStr("mes") != month) { ledger["mes"] = month; ledger["gastoMes"] = 0.0; }
    ledger["gastoMes"] = ledger.getNum("gastoMes", 0) + cost;
    if (!ledger.get("historico").isArray()) ledger["historico"] = Json::array();
    Json e = Json::object();
    e["mes"] = month; e["custo"] = cost; e["o que"] = what;
    ledger["historico"].push(e);
    while (ledger["historico"].size() > 200) ledger["historico"].erase(0);
}

} // namespace mg
