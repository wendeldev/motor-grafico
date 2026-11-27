#include "Json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace mg {

static const Json kNull;

double Json::num(double def) const {
    if (type_ == Type::Number || type_ == Type::Bool) return num_;
    if (type_ == Type::String) {
        char* end = nullptr;
        double v = std::strtod(str_.c_str(), &end);
        if (end && end != str_.c_str()) return v;
    }
    return def;
}

bool Json::boolean(bool def) const {
    if (type_ == Type::Bool || type_ == Type::Number) return num_ != 0.0;
    if (type_ == Type::String) return str_ == "true" || str_ == "1";
    return def;
}

size_t Json::size() const {
    if (type_ == Type::Array) return arr_.size();
    if (type_ == Type::Object) return obj_.size();
    return 0;
}

Json& Json::push(Json v) {
    if (type_ != Type::Array) { *this = array(); }
    arr_.push_back(std::move(v));
    return arr_.back();
}

void Json::erase(size_t i) {
    if (type_ == Type::Array && i < arr_.size()) arr_.erase(arr_.begin() + (long)i);
}

void Json::insert(size_t i, Json v) {
    if (type_ != Type::Array) *this = array();
    if (i > arr_.size()) i = arr_.size();
    arr_.insert(arr_.begin() + (long)i, std::move(v));
}

const Json* Json::find(const std::string& key) const {
    if (type_ != Type::Object) return nullptr;
    for (auto& m : obj_) if (m.first == key) return &m.second;
    return nullptr;
}

Json* Json::find(const std::string& key) {
    if (type_ != Type::Object) return nullptr;
    for (auto& m : obj_) if (m.first == key) return &m.second;
    return nullptr;
}

Json& Json::operator[](const std::string& key) {
    if (type_ != Type::Object) *this = object();
    for (auto& m : obj_) if (m.first == key) return m.second;
    obj_.emplace_back(key, Json());
    return obj_.back().second;
}

const Json& Json::get(const std::string& key) const {
    const Json* j = find(key);
    return j ? *j : kNull;
}

bool Json::remove(const std::string& key) {
    if (type_ != Type::Object) return false;
    for (size_t i = 0; i < obj_.size(); ++i) {
        if (obj_[i].first == key) { obj_.erase(obj_.begin() + (long)i); return true; }
    }
    return false;
}

bool Json::operator==(const Json& o) const {
    if (type_ != o.type_) return false;
    switch (type_) {
        case Type::Null: return true;
        case Type::Bool:
        case Type::Number: return num_ == o.num_;
        case Type::String: return str_ == o.str_;
        case Type::Array: return arr_ == o.arr_;
        case Type::Object:
            if (obj_.size() != o.obj_.size()) return false;
            for (auto& m : obj_) {
                const Json* other = o.find(m.first);
                if (!other || !(*other == m.second)) return false;
            }
            return true;
    }
    return false;
}

// ---------------------------------------------------------------- dump

static void escapeTo(std::string& out, const std::string& s) {
    out += '"';
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", c);
                    out += buf;
                } else {
                    out += (char)c;
                }
        }
    }
    out += '"';
}

static void numberTo(std::string& out, double v) {
    if (!std::isfinite(v)) { out += "0"; return; }
    if (v == std::floor(v) && std::fabs(v) < 1e15) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "%lld", (long long)v);
        out += buf;
        return;
    }
    char buf[40];
    std::snprintf(buf, sizeof buf, "%.9g", v);
    out += buf;
}

void Json::dumpTo(std::string& out, int indent, int depth) const {
    auto newline = [&](int d) {
        if (indent < 0) return;
        out += '\n';
        out.append((size_t)(indent * d), ' ');
    };
    switch (type_) {
        case Type::Null: out += "null"; break;
        case Type::Bool: out += num_ != 0.0 ? "true" : "false"; break;
        case Type::Number: numberTo(out, num_); break;
        case Type::String: escapeTo(out, str_); break;
        case Type::Array: {
            out += '[';
            // Arrays só de números (ex.: tiles) ficam numa linha para o arquivo não explodir.
            bool flat = true;
            for (auto& v : arr_) if (v.isArray() || v.isObject()) { flat = false; break; }
            for (size_t i = 0; i < arr_.size(); ++i) {
                if (i) out += ',';
                if (!flat) newline(depth + 1);
                arr_[i].dumpTo(out, indent, depth + 1);
            }
            if (!flat && !arr_.empty()) newline(depth);
            out += ']';
            break;
        }
        case Type::Object: {
            out += '{';
            for (size_t i = 0; i < obj_.size(); ++i) {
                if (i) out += ',';
                newline(depth + 1);
                escapeTo(out, obj_[i].first);
                out += indent >= 0 ? ": " : ":";
                obj_[i].second.dumpTo(out, indent, depth + 1);
            }
            if (!obj_.empty()) newline(depth);
            out += '}';
            break;
        }
    }
}

std::string Json::dump(int indent) const {
    std::string out;
    dumpTo(out, indent, 0);
    return out;
}

