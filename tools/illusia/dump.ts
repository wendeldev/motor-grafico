// Exporta os dados do Illusia (Crônicas de Lumen) em JSON, rodando o próprio código do jogo.
// Uso: esbuild dump.ts --bundle --platform=node --alias:@il=<repo>/src  (ver convert.sh)
import { STAGES, START_STAGE } from '@il/data/stages';
import { REGIONS } from '@il/data/campaign';
import { NPCS } from '@il/data/npcs';
import { BASE_GROUND, WORLD_H, GRAVITY, JUMP_SPEED } from '@il/game/terrain';
import { ENEMIES } from '@il/data/enemies';
import { QUESTS } from '@il/data/quests';
import { BAG_ITEMS } from '@il/data/items';
import { EQUIPMENT } from '@il/data/equipment';
import { enemyScale, expToNext } from '@il/game/stats';
import { CLASSES } from '@il/data/classes';
import { CLASS_WEAPON } from '@il/data/gear';

const out = {
  startStage: START_STAGE,
  world: { height: WORLD_H, baseGround: BASE_GROUND, gravity: GRAVITY, jumpSpeed: JUMP_SPEED },
  regions: REGIONS,
  stages: STAGES,
  npcs: NPCS,
  enemies: ENEMIES,
  quests: QUESTS,
  bagItems: BAG_ITEMS,
  classes: CLASSES,
  classWeapon: CLASS_WEAPON,
  equipment: EQUIPMENT,
  // atributos dos inimigos por nível (mesma conta do jogo) e EXP por nível do jogador
  enemyLevels: Object.fromEntries(ENEMIES.map((e) => [e.id, Array.from({ length: 100 }, (_, i) => enemyScale(e, i + 1))])),
  expToNext: Array.from({ length: 100 }, (_, i) => expToNext(i + 1)),
  // jogador nível 1 (stats.ts): vida 100 + 11/nível, ataque 10 + 1,5/nível, defesa 3 + 0,5/nível
  player: { hp: 111, atk: 11.5, def: 3.5 },
};
process.stdout.write(JSON.stringify(out));
