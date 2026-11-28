# Conversor do Illusia (Crônicas de Lumen)

Transforma o jogo [illusia-2](https://github.com/wendeldev/illusia-2) (TypeScript + Three.js) num projeto do
Motor Gráfico. O resultado pronto está em `exemplos/illusia-cronicas-de-lumen.zip`. No app, use
**Importar .zip** na tela de projetos.

## Etapa 1 (feita): sprites e fases

- **Fases**: a Vila de Lumen e as 90 fases das 9 regiões. O terreno é gerado pelo próprio código do jogo
  (`generateTerrain` e `generateJungle`, com as mesmas sementes) e convertido em tiles de 16 px:
  - chão sólido com degraus;
  - plataformas e rampas de mão única (em escadinha; o herói sobe andando com **Subir degrau**);
  - lagos, escadas, baús e enfeites.
- **Visual**:
  - um tileset por região (topo, recheio e plataforma recortados dos blocos de pixel art do jogo);
  - o panorama de fundo;
  - os NPCs da vila;
  - as construções da vila e o portal, que no Illusia são desenhados por código. Eles são desenhados no
    Chromium com o mesmo código e salvos em PNG.
- **Herói**: o Guerreiro com o equipamento inicial (camadas compostas: corpo, rosto, cabelo, calça, botas,
  armadura, luvas e espada), com as animações do jogo e a física do original (velocidade 140, gravidade 1500,
  pulo 600; a tela mostra 360 px de altura).
- **Portais**: perto do portal, ✋ (Ação 1) ou ↑ leva à fase de destino. O "Mapa do mundo" da vila leva à fase 1-1
  até o mapa existir.

## Próximas etapas

2. NPCs com diálogos, missões, itens e inimigos comuns.
3. Sistema de RPG na engine (classes, nível, MP, poderes, equipamentos, loot) e os poderes de cada classe.
4. Chefes, mapa do mundo e música.

## Rodar de novo (quando o Illusia mudar)

```bash
tools/illusia/convert.sh ../illusia-2 exemplos/illusia-cronicas-de-lumen.zip       # todas as fases
tools/illusia/convert.sh ../illusia-2 teste.zip lumen,s01,s02                       # só algumas
```

Precisa de node e npm (o esbuild é baixado numa pasta temporária), Python 3 com Pillow e Playwright com Chromium.

Arquivos:
- `dump.ts`: exporta as fases e os NPCs em JSON rodando o código do jogo.
- `render.ts` e `render.cjs`: desenham as construções e o portal.
- `convert.py`: monta o projeto (`project.json` e `images/`) e o `.zip`.

Conferência: `preview.cpp` abre o projeto, anda por todas as fases, testa todos os portais e confirma que o editor
abre o projeto. Ele também grava capturas, uma vista de cada fase inteira e duas cenas jogando.

```bash
g++ -std=c++17 -Iengine/src -Iengine/third_party tools/illusia/preview.cpp build/libmgcore.a -o illusia_preview
./illusia_preview <pasta do projeto> <pasta das capturas>
```

Resultado atual: 91 fases atravessadas e 181 portais funcionando.
