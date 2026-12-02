// Catalog.h - catálogo único de comportamentos, gatilhos, condições e ações.
//
// O editor Android monta os formulários a partir deste catálogo (nativeCatalog),
// e o runtime aplica os valores padrão a partir dele. Cada entrada tem
// "status": "pronto" (implementado no runtime e testado) ou "planejado"
// (aparece no editor como "em breve" e não pode ser adicionado).
#pragma once
#include "../core/Json.h"

namespace mg {

const Json& catalog();

// Preenche parâmetros ausentes de um bloco (comportamento/gatilho/condição/ação)
// com os valores padrão do catálogo. `group` = "behaviors" | "triggers" | "conditions" | "actions".
void applyCatalogDefaults(const char* group, Json& block);

// Retorna a entrada do catálogo ou nullptr.
const Json* catalogEntry(const char* group, const std::string& type);

} // namespace mg
