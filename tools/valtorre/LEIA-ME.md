# Cinzas de Valtorre — ferramentas do jogo

Jogo 3D (bullet heaven estilo Diablo) feito com o Claude pelo servidor MCP. O projeto fica em
`projetos/cinzas-de-valtorre/` e o tablet baixa `projetos/cinzas-de-valtorre.zip` (Projetos → Baixar do Claude).

- `glb.py` — gerador mínimo de modelos low-poly .glb (caixas, cilindros, telhados, esferas; partes articuladas e
  animações por rotação de nós: idle, walk, attack, hurt).
- `modelos.py` — todos os modelos da vila e dos personagens (1 unidade = 1 metro).
- `tileset.py` — o tileset do chão à noite (grama, trilha, calçamento, muro, cemitério, água, tábuas).
- `montar.py` — monta o projeto inteiro pelo MCP (`python3 tools/valtorre/montar.py --refazer`).
  **Atenção:** `--refazer` apaga a pasta do projeto e monta de novo; mudanças feitas no tablet e recebidas com
  `receber` se perdem. Depois que o projeto passar a ser editado nos dois lados, edite pelo MCP em vez de remontar.

## História (Etapa 1)

Veja `HISTORIA.md`.
