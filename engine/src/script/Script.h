#pragma once
// Scripts opcionais em Lua (5.4) para regras avançadas. As regras visuais continuam sendo o padrão; um script
// define funções que as regras chamam (ação "Rodar script", condição "Script diz que sim") e, se quiser,
// inicio() (quando a fase começa) e quadro(dt) (a cada passo). O script fala com o jogo pela tabela "jogo".
//
// Segurança: só as bibliotecas base, string, table, math, utf8 e coroutine (sem arquivos, sistema ou rede);
// limite de instruções por chamada (laço infinito vira erro, o jogo não trava) e de memória.
#include <string>
#include <vector>

struct lua_State;

namespace mg {

class World;
class Json;

class ScriptHost {
public:
    explicit ScriptHost(World& w);
    ~ScriptHost();
    ScriptHost(const ScriptHost&) = delete;
    ScriptHost& operator=(const ScriptHost&) = delete;

    // Carrega os scripts do projeto ([{id, name, code}]) em ordem. Erros ficam em errors().
    void load(const Json& scripts);
    // Chama a função global `name(self, other)` (uids ou nil). Retorna o primeiro resultado como verdadeiro/falso.
    bool call(const std::string& name, int self, int other, bool* ok = nullptr);
    bool has(const std::string& name);
    void start();                 // inicio()
    void frame(float dt);         // quadro(dt)

    const std::vector<std::string>& errors() const { return errors_; }
    std::vector<std::string>& log() { return log_; }   // print(...)

    // Para as funções da tabela jogo.
    World& world() { return w_; }
    int self = -1, other = -1;    // índices em World::instances durante a chamada
    long budget = 0;              // instruções restantes da chamada atual
    size_t memUsed = 0;
    void addError(const std::string& e);

    static constexpr long kInstrBudget = 5000000;      // por chamada
    static constexpr size_t kMemLimit = 32u << 20;     // 32 MB

private:
    bool pcall(int nargs, int nres, const char* what);
    World& w_;
    lua_State* L_ = nullptr;
    std::vector<std::string> errors_, log_;
    bool frameBroken_ = false;
};

// Só compila (para o botão "Verificar" do editor): vazio = sem erro, senão "linha N: mensagem".
std::string scriptSyntaxCheck(const std::string& code, const std::string& name);

} // namespace mg
