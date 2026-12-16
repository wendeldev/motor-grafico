# Auditoria e modernização do editor (dezembro de 2026)

Este documento registra a auditoria pedida no projeto *"Simplificação, modernização e otimização completa do editor"*:
o que existia, o que foi verificado, o que mudou, as decisões técnicas e o que ainda **não** está resolvido.
Regra seguida: nada que já funcionava foi removido; projetos antigos abrem iguais (campos novos têm padrão que mantém
o comportamento anterior); cada mudança tem teste automático.

## 1. O que já existia (inventário)

| Área | Situação encontrada | Onde |
|---|---|---|
| Núcleo C++17 (mundo, física, eventos, editor) | Completo, com ~4000 verificações em `engine_tests` (AddressSanitizer) | `engine/src` |
| Renderização 2D / isométrica / 3D de blocos (GLES2) | Funcionando; teste de GPU real (Mesa) compara com o rasterizador | `render/` |
| Editor Android por toque | Barra agrupada (🎨 Arte, 🎮 Jogo, 📦 Publicar, ❓ Ajuda), **modo simples** padrão, tour, receitas | `android/editor` |
| Modelos de jogo | Plataforma (2D), Aventura vista de cima (2,5D), Mundo 3D, Exemplo, Em branco | `Project.cpp: createTemplateProject` |
| Câmera 3D | Só **órbita** (de fora). Andar "visto de cima" já era relativo ao giro da câmera | `World.cpp` |
| Tiros em 3D | **Defeito encontrado**: o projétil só saía para ±x (lado do sprite), não para onde o objeto olhava | `World::spawnProjectile` |
| Atiradores inimigos em 3D | Só miravam na horizontal do mapa 2D | `World::updateShooter` |
| Qualidade gráfica automática | Pelo **FPS** durante a partida; sempre **começava na alta** | `AutoQuality.java` |
| Biblioteca grátis | Personagens, 5 inimigos, itens, 5 tilesets 2D, fundos, sons, músicas (CC0) | `tools/biblioteca` |
| Assistente / IA | **Não existia** | — |
| Exportação | APK, AAB (Play Store, pelo GitHub Actions) e Web (Emscripten) | `tools/build_web.sh`, `.github/workflows` |

Conclusão da Etapa 4 ("é possível primeira pessoa?"): **não era**. Faltavam a câmera nos olhos, o controle de olhar,
a direção do herói presa à câmera, esconder o próprio modelo e tiros/inimigos mirando em 3D. Foi implementado (seção 3).

## 2. Interface simplificada (Etapa 2)

A base já seguia a ideia de "menos botões": modo simples por padrão, ícones com dica ao segurar o dedo, salvamento
automático, desfazer. O que mudou agora é o **ponto de partida**, que é onde o iniciante mais se perde:

- **＋ Criar novo jogo** começa por **✨ Descrever o jogo (assistente)**; depois vêm as modalidades com o rótulo
  explícito **2D · Plataforma**, **2,5D · Aventura vista de cima**, **3D · Mundo 3D** e **3D · Tiro em primeira
  pessoa** (Etapa 3: os modelos já vêm jogáveis; o assistente cria qualquer um dos quatro a partir da frase).
- Nas configurações da fase 3D, **Câmera do jogo** tem só duas opções (De fora / Primeira pessoa); os ajustes que não
  fazem sentido no modo escolhido somem (inclinação e distância só aparecem na órbita; sensibilidade e altura dos
  olhos só na primeira pessoa).
- 📚 Biblioteca ganhou a categoria **🌳 Cenário**.

Decisão: **não** reorganizar de novo a barra do editor nem renomear menus — isso quebraria o que quem já usa aprendeu
(e o guia), sem ganho claro. Mudanças grandes de layout precisam ser vistas num tablet real antes.

## 3. Primeira pessoa (Etapa 4)

