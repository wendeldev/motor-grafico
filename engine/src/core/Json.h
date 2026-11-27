// Json.h - JSON mínimo sem dependências externas.
// Objetos preservam a ordem de inserção (arquivos de projeto legíveis e diffs estáveis).
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace mg {

class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };
    using Member = std::pair<std::string, Json>;

    Json() = default;
    Json(std::nullptr_t) {}
    Json(bool b) : type_(Type::Bool), num_(b ? 1.0 : 0.0) {}
    Json(int v) : type_(Type::Number), num_(v) {}
    Json(int64_t v) : type_(Type::Number), num_((double)v) {}
    Json(double v) : type_(Type::Number), num_(v) {}
    Json(float v) : type_(Type::Number), num_(v) {}
    Json(const char* s) : type_(Type::String), str_(s) {}
    Json(std::string s) : type_(Type::String), str_(std::move(s)) {}

    static Json array() { Json j; j.type_ = Type::Array; return j; }
    static Json object() { Json j; j.type_ = Type::Object; return j; }

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isBool() const { return type_ == Type::Bool; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isString() const { return type_ == Type::String; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }

    // Leitura tolerante: retorna padrão quando o tipo não confere.
    double num(double def = 0.0) const;
    int integer(int def = 0) const { return isNumber() || isBool() ? (int)num_ : def; }
    bool boolean(bool def = false) const;
    const std::string& str() const { return str_; }
    std::string str(const std::string& def) const { return isString() ? str_ : def; }

    // Arrays
    size_t size() const;
    Json& push(Json v);
    Json& operator[](size_t i) { return arr_[i]; }
    const Json& operator[](size_t i) const { return arr_[i]; }
    // Sobrecargas para literais inteiros (0 também seria um ponteiro nulo para const char*).
    Json& operator[](int i) { return arr_[(size_t)i]; }
    const Json& operator[](int i) const { return arr_[(size_t)i]; }
    std::vector<Json>& items() { return arr_; }
    const std::vector<Json>& items() const { return arr_; }
    void erase(size_t i);
    void insert(size_t i, Json v);

    // Objetos
    bool has(const std::string& key) const { return find(key) != nullptr; }
    const Json* find(const std::string& key) const;
    Json* find(const std::string& key);
    // Acesso que cria a chave (converte Null em Object).
    Json& operator[](const std::string& key);
    Json& operator[](const char* key) { return (*this)[std::string(key)]; }
    // Acesso somente leitura: retorna Null estático se não existir.
    const Json& get(const std::string& key) const;
    bool remove(const std::string& key);
    std::vector<Member>& members() { return obj_; }
    const std::vector<Member>& members() const { return obj_; }

    // Atalhos de leitura com padrão
    double getNum(const std::string& key, double def = 0.0) const { return get(key).num(def); }
    int getInt(const std::string& key, int def = 0) const { return get(key).integer(def); }
    bool getBool(const std::string& key, bool def = false) const { return get(key).boolean(def); }
    std::string getStr(const std::string& key, const std::string& def = "") const { return get(key).str(def); }

    std::string dump(int indent = -1) const;
    static Json parse(const std::string& text, std::string* error = nullptr);

    bool operator==(const Json& o) const;
    bool operator!=(const Json& o) const { return !(*this == o); }

private:
    void dumpTo(std::string& out, int indent, int depth) const;

    Type type_ = Type::Null;
    double num_ = 0.0;
    std::string str_;
    std::vector<Json> arr_;
    std::vector<Member> obj_;
};

bool readTextFile(const std::string& path, std::string& out);
bool writeTextFile(const std::string& path, const std::string& data);

} // namespace mg
