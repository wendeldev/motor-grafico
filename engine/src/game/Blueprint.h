// Blueprint.h - programação visual por blocos ligados (inspirada no Blueprint da Unreal).
//
// Um blueprint é um grafo guardado no projeto (project.blueprints[]):
//   { "id", "name", "scene" (vazio = todas), "enabled",
//     "nodes": [ { "id", "type", "x", "y", "params": {...} } ],
//     "links": [ { "from", "fromPin", "to", "toPin" } ] }
//
// Não é um segundo sistema de lógica: os blocos de evento viram regras do mesmo motor de regras (mesmos gatilhos),
// os blocos de ação chamam as mesmas ações (World::runAction) e os de condição as mesmas condições. O que o
// Blueprint acrescenta é o fluxo (se/senão, sequência, repetir, para cada, esperar, funções) e os dados ligados
// (variáveis, contas, comparações, posição e vida dos objetos, distância), que viram parâmetros das ações.
//
// Tipos de pino: "exec" (a ordem de execução), "number", "bool", "text", "object" (um objeto da fase).
#pragma once
#include "../core/Json.h"
#include <string>

namespace mg {

// Todos os blocos disponíveis: [{type, label, category, help, params[], inputs[{name,label,type}], outputs[...]}].
// Gerado do catálogo de regras (gatilhos -> "event:*", ações -> "action:*", condições -> "cond:*") mais os blocos
// próprios de fluxo, dados e objetos.
const Json& blueprintNodes();
const Json* blueprintNodeDef(const std::string& type);

// Categorias na ordem em que o editor mostra: [{id, label, icon}].
const Json& blueprintCategories();

// Confere um blueprint: [{level: "erro"|"aviso", node, message}]. Erros impedem o bloco de rodar;
// avisos são coisas que provavelmente não fazem o que a pessoa quer (bloco solto, evento sem nada ligado).
Json validateBlueprint(const Json& project, const Json& bp);
// Todos os blueprints do projeto: [{blueprint, name, level, node, message}].
Json validateBlueprints(const Json& project);

// Conserta o que dá para consertar sozinho: ids repetidos, blocos desconhecidos, ligações quebradas ou de tipos
// que não combinam, entrada com duas ligações, círculos de dados, parâmetros faltando e tipo de objeto escrito pelo
// nome. Devolve o blueprint consertado; `fixes` recebe uma frase por conserto.
Json repairBlueprint(const Json& project, const Json& bp, Json& fixes);

// Exemplos prontos para o editor (dependem dos tipos do projeto): [{id, name, help, blueprint}].
Json blueprintExamples(const Json& project);

// Montador para código C++ (modelos, assistente, testes).
class BlueprintBuilder {
public:
    explicit BlueprintBuilder(const std::string& id, const std::string& name);
    // Acrescenta um bloco e devolve o id dele. Coloca em grade automática quando x/y não são dados.
    std::string node(const std::string& type, Json params = Json::object(), float x = -1, float y = -1);
    BlueprintBuilder& link(const std::string& from, const std::string& fromPin, const std::string& to,
                           const std::string& toPin);
    // Liga exec: from.out -> to.in (atalho do caso comum).
    BlueprintBuilder& then(const std::string& from, const std::string& to, const std::string& fromPin = "out");
    Json build() const { return bp_; }
private:
    Json bp_;
    int next_ = 1;
};

} // namespace mg
