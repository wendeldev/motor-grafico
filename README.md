# Motor Gráfico

Engine própria (núcleo em **C++**, integração Android em **Java** via **JNI**) com **editor visual por toque**
para criar jogos 2D e 2.5D diretamente num tablet Android — sem Unity, Godot ou outra engine pronta.
Bibliotecas usadas: OpenGL ES 2.0, SoundPool/MediaPlayer do Android e `stb_image` (leitura de PNG/JPG).

![Fase de exemplo desenhada pelo renderer OpenGL ES 2.0 da engine](docs/img/fase1-gles2.png)

*Captura gerada pelo próprio renderer OpenGL ES 2.0 da engine num teste automático (sem tablet).*

![Jogo montado só com a biblioteca grátis do editor](docs/img/biblioteca-jogo.png)

*Jogo montado em segundos só com a biblioteca grátis (herói, moeda com regra de pegar, blocos e fundo).*

![Fase isométrica de exemplo com sombras e blocos altos](docs/img/fase3-isometrica.png)

*Fase isométrica do exemplo (etapa 5): mesma lógica de grade, desenho projetado, sombras projetadas.*

![Fase 3D de blocos do exemplo](docs/img/fase4-3d.png)

*Fase 3D do exemplo (etapa 6), desenhada pelo renderer OpenGL ES da engine: blocos em perspectiva,
sprites em pé virados para a câmera, sombras e modelos 3D importados (árvores e pedras .glb/.obj, baú
com textura embutida).*

## O que já funciona (etapas 1 a 6)