| Pedido | Como ficou |
|---|---|
| Câmera em primeira pessoa | `camera3d.mode = "firstPerson"`: câmera nos olhos (`eyeHeight`, em tiles), FOV 75, balanço leve ao andar; o herói não é desenhado |
| Movimentação / pulo | O mesmo "Personagem visto de cima": cima = para a frente, lados = andar de lado; pulo como antes |
| Controle de câmera | Arrastar o dedo em área livre (180° por largura de tela × sensibilidade), analógico direito do controle, mouse com *pointer lock* na Web; olhar para cima/baixo limitado a ±70° |
| Colisões / cenários 3D | As de sempre (muros, caixas, relevo, modelos com colisão) |
| Interação | Regras de colisão/área de sempre; a ação **Câmera 3D** ganhou *Modo* (trocar durante o jogo) |
| Inimigos e combate | Tiro sai da altura dos olhos na direção da mira; inimigos atiradores miram em 3D; corpo a corpo já usava a direção |
| Controles no celular | Joystick + 🔫 + arrastar para olhar; mira no centro |
| Velocidade e sensibilidade | Sensibilidade (0,1–5) e altura dos olhos por fase; velocidade no comportamento do herói, como antes |
| Para iniciantes | Modelo pronto **3D · Tiro em primeira pessoa** e o assistente (*"fps no deserto com 8 esqueletos"*) |

Correção junto: tiros em 3D agora seguem a direção do objeto também na câmera de fora (antes só iam para ±x).

## 4. Assistente de criação (Etapa 5)

**Decisão:** o assistente roda **no aparelho, sem internet**, lendo palavras-chave em português — não chama um
modelo de linguagem. Motivos: o app não tem servidor nem chave de API (pôr uma chave dentro do APK a exporia), tem que
funcionar offline, e o resultado precisa ser **sempre um projeto válido**. Um modelo de linguagem pode ser ligado no
futuro só para *gerar o plano* (o mesmo JSON de `assistantPlan`), mantendo a montagem determinística e testada.

Fluxo (`engine/src/game/Assistant.cpp`):

1. `assistantPlan(frase)` → estilo, lugar, inimigos e quantidades, hora, neblina, água, baú, relevo, tamanho,
   dificuldade e um **resumo** ("Entendi assim: …"), mostrado antes de criar.
2. O app copia a arte que o plano pede da 📚 Biblioteca (`assistantFiles`).
3. `createAssistantProject` parte do modelo pronto do estilo (herói, botões, vida/morte já testados) e gera a fase:
   terreno (com relevo em floresta/neve/deserto), muro em volta, caminho, árvores/cactos/pinheiros/lápides, pedras,
   caixas, colunas (caverna) e muros internos (castelo), lago, inimigos longe do herói (perseguem, desviam de paredes,
   atacam), moedas, baú, fogueira com luz, luz de dia/pôr do sol/noite, neblina e a **regra de vitória**.
   A mesma frase gera sempre a mesma fase (semente derivada da frase).

Arte nova na biblioteca (gerada por código, CC0): **zumbi**, **árvore**, **pinheiro com neve**, **cacto**, **lápide**
e **blocos 3D** para floresta, caverna, castelo, neve, deserto e cemitério.

Limitações conhecidas:

- Entende só os temas, inimigos e extras da tabela do `docs/GUIA.md`; palavras fora dela são ignoradas (o resumo
  mostra o que foi entendido, e dá para mudar a frase).
- Cria um **jogo novo**; ainda não acrescenta uma fase a um projeto que já existe.
- No 2,5D (isométrico) o chão usa os blocos isométricos do exemplo (verdes) em qualquer tema; muda o fundo, os inimigos,
  os enfeites e a luz.

## 5. Qualidade automática pelo aparelho (Etapas 6 e 7)

Antes a automática começava sempre na *Alta* e descia pelo FPS. Agora começa **pelo aparelho**
(`DeviceTier.java`, Java puro e testado; leitura do Android em `DeviceInfo.java`):