// ---------------------------------------------------------------- parse

namespace {
struct Parser {
    const char* p;
    const char* end;
    std::string err;

    void ws() {
        while (p < end && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) ++p;
    }
    bool fail(const char* m) {
        if (err.empty()) err = m;
        return false;
    }
    static void utf8(std::string& out, unsigned cp) {
        if (cp < 0x80) out += (char)cp;
        else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) {
            out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F));
        } else {
            out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 0x3F));
            out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F));
        }
    }
    bool hex4(unsigned& v) {
        if (end - p < 4) return fail("\\u incompleto");
        v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = *p++;
            v <<= 4;
            if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
            else return fail("\\u inválido");
        }
        return true;
    }
    bool string(std::string& out) {
        ++p; // "
        while (p < end && *p != '"') {
            char c = *p++;
            if (c == '\\') {
                if (p >= end) return fail("escape incompleto");
                char e = *p++;
                switch (e) {
                    case '"': out += '"'; break;
                    case '\\': out += '\\'; break;
                    case '/': out += '/'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case 'n': out += '\n'; break;
                    case 'r': out += '\r'; break;
                    case 't': out += '\t'; break;
                    case 'u': {
                        unsigned cp;
                        if (!hex4(cp)) return false;
                        if (cp >= 0xD800 && cp <= 0xDBFF && end - p >= 6 && p[0] == '\\' && p[1] == 'u') {
                            p += 2;
                            unsigned lo;
                            if (!hex4(lo)) return false;
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        }
                        utf8(out, cp);
                        break;
                    }
                    default: return fail("escape desconhecido");
                }
            } else {
                out += c;
            }
        }
        if (p >= end) return fail("string sem fim");
        ++p;
        return true;
    }
    bool value(Json& out, int depth) {
        if (depth > 200) return fail("aninhamento excessivo");
        ws();
        if (p >= end) return fail("fim inesperado");
        char c = *p;
        if (c == '{') {
            ++p;
            out = Json::object();
            ws();
            if (p < end && *p == '}') { ++p; return true; }
            for (;;) {
                ws();
                if (p >= end || *p != '"') return fail("chave esperada");
                std::string key;
                if (!string(key)) return false;
                ws();
                if (p >= end || *p != ':') return fail("':' esperado");
                ++p;
                Json v;
                if (!value(v, depth + 1)) return false;
                out.members().emplace_back(std::move(key), std::move(v));
                ws();
                if (p < end && *p == ',') { ++p; continue; }
                if (p < end && *p == '}') { ++p; return true; }
                return fail("',' ou '}' esperado");
            }
        }
        if (c == '[') {
            ++p;
            out = Json::array();
            ws();
            if (p < end && *p == ']') { ++p; return true; }
            for (;;) {
                Json v;
                if (!value(v, depth + 1)) return false;
                out.items().push_back(std::move(v));
                ws();
                if (p < end && *p == ',') { ++p; continue; }
                if (p < end && *p == ']') { ++p; return true; }
                return fail("',' ou ']' esperado");
            }
        }
        if (c == '"') {
            std::string s;
            if (!string(s)) return false;
            out = Json(std::move(s));
            return true;
        }
        if (end - p >= 4 && std::strncmp(p, "true", 4) == 0) { p += 4; out = Json(true); return true; }
        if (end - p >= 5 && std::strncmp(p, "false", 5) == 0) { p += 5; out = Json(false); return true; }
        if (end - p >= 4 && std::strncmp(p, "null", 4) == 0) { p += 4; out = Json(); return true; }
        if (c == '-' || (c >= '0' && c <= '9')) {
            std::string buf;
            while (p < end && (std::strchr("+-.eE", *p) || (*p >= '0' && *p <= '9'))) buf += *p++;
            char* e = nullptr;
            double v = std::strtod(buf.c_str(), &e);
            if (!e || *e) return fail("número inválido");
            out = Json(v);
            return true;
        }
        return fail("valor inválido");
    }
};
} // namespace

Json Json::parse(const std::string& text, std::string* error) {
    Parser ps{text.data(), text.data() + text.size(), {}};
    Json out;
    bool ok = ps.value(out, 0);
    if (ok) {
        ps.ws();
        if (ps.p != ps.end) ok = ps.fail("conteúdo após o fim");
    }
    if (!ok) {
        if (error) {
            *error = ps.err + " (posição " + std::to_string(ps.p - text.data()) + ")";
        }
        return Json();
    }
    if (error) error->clear();
    return out;
}

bool readTextFile(const std::string& path, std::string& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    out.clear();
    char buf[16384];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    std::fclose(f);
    return true;
}

bool writeTextFile(const std::string& path, const std::string& data) {
    // Escreve em arquivo temporário e renomeia: um crash no meio não corrompe o projeto.
    std::string tmp = path + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = (std::fclose(f) == 0) && ok;
    if (!ok) { std::remove(tmp.c_str()); return false; }
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}

} // namespace mg