| Recurso | Situação |
|---|---|
| Importar imagens (PNG/JPG) e definir a grade de quadros da spritesheet | pronto |
| Editor de animações (tocar nos quadros na ordem, FPS, loop, pré-visualização) | pronto |
| Mapa por tiles com várias camadas, pintar/apagar arrastando o dedo | pronto |
| Zoom e movimento com dois dedos (pinça), desfazer/refazer | pronto |
| Pincel de 1 a 5 tiles, retângulo, balde e conta-gotas | pronto (etapa 2) |
| Colisão por tile (sólido / mão única / sem) e tiles animados, definidos no tileset | pronto (etapa 2) |
| Copiar/colar objetos, duplicar objetos, animações e regras, variáveis por instância | pronto (etapa 2) |
| Miniaturas nas listas e pré-visualização arrastável dos botões touch | pronto (etapa 2) |
| Colocar, arrastar, duplicar e excluir objetos; painel de propriedades | pronto |
| Objetos a partir de modelos: personagem de plataforma, visto de cima, inimigo, coletável, bloco | pronto |
| Comportamentos configuráveis (velocidade, gravidade, pulo, vida, dano, alcance…) | pronto |
| Animações por estado (parado, andando, pulando, caindo, atacando, levando dano) | pronto |
| Inimigos que patrulham, perseguem e atacam | pronto |
| Eventos visuais: QUANDO → E SE → ENTÃO (ex.: tocar moeda → +1 no inventário → remover) | pronto |
| Vida, dano, itens, equipamentos (bônus), missões, troca de fase | pronto |
| Botões touch configuráveis (andar, pular, atacar, ações) | pronto |
| Câmera que segue, paralaxe, ordenação por Y e elevação Z (2.5D com sprites) | pronto |
| Sons e música por fase | pronto |
| Jogar dentro do editor, salvar, reabrir e continuar editando | pronto |
| HUD do jogo editável: vida (corações ou barra), itens com ícone, variáveis, missões, textos | pronto (etapa 4) |
| Diálogos com NPC e escolhas ligadas às regras | pronto (etapa 4) |
| Tela de título (Jogar / Continuar) e tela de fim (Jogar de novo) | pronto (etapa 4) |
| Salvar e carregar o progresso do jogador | pronto (etapa 4) |
| Projéteis e inimigos atiradores, plataforma móvel, escada, busca de caminho (A*) | pronto (etapa 4) |
| Gatilhos "entrar numa área", "fim da animação", "escolha no diálogo"; tremer a câmera | pronto (etapa 4) |
| Fases isométricas (desenho, câmera, controles e editor por toque) | pronto (etapa 5) |
| Sombras projetadas, zoom de câmera nas regras | pronto (etapa 5) |
| Atlas de texturas (fase inteira em 1 chamada de desenho), descarte fora da tela, contador de FPS | pronto (etapa 5) |
| Exportar APK independente do jogo, no próprio tablet (nome, identificador, versão, ícone, chave pessoal) | pronto (etapa 3) |
| Fases 3D de blocos: perspectiva, profundidade, sprites em pé, câmera que segue/gira, "Ver em 3D" no editor | pronto (etapa 6) |
| Importar modelos 3D estáticos (.glb/.gltf com cores e texturas embutidas, .obj + .mtl) | pronto (etapa 6) |
| Animação de modelos 3D (esqueleto e nós do glTF) ligada aos estados do personagem | pronto (etapa 6) |
| Pulo/altura do chão em 3D, mistura suave entre animações | pronto (etapa 6) |
| Iluminação dinâmica (sol, ambiente, até 8 luzes pontuais) e sombras reais | pronto (etapa 6) |
| Editar direto na vista 3D (pintar, apagar, colocar, selecionar e arrastar tocando na perspectiva) | pronto (etapa 6) |
| Céu em degradê e neblina configuráveis | pronto (etapa 6) |
| Morph targets (deformação: expressões faciais) por animação ou pelas regras | pronto (etapa 6) |
| Materiais PBR (metal/rugosidade, mapa de normais, emissivo), sombras reais de sprites, até 64 luzes | pronto (etapa 6) |
| Sombras das luzes pontuais (tochas, lampiões; até 4 ao mesmo tempo) | pronto (etapa 6) |
| Reflexos do cenário nos metais (mapa de ambiente) | pronto (etapa 6) |
| Oclusão de ambiente (cantos dos blocos; textura de oclusão dos modelos) | pronto (etapa 6) |
| Transparência (vidro em modelos, camadas transparentes, água que reflete e ondula) | pronto (etapa 6) |
| Refração (água, vidro com transmissão) e sombra de contato sob os objetos | pronto (etapa 6) |
| Qualidade gráfica ajustável no jogo (baixa, média, alta) | pronto (etapa 6) |
| Linha de visão (condição e inimigo) e troca manual de animação | pronto |
| Profundidade da água e cáusticas | pronto (etapa 6) |
| Partículas (fogo, fumaça, poeira, faíscas, chuva, neve, personalizadas) | pronto |
| Caminhos de patrulha (ferramenta Caminho, comportamento Seguir caminho) | pronto |
| Menu de pausa e inventário (usar e equipar itens) | pronto |
| Controle bluetooth (gamepad) e teclado | pronto |
| Andar em 360° (joystick na tela e analógico, velocidade pela inclinação) | pronto |
| Tremor de câmera, câmera lenta, congelar (hit-stop) e vibrar | pronto |
| Transições entre fases (escurecer, cortina, círculo no jogador) | pronto |
| Animação suave: mover, girar, tamanho, transparência (curvas e repetição) | pronto |
| Terreno automático (auto-tile 3×3 e 16: bordas e cantos sozinhos) | pronto |
| Máquina de estados visual para inimigos (vagar, perseguir, fugir, voltar...) | pronto |
| Diálogos com ramos (condições, variáveis) e missões com objetivos e recompensas | pronto |
| Minimapa no HUD (marcas, modo explorado) | pronto |
| Editor de efeitos sonoros (sem arquivo) e som 3D/posicional, sons ambiente | pronto |
| Scripts em Lua opcionais (funções chamadas pelas regras, seguros) | pronto |
| Subir degrau andando (rampas em escadinha) | pronto |
| RPG: classes, nível e EXP, atributos, fórmula de dano, combo, inimigos por nível | pronto |
| Poderes (8 efeitos, MP, recarga, botões com recarga) | pronto |
| Chefes (habilidades com aviso, fúria, barra de vida) | pronto |
| Illusia convertido inteiro (91 fases, inimigos e chefes, NPCs, missões, RPG, 24 poderes, mapa, música) — `exemplos/` | pronto |
| Corte automático de spritesheet (quadros e animações por linha) | pronto |
| Editor de pixel art (sprites e tiles, quadros, pele de cebola) | pronto |
| Cutscenes (câmera, falas, esperas, movimentos, escurecer, ações) | pronto |
| Terreno com relevo (morros e vales; ferramenta Relevo) | pronto |
| Colisão pela forma do modelo 3D (e ficar em pé em cima) | pronto |
| Editor para iniciantes: novo jogo por modelo jogável, menus agrupados e explicados, tour guiado, receitas, modo simples | pronto (etapa 7) |
| Salvamento automático, "Desfazer" depois de excluir, dica da ferramenta no mapa, ícone do app | pronto (etapa 7) |
| Desempenho: geometria 3D estática em cache, luzes, A*, dano por contato e jogador sem buscas repetidas; `-O2` no Android | pronto (etapa 7) |
| Qualidade automática pelo FPS (padrão dos jogos exportados) | pronto (etapa 8) |
| Fontes de texto próprias (.ttf/.otf) no HUD, diálogos, menus e títulos | pronto (etapa 8) |
| Efeitos de tela (brilho, cor, vinheta, pixelado, TV antiga, sépia...) com predefinições e regra com transição | pronto (etapa 8) |
| Shaders de tela escritos pelo usuário (com 7 exemplos prontos) | pronto (etapa 8) |
| Luzes 2D: fases escuras iluminadas por tochas e lampiões | pronto (etapa 8) |
| Física de verdade: caixas que tombam, bolas, atrito, quique, pilhas, juntas (dobradiça, haste, corda, mola) | pronto (etapa 8) |
| Objetos compostos reutilizáveis (editar um muda todas as cópias) | pronto (etapa 8) |
| Vídeos (abertura, cenas) em tela cheia por regra | pronto (etapa 8) |
| Depurador visual ao testar (pausar, quadro a quadro, câmera lenta, variáveis, regras disparadas) | pronto (etapa 8) |
| Telas de interface próprias (menus, lojas, placares) com botões que executam ações | pronto (etapa 8) |
| Navegação 3D por malha (escadas, plataformas, pontes, relevo) | pronto (etapa 8) |
| Animação 2D por ossos (boneco pronto e animações automáticas) | pronto (etapa 8) |
| Biblioteca grátis de arte e sons (40 itens originais, CC0) | pronto (etapa 8) |