| Sinal | Regra |
|---|---|
| Memória total | ≥ 4 GB → **Alta**; 2–4 GB → **Média** (qualidade normal); < 2 GB ou "low RAM" do Android → **Baixa** |
| Memória livre agora | < 400 MB → um nível abaixo |
| Processador | < 4 núcleos → no máximo Média |
| Placa de vídeo (GL_RENDERER) | Muito antiga (Mali-400, SGX, Adreno 2xx/3xx…) → Baixa; antiga (Mali-T6xx/T7xx, Adreno 4xx…) → no máximo Média |
| Resolução | Tela > 2560×1440 sem GPU de topo → no máximo Média (a resolução de desenho já é limitada por nível) |
| Temperatura (Android 10+) | Moderada → no máximo Média; grave → Baixa. **Durante o jogo**, verificada a cada 5 s: o aparelho esquentou, a qualidade desce na hora e só volta a subir quando esfria |

Depois do nível inicial, a automática por FPS continua (desce abaixo de ~45 FPS, sobe com folga, não fica
oscilando). O contador de FPS mostra o nível e o motivo. Na Web, o nível inicial usa `navigator.deviceMemory` e
`hardwareConcurrency`.

Desempenho medido (CPU, build otimizado, `tools/run_tests.sh`): plataforma com 800 objetos ≈ 0,4 ms de lógica por
quadro; isométrico com 200 inimigos usando A* ≈ 1,8 ms; vila 3D de 33 mil triângulos ≈ 2,2 ms para montar a cena na
qualidade alta (orçamento de 16,6 ms a 60 FPS).

**Carregamento em segundo plano** (feito na rodada seguinte, seção 13): ao começar ou trocar de fase, a fase lista
as imagens e modelos que usa (`World::sceneAssets`), uma thread (`AssetLoader`) decodifica PNG/GLB e a thread do
OpenGL só envia os pixels prontos para a GPU. Enquanto isso o jogo fica parado com uma barra (e "Carregando… N%" no
HUD); na Web, sem threads, o mesmo trabalho é feito aos poucos a cada quadro (8 ms por quadro).

## 6. Testes (Etapa 8)

"Não considerar uma funcionalidade concluída só porque existe um botão": cada item acima tem teste que **joga**:

| Teste | O que verifica |
|---|---|
| `engine_tests` → *Primeira pessoa* | câmera na altura dos olhos; arrastar 0,5 tela = 90°; "cima" anda para onde se olha; andar de lado não muda a mira; tiro sai na mira, voa reto e acerta o alvo; limite de ±70°; a vista sai dos olhos e um ponto à frente cai no centro da tela; o herói some na 1ª pessoa e aparece na órbita; a ação troca o modo |
| `engine_tests` → *Modelos* | o modelo `fps` abre e roda como os outros |
| `engine_tests` → *Assistente* | a frase vira o plano certo (estilo, lugar, inimigos e quantidades, hora, extras); 6 frases diferentes (2D, 2,5D, 3D, FPS) criam jogos que abrem, rodam 1,5 s sem erro, têm o número de inimigos pedido e **podem ser vencidos** (bandeira ou derrotar todos); a mesma frase gera a mesma fase; toda imagem usada existe |
| `AutoQualityTest` | 13 aparelhos-modelo (memória, núcleos, GPU, tela, temperatura) e o limite por temperatura durante o jogo |
| `test_mcp.py` | ferramenta `assistente` e `testar` com `girar` (primeira pessoa) |
| `JniSmokeTest` | `assistantPlan` + cópia dos arquivos da biblioteca + `createAssistant` pela ponte Java↔C++ |
| Web (manual, navegador sem tela) | modelo FPS compilado para WebAssembly: mira aparece, `look` gira 90°, anda e atira; cemitério à noite com luz 2D |

