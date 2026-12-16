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

Não feito nesta etapa (de propósito, para não arriscar a estabilidade sem testar num aparelho):
**carregamento assíncrono** de texturas/modelos. Hoje a fase carrega tudo ao abrir (é rápido nos projetos de
exemplo). Se projetos grandes demorarem para abrir, o próximo passo é decodificar PNG/GLB numa thread de fundo e só
enviar à GPU na thread do OpenGL.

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