A lista completa do que está **pronto** e do que está **planejado** (comportamentos, gatilhos, condições e ações)
fica no catálogo `engine/src/game/Catalog.cpp`; o editor mostra os planejados como "(em breve)" e não deixa usá-los.

## Criar jogos com o Claude (MCP)

O servidor MCP em `tools/mcp/` deixa o Claude criar e editar projetos com o próprio núcleo da engine (pintar tiles,
colocar objetos, testar a fase jogando, tirar prints) e publicar em `projetos/<nome>.zip`. No editor, **Baixar do
Claude** traz o projeto para o tablet, e **Enviar ao Claude** devolve. Detalhes em `tools/mcp/LEIA-ME.md`.

## Como instalar no tablet

O APK é compilado pelo GitHub Actions a cada push (workflow `build`):

1. No GitHub, abra **Actions → build → a execução mais recente → Artifacts**.
2. Baixe `motor-grafico-editor-apk` (um .zip com o `.apk` dentro), extraia e abra o `.apk` no tablet.
3. Permita "instalar apps desconhecidos" para o navegador/gerenciador de arquivos quando o Android pedir.

Os APKs são assinados com uma **chave de depuração fixa** (`android/keystore/debug-pessoal.jks`, senha pública
`android`) para que cada versão nova instale por cima da anterior **sem apagar seus projetos**. Ela serve para uso
pessoal. Para a **Play Store**, o workflow `play-store` gera o `.aab` assinado com a sua chave de envio, e o
workflow `web` exporta o jogo para o navegador (passo a passo em `docs/GUIA.md`, seção "Publicar").

Os projetos ficam em `Android/data/com.motorgrafico.editor/files/projetos/`. Faça **Backup .zip** na tela inicial
antes de desinstalar o app.

## Compilar no computador

```bash
# Testes do núcleo (Linux): física, eventos, editor por toque, salvar/abrir, OpenGL ES, JNI
sudo apt install cmake g++ libgles-dev libegl-dev libegl-mesa0 openjdk-17-jdk
tools/run_tests.sh

# APKs (precisa do Android SDK com NDK 27.2.12479018 e CMake 3.22.1)
cd android
./gradlew assembleDebug
# editor/build/outputs/apk/debug/editor-debug.apk  e  player/build/outputs/apk/debug/player-debug.apk
```

## Estrutura

```
engine/            núcleo C++17, sem dependência de Android (testável no Linux)
  src/core/        JSON, matemática
  src/game/        modelo do projeto, catálogo, runtime (física, comportamentos, eventos)
  src/render/      DrawList, montagem da cena (camadas, paralaxe, Y-sort), OpenGL ES 2.0, rasterizador de teste
  src/editor/      ferramentas do editor, gestos (pinça), desfazer/refazer
  src/api/         fachada única + ponte JNI
  tests/           testes automáticos (núcleo, renderer GLES2 com EGL, JNI numa JVM)
android/
  runtime/         biblioteca: NativeBridge, GameView (GLSurfaceView), botões touch, HUD, som
  editor/          app do editor visual (instalável)
  player/          app que só roda um jogo — base da exportação para APK independente
tools/             gerador dos sprites/sons de exemplo, script de testes
docs/              guia de uso, arquitetura, roteiro, relatório de testes
```

## Documentação

- [Guia do editor no tablet](docs/GUIA.md) — o passo a passo da primeira entrega.
- [Arquitetura](docs/ARQUITETURA.md) — C++/Java/JNI, formato do projeto, como o editor e o jogo compartilham o núcleo.
- [Roteiro por etapas](docs/ROADMAP.md) — incluindo a exportação para APK e a avaliação para iOS/iPadOS.
- [Testes](docs/TESTES.md) — o que foi verificado automaticamente e o que ainda depende de teste no tablet.