O que **não** foi possível testar aqui: um tablet/celular Android real (sem emulador neste ambiente). O código Java
compila contra o SDK do Android e a ponte JNI é testada numa JVM; o toque de "arrastar para olhar", o analógico
direito e a leitura de temperatura precisam ser conferidos no aparelho.

## 7. Compatibilidade

- Projetos antigos: `camera3d.mode` ausente = órbita; `sensitivity` 1; `eyeHeight` 0,6. Nada muda neles.
- A ação *Câmera 3D* ganhou o parâmetro *Modo* com padrão "Não mudar".
- Tiros em 3D mudaram de direção (agora seguem o objeto). Em fases 2D nada mudou.
- A biblioteca só ganhou itens; nenhum arquivo antigo foi alterado.

---

# Segunda rodada: checklist master "engine mobile completa" (dezembro de 2026)

Prioridades seguidas: **facilidade** (criar sem programar), **poder** (2D, 2,5D, 3D e FPS com Blueprint) e
**desempenho** (celulares e tablets). Regra de ouro: poderosa por dentro, simples por fora — nada novo aparece para
quem não procura (o Blueprint é um item do menu 🎮 Jogo; o modo simples continua o padrão).

## 8. Papéis ("equipe de agentes")

O trabalho foi feito por um único assistente, seguindo os papéis do checklist em sequência, para não duplicar sistemas
nem criar conflitos entre partes feitas em paralelo:

| Papel | O que fez nesta rodada |
|---|---|
| Arquiteto | Decidiu que o Blueprint **não** é um segundo motor de lógica: eventos viram regras do motor existente, ações e condições são as do catálogo (seção 9) |
| Programador do motor (C++) | `Blueprint.h/.cpp`: definições dos blocos, conferência, conserto, exemplos e interpretador; *correr* no movimento |
| Interface / experiência | Editor de blocos por toque (`BlueprintView`, `BlueprintEditor`, `BlueprintsDialog`), versões anteriores na tela inicial |
| IA (assistente) | O assistente gera a lógica da fase como blueprint; conserto automático de blueprints |
| Desempenho | Limites do interpretador (20 mil blocos e profundidade 200 por evento), ligações resolvidas uma vez ao carregar |
| Testes | `engine_tests` (Blueprint, Correr), `test_mcp.py`, `JniSmokeTest`, `AutoBackupTest`, Web no Chromium |
| Documentação | Este documento, `GUIA.md`, `ROADMAP.md`, `tools/mcp/LEIA-ME.md` |

## 9. Blueprint (programação visual)

**Formato** (em `project.blueprints[]`): `{id, name, scene, enabled, nodes: [{id, type, x, y, params}], links:
[{from, fromPin, to, toPin}]}`. Projetos antigos não têm a lista e continuam iguais.

**Como roda** (sem duplicar o motor de regras):
- Cada bloco **⚡ evento** (`event:<gatilho>`) vira uma regra comum ao carregar a fase (`World::compileBlueprints` →
  `addRule`). Colisão, botão, cronômetro, morte, áreas, sinais etc. usam exatamente o mesmo código das Regras.
- Blocos **ação** (`action:<tipo>`) e **condição** (`cond:<tipo>`) são gerados do catálogo: todo item "pronto" do
  catálogo tem bloco (teste confere). A ação roda por `World::runAction`; a condição por `World::evalCondition`.
- Entradas de dado ligadas viram os parâmetros da ação (convertidos para número, sim/não ou texto). Uma entrada
  **objeto** ligada no *alvo* faz a ação agir naquele objeto (ex.: *para cada zumbi* → *causar dano* nele).
- Blocos próprios: fluxo (*se/senão, sequência, repetir, para cada objeto, só uma vez, esperar*), variáveis,
  matemática e lógica, objetos (achar, ler/mudar propriedades, distância, contar), IA (*andar até*, *virar para*),
  funções (*definir* / *chamar*). 144 blocos ao todo, em 21 categorias (eram 131 em 20 antes das listas e das armas).
