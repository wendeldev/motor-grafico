// Exporta os dados do Illusia (Crônicas de Lumen) em JSON, rodando o próprio código do jogo.
// Uso: esbuild dump.ts --bundle --platform=node --alias:@il=<repo>/src  (ver convert.sh)
import { STAGES, START_STAGE } from '@il/data/stages';
import { REGIONS } from '@il/data/campaign';
import { NPCS } from '@il/data/npcs';
import { BASE_GROUND, WORLD_H, GRAVITY, JUMP_SPEED } from '@il/game/terrain';

const out = {
  startStage: START_STAGE,
  world: { height: WORLD_H, baseGround: BASE_GROUND, gravity: GRAVITY, jumpSpeed: JUMP_SPEED },
  regions: REGIONS,
  stages: STAGES,
  npcs: NPCS,
};
process.stdout.write(JSON.stringify(out));
