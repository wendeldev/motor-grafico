// AssetStudio.h - Estúdio de Criação: personagens, criaturas, armas, armaduras e cenário em 3D e 2D.
//
// Etapas separadas (do pedido até o personagem pronto para jogar):
//   1. plano      studioPlan: entende o pedido em português ("cavaleiro de armadura dourada com espada")
//                 e monta a ficha (JSON editável: tipo, cores, proporções, acessórios, material, estilo).
//   2. modelo     studioBuild: gera a malha 3D a partir da ficha (gerador procedural local, sem rede).
//   3. rigging    esqueleto com nomes padrão (Hips, Spine, Chest, Head, UpperArm.L, ...) já no modelo gerado;
//                 studioAutoRig coloca esqueleto em modelos estáticos importados (humanoide, quadrúpede, simples).
//   4. animação   biblioteca por nome de osso (Idle, Walk, Run, Jump, Attack, Defend, Hit, Die, Special, Climb):
//                 a mesma animação serve para qualquer modelo com o mesmo esqueleto (reutilização).
//   5. otimização orçamento de triângulos pela qualidade do aparelho (studioDeviceProfile).
//   6. exportação GLB (com esqueleto, animações, materiais e texturas), glTF (arquivo único), OBJ+MTL+PNG,
//                 spritesheet PNG (studioBakeSheet: quadros do mesmo tamanho, fundo transparente, pés alinhados).
//   7. importação studioImport: põe no projeto (modelo + tipo com animações por estado + sprite 2D).
//
// A "IA" local é um gerador por regras (procedural): não há rede neural no aparelho. Provedores de nuvem
// (ex.: Tripo AI) são opcionais e descritos em JSON (studioProviders), com custo estimado, limite de gastos
// e confirmação obrigatória (studioCheckBudget); o aplicativo é quem faz a chamada com a chave do usuário.
#pragma once
#include <string>
#include <vector>

#include "../core/Json.h"
#include "../render/Image.h"

namespace mg {

// Tipos, estilos, cores e acessórios conhecidos (para a tela montar os botões).
Json studioCatalog();

// Pedido em texto -> ficha. mode: "3d" | "2d"; style: "lowpoly" | "cartoon" | "realista" | "pixel" ("" = do texto).
// seed < 0: semente derivada do texto (mesmo pedido = mesmo resultado).
Json studioPlan(const std::string& text, const std::string& mode = "3d", const std::string& style = "", int seed = -1);

// Completa/normaliza uma ficha editada pela tela (cores inválidas, proporções fora da faixa, ...).
Json studioNormalize(const Json& spec);

// Nova versão: mesma ficha com outra semente (variação de detalhes).
Json studioVariant(const Json& spec);

// Gera o .glb. report: triângulos, ossos, animações, materiais, tamanho, avisos.
bool studioBuild(const Json& spec, std::vector<uint8_t>& glb, Json& report, std::string& err);

// Converte .glb em .gltf de arquivo único (buffer em base64).
bool studioGlbToGltf(const std::vector<uint8_t>& glb, std::string& gltf, std::string& err);

// Exporta a pose de repouso de qualquer modelo carregável como OBJ + MTL (+ PNG das texturas) em outDir.
bool studioExportObj(const std::string& modelPath, const std::string& outDir, const std::string& baseName,
                     Json& report, std::string& err);

// Esqueleto + animações para um modelo estático (.glb/.obj). opts: {"esqueleto": "humanoide"|"quadrupede"|
// "simples", "nome": "..."}. Preserva materiais e texturas (a hierarquia de nós vira uma malha só).
bool studioAutoRig(const std::string& modelPath, const Json& opts, std::vector<uint8_t>& glb, Json& report,
                   std::string& err);

// Spritesheet de um modelo animado. opts: {"quadro": 96, "estilo": "cartoon", "animacoes": ["Idle", ...],
// "quadros": 6, "direcoes": 1|4|8, "elevacao": 15, "contorno": true}. meta: frameW/H, colunas, linhas e,
// por animação e direção, os índices dos quadros (linha por linha), fps e se repete.
bool studioBakeSheet(const std::string& modelPath, const Json& opts, Image& sheet, Json& meta, std::string& err);

// Uma imagem do modelo (pré-visualização). opts: {"largura","altura","animacao","tempo","giro","elevacao","estilo"}.
bool studioRenderFrame(const std::string& modelPath, const Json& opts, Image& out, std::string& err);

// Põe no projeto. req: {"ficha": {...}} (gera) ou {"modelo": "caminho .glb"}; "modo": "3d"|"2d"; "papel";
// "nome"; "quadro". Grava models/<nome>.glb, images/<nome>.png e cria o tipo com animações por estado.
// Guarda a ficha e cada versão em studio/<nome>/ (histórico). result: {tipo, modelo, sheet, arquivos, relatorio}.
bool studioImport(Json& project, const std::string& projectDir, const Json& req, Json& result, std::string& err);

// Histórico de versões de um projeto (studio/*/vN.json).
Json studioHistory(const std::string& projectDir);

// Perfil do aparelho: memória em MB -> qualidade (0 baixa, 1 normal, 2 alta), triângulos e quadro máximos.
// Abaixo de 4 GB: normal; 4 GB ou mais: alta. Geração local procedural sempre disponível.
Json studioDeviceProfile(int ramMB);

// Cores dominantes de uma imagem de referência (até n), em "#rrggbb", da mais comum para a menos comum.
Json studioReferenceColors(const Image& img, int n = 4);

// Provedores de geração (local + nuvem opcional). Formato aberto: o app lê de um arquivo JSON que pode ser
// trocado sem reconstruir o aplicativo. Nenhuma chave fica aqui: só o nome do cabeçalho onde ela vai.
Json studioProviders();
// Custo estimado (créditos do provedor) de uma operação: {"creditos", "nuvem", "texto"}.
Json studioEstimate(const Json& provider, const std::string& operation);
// Limites: ledger = {"mes":"2026-12","gastoMes":0,"limiteMes":100,"limiteGeracao":40,"historico":[]}.
// Retorna {"permitido": bool, "precisaConfirmar": bool, "motivo": "..."}; nunca libera custo > 0 sem confirmação.
Json studioCheckBudget(const Json& ledger, double cost, const std::string& month, bool userConfirmed);
// Registra um gasto confirmado (zera o mês quando ele muda).
void studioRecordSpend(Json& ledger, double cost, const std::string& what, const std::string& month);

} // namespace mg