- *Esperar* guarda a continuação com os **uid** dos objetos (sobrevive a objetos criados/removidos); trocar de fase
  descarta esperas e "só uma vez". Laço sem fim: o evento para e o depurador mostra o aviso.
- Roda igual no editor, no APK exportado e na Web (mesmo núcleo).

**Conferência** (`validateBlueprint`): bloco desconhecido, ligação para bloco/pino inexistente, cores que não combinam,
duas ligações na mesma entrada, círculo de dados, função inexistente ou repetida, tipo de objeto/fase/som inexistente
(erros); bloco solto, evento sem nada ligado, *se* sem condição, blueprint vazio (avisos). Erros vão também para o
depurador ao jogar e para a ferramenta `validar` do MCP. **Conserto** (`repairBlueprint`) resolve sozinho o que não
precisa de decisão; o resto fica listado.

**Editor por toque**: arrastar blocos, ligar arrastando de uma bolinha a outra, puxar uma entrada para soltar,
segurar para apagar ligações, segurar no vazio para colocar bloco, pinça para zoom, arrastar o fundo, painel de
opções do bloco, duplicar, apagar, desfazer (60 passos), conferir e consertar.

## 10. Três modos, um só motor

| Modo | O que é no editor | Sistemas por dentro |
|---|---|---|
| **Fácil** | ✨ Assistente, modelos 2D/2,5D/3D/FPS, Biblioteca grátis, comportamentos prontos (*plataforma*, *inimigo*, *atirador*…), modo simples | catálogo de comportamentos + regras/blueprints gerados |
| **Visual** | 📜 Regras (QUANDO / E SE / ENTÃO) e 🧩 Blueprint (blocos ligados) | o mesmo motor de regras e as mesmas ações/condições |
| **Avançado** | opções avançadas, scripts Lua, shaders, máquina de estados, depurador ao vivo, medidor de desempenho, edição do `project.json` pelo MCP | Lua chama as mesmas ações; o depurador mostra regras e blueprints |

Tudo que um modo cria aparece nos outros: o assistente gera um blueprint editável; uma ação nova do catálogo vira
regra **e** bloco automaticamente.

## 11. Situação do checklist

| Item | Situação |
|---|---|
| Auditoria, documentação, testes automáticos | ✅ (este documento; ~5000 verificações no núcleo) |
| Interface por toque, ícones, modo simples, tour, salvamento automático, desfazer | ✅ (já existia) |
| Histórico / backups | ✅ desfazer no editor e no Blueprint; **versões automáticas** novas; cópia .zip manual |
| 2D, 2,5D, 3D (blocos, modelos .glb, relevo, luz, sombras, física) | ✅ (já existia) |
| FPS: andar, pular, **correr**, olhar, colisão, armas, **munição, recarga e troca de arma**, inimigos que perseguem e atiram, HUD, toque | ✅ |
| Blueprint: eventos, condições, variáveis (globais, do objeto e **locais**), **listas**, funções, matemática, todos os blocos das regras, toque, zoom, duplicar, apagar, exemplos, erros, integrado ao jogo | ✅ |
| Assistente: frase → fase, terreno, luz, inimigos, câmera; **gera blueprint**; **conserta blueprints** | ✅ — não acrescenta fase a um jogo existente nem gera comportamentos novos de NPC por frase |
| Otimização pelo aparelho (memória, núcleos, GPU, resolução, temperatura) | ✅ |
| Carregamento assíncrono | ✅ imagens e modelos em segundo plano, barra de carregamento (seção 13) |
| Exportar APK/AAB/Web, importar modelos, abrir projetos antigos | ✅ |
| Estúdio de Criação: texto → 3D/2D, edição, esqueleto, animações, auto-rig, spritesheet, exportar, importar, custos | ✅ local e grátis (seção 14) — sem rede neural no aparelho; nuvem opcional não testada com conta real |
| Testes em celulares diferentes | ❌ sem aparelho nem emulador neste ambiente |

