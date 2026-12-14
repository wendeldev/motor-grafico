// Pack.h - pacotes de objetos: leva tipos de objeto de um projeto para outro, com tudo o que eles usam
// (imagens, animações, sons, modelos, outros tipos, poderes, itens, diálogos...) e as regras que falam deles.
//
// Um pacote é uma pasta: pack.json + os arquivos (images/..., sounds/...) nos mesmos caminhos do projeto.
// O app junta a pasta num .zip (.mgpack) para mandar ou guardar.
#pragma once
#include <string>
#include <vector>

#include "../core/Json.h"

namespace mg {

// Monta o pacote em outDir com os tipos `typeIds` e as dependências. Retorna o resumo
// ({ok, types, rules, files, items}) ou ok=false com "error".
Json exportPack(const Json& project, const std::string& projectDir, const std::vector<std::string>& typeIds,
                const std::string& name, const std::string& outDir);

// Junta o pacote da pasta packDir ao projeto: ids repetidos ganham ids novos, nomes de tipo repetidos ganham
// " (2)", arquivos com o mesmo nome e conteúdo diferente são renomeados. Copia os arquivos para projectDir.
// Retorna o resumo ({ok, types, rules, files, renamed}) ou ok=false com "error".
Json importPack(Json& project, const std::string& projectDir, const std::string& packDir);

} // namespace mg
