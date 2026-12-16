// Assistant.h - assistente de criação: transforma uma frase ("Quero uma fase em uma floresta com zumbis à noite")
// num jogo pronto para jogar, sem internet.
//
// Como funciona (decisão documentada em docs/AUDITORIA.md):
//  1) assistantPlan(): lê a frase procurando palavras-chave em português (estilo 2D / 2,5D / 3D / primeira pessoa,
//     cenário, inimigos e quantidade, dia/noite, neblina, água, tesouro, tamanho, dificuldade). Responde um "plano"
//     em JSON com o que entendeu, um resumo legível e a lista de arquivos da biblioteca grátis que o jogo vai usar.
//  2) Quem chama copia esses arquivos (assets/biblioteca/<arquivo> -> <projeto>/images ou /sounds) e os do exemplo.
//  3) createAssistantProject(): parte do modelo pronto do estilo escolhido (herói, controles de toque, regras de
//     vida/morte já testados) e troca as fases por uma fase nova gerada: terreno, muros, árvores/enfeites do tema,
//     água, inimigos espalhados longe do herói, moedas, baú, luz do dia/noite, neblina e a regra de vitória.
// O resultado é um projeto comum: tudo pode ser editado depois no editor.
#pragma once
#include <string>

#include "../core/Json.h"

namespace mg {

// defaultStyle: estilo usado quando a frase não diz ("platform", "topdown", "3d" ou "fps"; vazio = "3d").
Json assistantPlan(const std::string& text, const std::string& defaultStyle = "");

// Arquivos da biblioteca que o plano usa, como {"from": "imagens/zumbi.png", "to": "images/zumbi.png"}.
Json assistantFiles(const Json& plan);

// Cria o jogo em `dir`. Precisam já estar lá: os arquivos do exemplo (images/, sounds/, models/ do demo) e os da
// biblioteca listados por assistantFiles(). Usa um número fixo derivado da frase: a mesma frase gera a mesma fase.
bool createAssistantProject(const std::string& dir, const Json& plan, const std::string& name, std::string& err);

} // namespace mg