## 12. Relatório final desta rodada

**Testado de verdade** (e passa em `tools/run_tests.sh`):
- Blueprint no núcleo: contas, variáveis, se/senão, repetir, para cada, esperar, funções, só uma vez, alvo ligado,
  condição como dado, os 5 exemplos (moeda dá ponto, perseguir, vitória, contagem, ataque em área) jogando de verdade,
  limite de laço sem fim, reinício de fase, conferência e conserto.
- Assistente: os 6 jogos de teste vêm com o blueprint da fase sem erros nem avisos e continuam vencíveis.
- MCP: ferramenta `blueprint` (blocos, listar, exemplo, salvar, consertar, apagar), `validar` acusando erro de
  blueprint, blueprint rodando em `testar`.
- Ponte JNI: catálogo de blocos, exemplos, conferência e conserto vindos do Java.
- Web: o projeto `projetos/floresta-zumbis` (frase do checklist + contagem regressiva) compilado para WebAssembly e
  aberto no Chromium: a mensagem de início vem do blueprint; em `testar`, o contador encerra o jogo aos 60 s.
- Correr: herói anda ~114 px/s e corre ~213 px/s segurando o botão; o modelo FPS vem com 🏃.
- Versões automáticas: intervalo, "só se mudou", limite de 15, voltar e desfazer a volta.

**Não testado** (precisa do aparelho): o editor de blocos por toque (o código compila contra o SDK do Android;
tentei simular com Robolectric, mas a rede deste ambiente bloqueia o download), o botão 🏃 na tela e a tela de versões
anteriores.

**Limitações conhecidas** (desta rodada; as três primeiras foram resolvidas na seção 13): sem carregamento
assíncrono; sem munição/recarga/troca de armas no FPS; o Blueprint não tem variáveis locais nem listas; o assistente
cria jogos novos mas não edita os existentes; versões automáticas guardam só o `project.json`.

## 13. Rodada seguinte: armas do FPS, listas e variáveis locais, carregamento em segundo plano

**Armas (FPS)** — o comportamento *Atirar projéteis* ganhou: nome da arma, *balas no pente* (0 = sem fim),
*reserva* (-1 = sem fim), *tempo de recarga*, *automática* (atira segurando), *botão de recarregar*, *botão de trocar*
e *começa com esta arma*. Várias armas = o mesmo comportamento mais de uma vez no tipo (sem sistema novo).
- O pente vazio recarrega sozinho; o botão recarrega antes; sem reserva aparece "Sem munição!".
- Trocar passa para a próxima arma que o jogador tem (a arma nova demora 0,25 s para atirar).
- Ações novas **Dar munição** e **Dar arma**; condição nova **Munição da arma** (pente, reserva ou total). Como todo
  item do catálogo, viram regra **e** bloco de Blueprint automaticamente.
- A munição do jogador fica no estado do jogo: passa para a próxima fase, volta à da entrada ao recomeçar a fase e
  entra no progresso salvo. Inimigos com pente também recarregam.
- HUD: arma e "pente / reserva" com barra de recarga (Android, no alto à direita; Web, na linha do HUD).
  Teclado: **R** recarrega, **Q** troca (Android e Web).
- O modelo FPS vem com **Pistola de energia** (12 / 48) e **Rajada** (automática, 30 / 60), botões 🔄 e 🔁 e caixas
  de munição ao lado das moedas. O tiro em primeira pessoa nasce um pouco à frente (não cobre mais a tela).

**Blueprint: variáveis locais e listas** — pino novo **qualquer** (cinza), que liga em número, texto, sim/não e objeto.
- *Ler / Mudar variável local*: vale só durante aquela execução do evento (cada função tem as suas); continua depois
  de *Esperar*.
