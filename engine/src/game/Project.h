// Project.h - o projeto é um documento JSON (fonte da verdade, salvo em project.json).
//
// Estrutura (todas as listas são arrays de objetos com "id"):
//   name, format, nextId, settings{startScene}
//   sheets[]      {id,name,file,imgW,imgH,frameW,frameH,             spritesheets / tilesets
//                  tileCollision{tile:solid|oneWay|none}, tileAnims{tile:{frames[],fps}}}
//   animations[]  {id,name,sheet,frames[],fps,loop}
//   sounds[]      {id,name,file}
//   objectTypes[] {id,name,sheet,frame,w,h,scale,anims{estado:animId},behaviors[],vars{}}
//   items[]       {id,name,sheet,frame,slot,damage,maxHp}
//   quests[]      {id,name,description}
//   events[]      {id,name,enabled,scene,trigger{},conditions[],actions[]}
//   touchControls[] {label,action,x,y,r}   (x,y,r normalizados pela tela)
//   scenes[]      {id,name,cols,rows,tileSize,bgColor,viewHeight,music,nextUid,
//                  layers[{id,name,kind:tiles|objects|image,...}], instances[{uid,type,layer,x,y,z,flip,yaw,vars}]}  (yaw: giro em graus, fases 3D)
//
// Posição de instância (x,y) = centro da base da caixa de colisão ("pés"), em pixels do mundo.
#pragma once
#include <string>

#include "../core/Json.h"

namespace mg {

constexpr int kProjectFormat = 1;
constexpr const char* kProjectFile = "project.json";

Json newProject(const std::string& name);
// Preenche campos ausentes e aplica padrões do catálogo; seguro chamar várias vezes.
void normalizeProject(Json& project);

bool loadProject(const std::string& dir, Json& out, std::string& err);
bool saveProject(const std::string& dir, const Json& project, std::string& err);

std::string makeId(Json& project, const std::string& prefix);

Json* findById(Json& list, const std::string& id);
const Json* findById(const Json& list, const std::string& id);
int indexById(const Json& list, const std::string& id);

Json newScene(Json& project, const std::string& name, int cols, int rows, int tileSize);
Json newLayer(Json& project, const std::string& kind, const std::string& name);

// Cria um tipo de objeto pré-configurado e o adiciona ao projeto. Retorna o id.
// preset: "platformPlayer" | "topdownPlayer" | "enemy" | "collectible" | "solidBlock" | "decoration"
std::string addPresetType(Json& project, const std::string& preset, const std::string& name,
                          const std::string& sheetId, int frame);

// Cria o projeto de exemplo em `dir` (as imagens/sons de demo precisam já estar
// em dir/images e dir/sounds — o app Android copia de assets/demo).
bool createDemoProject(const std::string& dir, std::string& err);

// Modelos de jogo para quem está começando: um projeto já jogável, feito a partir do exemplo, só com as fases do
// estilo escolhido. kind: "platform" (plataforma, 2 fases), "topdown" (aventura vista de cima, isométrica) ou
// "3d" (mundo 3D de blocos). Mesmos arquivos de imagem/som do exemplo (precisam já estar em dir).
bool createTemplateProject(const std::string& dir, const std::string& kind, const std::string& name, std::string& err);

bool makeDirs(const std::string& dir);
std::string joinPath(const std::string& a, const std::string& b);

} // namespace mg
