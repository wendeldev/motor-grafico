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

## Etapa 2 (feita): diálogos, missões, itens e inimigos

- **Inimigos comuns** das 9 regiões (lodos, lobos, morcegos, golens, cogumelos...):
  - sprite do jogo, velocidade e alcance do original;
  - vida e dano calculados com as fórmulas do Illusia (`enemyScale` e `baseDamage`) na força do meio da região.
    O Guerreiro nível 1 precisa do mesmo número de golpes que no jogo.
  - As ondas viram inimigos espalhados logo depois do ponto onde cada onda começava. Os morcegos voam.
  - Chefes, chefes intermediários e mini-chefes ficam para a etapa 4.
- **Ouro e EXP** a cada inimigo derrotado (valores do jogo), e **drops** de equipamento com a chance do jogo.
- **Fase vencida**: com todos os monstros derrotados aparece a mensagem e o portal para a próxima fase abre.
  Antes disso, ele avisa "Derrote todos os monstros".
- **Itens**:
  - ouro;
  - poções (as de vida curam como no jogo: 40%, 70% ou tudo);
  - itens de missão;
  - equipamentos com ícone, em que o ataque da peça soma no golpe e a vida soma na vida máxima.
  - O jogo começa com a Espada de Treino equipada.
- **Missões**: as 22 missões da Ferreira Brida, do Curandeiro Taro e da Capitã Ivy, em sequência por NPC.
  - Os objetivos têm contador: "Derrote 15 lobos", "Junte 5 Mapas Rasgados", "Vença a fase X".
  - Algumas só aparecem depois de vencer uma fase.
  - Ao concluir: ouro, EXP, item e a fala de agradecimento.
- **Diálogos** (✋ ou ↑ perto do NPC): falas do jogo e um menu com as missões.
  - Ao oferecer uma missão: Aceitar ou Agora não. Durante a missão, o NPC mostra o progresso.
  - Brida vende poções e equipamentos (só espadas, a arma do Guerreiro) com o ouro.
  - Taro cura.
- **HUD**: barra de vida, ouro, EXP, missões e minimapa.

## Etapa 3 (feita): sistema de RPG

Usa o RPG e os poderes da engine (recursos novos, servem para qualquer jogo):
- **3 classes** com os atributos do Illusia (vida, MP, ataque, defesa e crítico, mais o ganho por nível, vezes os
  multiplicadores de cada classe) e a curva de EXP do jogo (34 × nível^1,27).
- **Inimigos** com os atributos base do jogo e o **nível de cada fase** (fases 1–5 = níveis 1–5, depois +2). Vida,
  ataque e EXP crescem pelas curvas do Illusia. EXP e ouro são automáticos.
- **Dano** pela fórmula do jogo (ataque² ÷ (ataque + 0,9 × defesa), ±10%, crítico ×2). Os equipamentos dão
  ataque, defesa, vida, MP e crítico.
- **Combo de 3 golpes** (o último bate 1,6×) com as animações atk1, atk2 e atk3.
- **24 poderes** (8 por classe), com custo de MP, recarga, nível e a animação do jogo:
  - corpo a corpo vira corte; investida e teleporte viram investida;
  - projéteis, ondas e tornado viram projétil; redemoinho, explosões e círculo viram área;
  - erupções e meteoros viram chuva; o veneno vira área com vários acertos;
  - cura, escudo e clone viram cura, escudo e fúria.
  - Os 4 botões ①②③④ evoluem com o nível: no nível 9 o Corte Horizontal vira Onda de Choque, e assim por diante.
- **Trocar de classe** com a Ivy: Guerreiro, Maga ou Assassino. Muda a aparência (camadas da classe), os poderes, a
  arma inicial e a loja da Brida (só a arma da classe).
- **HUD**: nível e classe, barras de vida, MP e EXP, ouro e números de dano.
- Simplificação: o ataque básico da Maga é corpo a corpo de curto alcance (no jogo é um disparo). Os poderes dela
  são à distância.

## Próximas etapas

4. Sistema de RPG na engine (classes, nível, MP, poderes, equipamentos, loot) e os poderes de cada classe.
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

Resultado atual: 91 fases atravessadas e 181 portais funcionando. Também confere uma luta completa na 1-1 (todos
os monstros derrotados, ouro e EXP, fase vencida), o portal trancado na 1-2, aceitar a 1ª missão da Ivy e comprar
uma poção da Brida. Na etapa 3 também confere subir de nível na 1-1 usando poderes e trocar para Maga com a Ivy.