- Listas (📋): *adicionar, trocar item, tirar item (pela posição ou pelo valor), esvaziar, item, tamanho, procurar,
  para cada item*. Posição 0 = primeiro, -1 = último. Lista **global** fica entre fases e no progresso salvo; lista
  **local** some no fim da execução.
- Objetos agora são guardados pelo **uid** (e não pela posição na lista de objetos): um objeto guardado numa lista
  continua certo mesmo se outros forem criados ou removidos; o que morreu é pulado.
- Conferência: nome vazio de lista/variável é erro; ler variável local que nenhum bloco guarda e lista local que
  nunca recebe itens são avisos. Exemplo novo: **Ataque marcado (lista)**. 144 blocos em 21 categorias.

**Carregamento em segundo plano** — `engine/src/render/AssetLoader` (uma thread; na Web, por quadro com limite de
tempo). `loadModel` passou a ler o arquivo sem segurar a trava (duas threads pedindo o mesmo modelo: uma lê, a outra
espera; testado com ThreadSanitizer). O GLRenderer pega a imagem pronta (`takeImage`) e só envia à GPU; o que não foi
pré-carregado continua sendo lido na hora, como antes. Limite de 192 MB de imagens esperando a GPU.

**Testado**: armas (pente, recarga sozinha e no botão, sem munição, troca, dar arma/munição, condição, entre fases,
recomeçar, progresso salvo, modelo FPS), listas e locais (globais e locais, objetos que morrem no meio, funções,
esperar, salvar, avisos, conserto), o exemplo novo jogando, o carregador (com e sem thread, várias threads, arquivo
faltando) e o fluxo do jogo pelo `EngineApi` com OpenGL de verdade (EGL). Na Web (Chromium): tiros 12→9, R recarrega
para 12/45, Q troca, segurar X esvazia a Rajada. Projeto de exemplo: `projetos/fps-armas`.

**Não testado** (precisa do aparelho): os botões 🔄/🔁 e o HUD de munição no tablet, a barra de carregamento num
projeto grande de verdade.

## 14. Módulo 16: Estúdio de Criação (assets 2D e 3D)

Gerar o modelo e deixá-lo **pronto para jogar** são etapas separadas no código, e todas são do núcleo C++
(`engine/src/studio/`), usadas igualmente pelo app (JNI), pelo MCP e pelos testes:

| Etapa | Onde | O que faz |
|---|---|---|
| Entender o pedido | `studioPlan` | texto em português → **ficha** JSON: tipo (53), família, papel, cores, elemento, proporções, acessórios, material, padrão, estilo, qualidade, semente. "sem X" tira acessório; tipo desconhecido gera aviso |
| Modelar | `studioBuild` | malha a partir da ficha (cilindros, esferas deformadas, caixas, lâminas), materiais PBR, textura de padrão gerada (PNG) |
| Esqueleto | builders | humanoide (12 ossos + cauda/asas), quadrúpede, aranha (8 patas), slime, voador, árvore; pesos por vértice |
| Animação | `addLibraryAnims` | biblioteca reutilizável por família: Idle, Walk, Run, Jump, Attack, Defend, Hit, Die, Special, Climb |
| Exportar | `writeGlb`, `studioGlbToGltf`, `studioExportObj` | GLB e glTF (validados no Khronos glTF-Validator: 0 erros, 0 avisos), OBJ+MTL+PNG |
| Auto-rig | `studioAutoRig` | modelo parado (GLB/glTF/OBJ) → humanoide/quadrúpede/simples, detecção de T-pose, materiais e texturas mantidos |
| Sprites 2D | `studioBakeSheet` | rasterizador em CPU (z-buffer, 3× supersampling, toon, pixel art, contorno): todas as animações, 1/4/8 direções, mesmo tamanho de quadro, fundo transparente, pés na mesma linha |
| Pôr no jogo | `studioImport` | modelo em `models/`, spritesheet + animações, tipo com comportamento pelo papel, animações de estado ligadas, versão em `studio/<nome>/vN` |
| Otimização | `studioDeviceProfile` | ≥4 GB: qualidade alta (até 12 mil triângulos, quadros de 128 px); abaixo: normal (6 mil, 96 px) |
| Custos | `studioProviders/Estimate/CheckBudget/RecordSpend` | provedores em JSON (trocáveis sem reconstruir o app), custo estimado, limites por geração e por mês, bloqueio padrão, confirmação obrigatória, registro mensal |

**Interface (toque)**: `StudioDialog.java` — pedido, 3D/2D, estilo, referência, prévia girável, animações tocando,
edição com prévia automática, nova versão, pôr no jogo, exportar, auto-rig de modelo do projeto, versões, nuvem.
`StudioCloud.java` — chave do usuário em preferências privadas do app (nunca no APK nem no projeto), tarefas da nuvem
(criar → consultar → baixar) seguindo o JSON do provedor; só roda depois do "sim".

**Economia (prioridade absoluta)**: o caminho local é grátis, offline e não exige conta de nenhum serviço. A nuvem é
desligada por padrão, mostra o custo antes, respeita os limites e diz claramente que usa internet e a conta do usuário.
Não prometemos geração ilimitada na nuvem.

**Papéis ("equipe de agentes")** — um único assistente cumpriu os papéis em sequência:

| Papel | Responsabilidade nesta rodada |
|---|---|
| Engenheiro de IA | interpretação do pedido (ficha), variações por semente, cores da referência, contrato dos provedores |
| Modelagem 3D | construtores por família, materiais e texturas de padrão, GLB/glTF/OBJ válidos |
| Animação e rigging | esqueletos, biblioteca de animações reutilizável, auto-rig |
| 2D e spritesheets | rasterizador, direções, alinhamento, pixel art |
| Integração com o motor | EngineApi/JNI, MCP `estudio`, importação como tipo jogável, versões |
| UI/UX | tela por toque, prévia girável, edição ao vivo, textos claros sobre nuvem e custo |
| Otimização Android | perfil por memória, limite de triângulos e tamanho de quadro, trabalho fora da thread da tela |
| Infraestrutura de IA local | gerador local procedural; provedores plugáveis por arquivo JSON |

**Testado** (`engine_tests`, "Estúdio", 584 verificações): todos os 53 tipos geram e carregam; os 28 com esqueleto
têm os estados do jogo e as animações mexem a pose; glTF e OBJ de ida e volta; textura de padrão; spritesheet
(tamanho, cantos transparentes, pés alinhados, 4 direções, alfa binário no pixel art); auto-rig em 3 modelos;
importação 3D e 2D jogando em fase 3D e 2D; histórico; orçamento e confirmação; perfil; cores da referência; e o fluxo
da tela chamada por chamada pela fachada `EngineApi`. Pelo MCP, o projeto `projetos/estudio-teste` recebeu orc, slime,
mago e lobo e foi jogado (`testar`/`print`).

**Limitações honestas**:
- No aparelho não há rede neural: o gerador é procedural (regras + biblioteca de formas). Ele cobre os tipos do
  catálogo; pedidos fora dele viram o tipo mais próximo (com aviso).
- Imagem de referência no aparelho dá só as **cores**; forma a partir de foto/vários ângulos só pela nuvem.
- O provedor Tripo AI foi escrito pela documentação pública e **não foi testado com conta real** (sem chave e sem
  acesso à rede dele neste ambiente). O arquivo de provedores pode ser corrigido/trocado sem novo APK.
- FBX não é gerado (formato fechado); use GLB/glTF.
- Auto-rig junta a hierarquia do modelo numa malha só e não copia mapas normal/metal-rugosidade; modelos deitados ou
  muito estranhos podem precisar do esqueleto "simples".
- A tela do Estúdio compila contra o SDK do Android, mas não foi usada num aparelho neste ambiente.

