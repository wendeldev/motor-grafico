# Roteiro por etapas verificáveis

Cada etapa termina com algo que dá para usar no tablet e com testes automáticos novos.

## Etapa 1 — experiência completa mínima ✅ (esta entrega)

Importar sprites, montar e salvar uma fase com tiles e camadas, personagem e inimigo com comportamentos
prontos, regras visuais, jogar no editor com botões touch, reabrir e continuar editando.
Ver [TESTES.md](TESTES.md) para o que foi verificado e o que falta testar no tablet.

## Etapa 2 — conforto de edição ✅

- Balde (preenche região contínua), retângulo (aplica ao soltar; pinça cancela), pincel de 1 a 5 tiles,
  conta-gotas (volta sozinho para Pintar).
- Colisão por tile no tileset (padrão da camada / sólido / mão única / sem), válida em qualquer camada que
  use aquele tileset; tiles animados (também animam no editor).
- Miniaturas (animadas) de objetos, animações e sprites nas listas; copiar/colar objetos no mapa;
  duplicar tipos de objeto, animações e regras.
- Variáveis por instância no painel de propriedades (sobrescrevem as do tipo; botão para voltar ao padrão).
- Pré-visualização dos botões touch na proporção da tela do tablet; arrastar para posicionar.

Ficou para depois: pincel circular, seleção de área para copiar trechos do mapa, copiar regras entre projetos.

## Etapa 3 — exportação para APK independente ✅

**Onde compila:** no próprio tablet, **sem internet e sem compilar código**. O jogo é só dados
(`project.json`, imagens, sons); o código já existe pronto no app `player`. Como funciona:

1. O build gera o `player` no flavor **template** (APK modelo) e o embute no editor em `assets/export/`.
   O modelo tem textos "reserva" longos no manifesto: identificador, nome e versão.
2. No tablet, **Exportar APK** copia o modelo, troca os textos reserva no `AndroidManifest.xml` binário
   (mesmo espaço, nenhum deslocamento muda), troca o ícone pelo quadro escolhido e coloca o projeto em
   `assets/game/` (`android/editor/.../export/`).
3. Assina com **apksig** (esquemas v1 + v2) usando uma **chave pessoal** gerada no tablet (RSA 2048,
   certificado próprio de 30 anos), com backup/restauração em .zip.
4. Abre o instalador do Android, compartilha ou salva o APK onde você escolher.

Cada exportação aumenta sozinha o número da versão, para o jogo instalado aceitar a atualização.

Limites conhecidos: identificador de até 64 caracteres; nome de até 59 bytes (acentos contam 2);
o ícone é um PNG único (o Android redimensiona); jogos exportados levam as bibliotecas de todas as
arquiteturas (~5 MB). Para a **Play Store** ainda será preciso um AAB e uma chave de upload, que pode
ser feito por um serviço externo (GitHub Actions) numa etapa futura.

## Etapa 4 — interface do jogo e conteúdo ✅

- **HUD editável** (painel HUD): vida em corações ou barra, um item com ícone, lista do inventário,
  variável global, missões e textos; posição arrastando na pré-visualização, tamanho e cor.
- **Diálogos** (painel Diálogos): falas com quem fala + texto e até 4 escolhas. Ação "Mostrar diálogo"
  (pausa o jogo), gatilho "Quando escolher no diálogo" e variável global `escolha_<id>`.
- **Tela de título** (painel Título) com Jogar/Continuar no jogo exportado; **tela de fim** pela ação
  "Mostrar tela de fim", com "Jogar de novo".
- **Salvar/carregar progresso**: fase, inventário, equipamentos, variáveis e missões (um arquivo por jogo);
  condição "Existe progresso salvo".
- **Comportamentos**: Projétil e Atirar projéteis (jogador pelo botão, inimigo sozinho no alcance; o tiro
  herda o time), Plataforma móvel (vai e volta, carrega quem está em cima, sólida por cima), Escada,
  e busca de caminho (A*) no Inimigo visto de cima.
- **Gatilhos**: entrar numa área, fim de animação (animações sem repetição), escolha no diálogo.
  **Ação** tremer a câmera. **Condição** "está tocando em".

Continuam planejados: trocar animação manualmente, linha de visão. O projeto de exemplo ganhou um guia
que conversa, um elevador, salvamento ao chegar na fase 2, tela de fim e tela de título.

## Etapa 5 — 2.5D avançado e desempenho ✅

- **Fases isométricas** (Fases → Projeção): a lógica continua numa grade retangular (física, colisão,
  A*, regras); só o desenho, a câmera e o toque no editor passam pela projeção. Tiles com losango na base
  do quadro; quadros mais altos viram blocos com volume, desenhados de trás para a frente. Objetos
  ordenados por profundidade. "Visto de cima" gira os botões para "cima" subir na tela.
- **Sombras projetadas** por tipo de objeto (ficam no chão quando o objeto tem altura Z).
- **Zoom de câmera** pela ação "Zoom da câmera", com transição suave.
- **Desempenho**: atlas de texturas no OpenGL (páginas 2048², bordas repetidas) — a fase de exemplo sai
  em 1 chamada de desenho; descarte de tiles/objetos fora da tela; recálculo de caminho espalhado entre
  quadros (pior quadro com 200 inimigos usando A*: 53 ms → ~5 ms); contador de FPS no modo Jogar do
  editor (botão "FPS ao jogar"); benchmark automático (`engine_bench`).
- **Editor rápido em projetos grandes** (ex.: Crônicas de Lumen, 1,6 milhão de tiles): a interface não
  copia mais o projeto inteiro a cada toque — o título e a fase vêm do estado, e painéis/diálogos usam uma
  cópia leve sem os tiles (`getProjectLite`; ao aplicar, os tiles são recolocados pela fase/camada, até em
  fase duplicada ou redimensionada). O desfazer guarda o projeto em pedaços (uma parte por fase) e
  reaproveita as fases que não mudaram: pintar não copia mais 5,8 MB por toque, e 60 passos de desfazer
  deixaram de ocupar ~350 MB.

Ficaram para depois: tiles altos se misturando na ordem de profundidade com os objetos (hoje cada camada
é desenhada inteira; use blocos em camada abaixo dos objetos), câmera com limites por área, e medir de
fato no tablet com o contador de FPS.

## Etapa 6 — 3D (primeira parte: 3D de blocos) ✅

- **Projeção "3D"** por fase (Fases → Projeção): câmera em perspectiva com buffer de profundidade.
  Camadas de tiles com **altura** viram blocos (muros, caixas, pilares), com **elevação** opcional; altura 0
  é chão. Faces escondidas entre blocos vizinhos não são geradas; cada lado tem um tom (luz fixa).
- **Objetos como sprites em pé** (billboards) virados para a câmera, com sombra no chão; animações,
  comportamentos, regras, HUD, diálogos e progresso funcionam igual.
- **Câmera 3D** que segue o objeto com "Câmera segue"; giro/inclinação/distância/campo de visão por fase
  e ação "Câmera 3D" (ex.: botão que gira 90°). "Visto de cima" anda relativo à câmera.
- **Editor**: a fase é editada vista de cima (como hoje) e **Ver em 3D** mostra a fase em perspectiva,
  girando com um dedo e aproximando com pinça.
- Renderer: segundo programa GLES2 (matriz 4×4, profundidade, recorte de transparência dos sprites,
  sombras translúcidas depois), reaproveitando o atlas. Exemplo: "Fase 4 (3D)".

**Importação de modelos 3D ✅** (botão *Modelos 3D*): glTF 2.0 (.glb, ou .gltf com dados em arquivo ou
data: URI) e Wavefront .obj com .mtl. Malhas de triângulos, hierarquia de nós (matriz ou posição/rotação/
escala), cor e textura base do material (inclusive PNG embutido no .glb), normais (calculadas se faltarem),
luz fixa calculada pelas normais. Um tipo de objeto escolhe um modelo: em fases 3D ele substitui o sprite,
apoiado no chão, com altura ajustada à caixa de colisão (× escala) e virado para onde anda; em fases 2D
continua o sprite. Mensagens claras para arquivos não suportados (ex.: compressão Draco).

**Animação de modelos ✅**: animações do glTF por esqueleto (skin: juntas, pesos, matrizes de ligação;
calculado na CPU) e por nós (peças que giram/movem); interpolação linear, degrau e cúbica (aproximada
pelos valores). Cada estado do personagem (parado, andando, pulando, caindo, atacando, levando dano,
escada) toca uma animação: reconhecida pelo nome (Idle, Walk/Run, Jump, Attack/Punch, Hit, Climb) ou
escolhida no painel Objetos. Parado/andando/escada repetem; pulo, ataque e dano tocam uma vez.
No "Ver em 3D" do editor os modelos animam o estado "parado". Exemplo: boneco com esqueleto (Idle, Walk,
Attack) como herói da Fase 4 e moedas 3D girando.

**Pulo em 3D e chão com alturas ✅**: altura (z) e gravidade para quem se move em fases 3D; pulo no
"visto de cima"; chão = topo do bloco mais alto embaixo; degraus baixos sobem andando; queda ao sair da
beirada; blocos barram só quem está abaixo do topo (e acima da base: dá para passar sob pontes); quem
começa em cima de um bloco já nasce apoiado; animações de pulo/queda; sombra no chão embaixo.

**Transição suave entre animações ✅**: ao trocar de estado, a pose anterior (continuando no tempo) é
misturada com a nova durante um intervalo configurável por tipo (padrão 0,18 s).

**Iluminação dinâmica e sombras reais ✅**: luz por pixel com normais (blocos e modelos): sol com
direção, altura, força e cor; luz ambiente; mapa de sombras do sol (2048², profundidade em RGBA, funciona
em qualquer GLES2, 4 amostras para suavizar) seguindo a câmera; até 8 luzes pontuais (comportamento *Luz*:
cor, alcance, força, tremular), as mais próximas da câmera. Sprites em pé não projetam sombra real (usam a
redonda).

**Editar direto na vista 3D ✅**: o toque vira um raio da câmera que para no topo dos blocos da camada
ativa (ou na base dela) ou, numa camada de objetos, na altura do que há na célula; pincel, borracha, balde,
retângulo, conta-gotas, colocar e selecionar/arrastar funcionam na perspectiva; objetos são tocados pela
silhueta em pé (vence o mais perto da câmera); dois dedos giram e aproximam; desfazer funciona igual.

**Céu e neblina ✅**: céu em degradê (alto → horizonte) com o horizonte calculado pela câmera (some ao
olhar para baixo); neblina linear por distância da câmera, na cor do horizonte (ou do fundo sem céu).

**Morph targets ✅**: alvos de deformação do glTF (posição e normal), pesos padrão da malha e do nó, nomes
(`extras.targetNames`), animação de pesos ("weights", linear/degrau/cúbica), aplicados antes do esqueleto;
ação *Deformação do modelo 3D* (nome, intensidade, transição) por objeto; nomes listados no editor.

**Materiais PBR ✅**: metal/rugosidade (fatores e textura G/B), GGX + Smith + Fresnel de Schlick, mapa de
normais em espaço tangente (tangentes do arquivo ou calculadas pelas UVs, convenção do glTF), emissivo
(fator e textura); metais refletem o céu da fase (aproximação, sem mapa de ambiente). Blocos, sprites e .obj
continuam com a luz difusa simples.

**Sombras reais de sprites em pé ✅**: cada sprite projeta a silhueta recortada (virada para o sol) no mapa de
sombras; o sprite visível não é escurecido pela própria silhueta.

**Mais de 8 luzes ✅**: até 64 luzes pontuais na cena; lotes alcançados por mais de 8 são divididos em pedaços
de 4×4 tiles e cada pedaço recebe as 8 que mais o alcançam.

**Sombras das luzes pontuais ✅**: mapa de sombras em cubo (6 faces de 256², distância até a luz em RGBA,
4 amostras) para até 4 luzes com sombra perto da câmera (3 se o aparelho tiver só 8 unidades de textura);
cada face desenha só o que está no alcance da luz; opção por luz e por fase; sprites usam a silhueta.

**Reflexos com mapa de ambiente ✅**: a cena (com luz e sombras) é desenhada num cubo de 128² por face a
partir de um ponto 1,5 tile acima do alvo da câmera, com o céu em degradê atrás; uma face por quadro (as 6
quando a câmera pula longe); mipmaps dão o borrado dos materiais ásperos. Só materiais PBR usam (metais e
superfícies lisas). Limite: reflexo "do infinito" (sem correção de paralaxe), então objetos muito perto do
metal aparecem um pouco deslocados; o cubo atualiza com ~6 quadros de atraso.

**Oclusão de ambiente ✅**: blocos e chão com oclusão por vértice ("estilo blocos": dois lados e a diagonal
de cada canto, contra todas as camadas com altura e o chão), com a diagonal do quadrado escolhida para o
degradê não entortar; força ajustável por fase; textura de oclusão do glTF (canal R, força) nos modelos.
Afeta só a luz indireta (ambiente, reflexos, luz de preenchimento das tochas), não a luz direta.
Não há oclusão em espaço de tela (SSAO): pesada demais para GLES2 no tablet e exigiria textura de profundidade.

**Transparência (vidro, água) ✅**: modos do glTF — OPAQUE (alfa ignorado), MASK (recorte com alphaCutoff) e
BLEND (mistura); transparentes iluminados (luz, sombras recebidas, reflexo, Fresnel que aumenta reflexo e
opacidade nos ângulos rasantes), ordenados de trás para a frente por triângulo e por lote, sem projetar
sombra; camadas de tiles com opacidade < 1 transparentes; camada de **água** (reflete, ondulação animada na
normal, não serve de chão). Exemplo: lago da Fase 4. Limite: a ordenação é por triângulo (peças que se
cruzam podem trocar de ordem num quadro); a água não refrata nem tem espuma.

**Refração ✅**: a cena opaca é copiada para uma textura antes dos transparentes; água e vidro com
transmissão (`KHR_materials_transmission`) leem essa cópia deslocada pela inclinação da superfície (ondas,
mapa de normais) e tingida pela cor do material. Limites: transparentes atrás de outro transparente não
aparecem na refração; não há profundidade da água (o tom não escurece com a profundidade).

**Sombra de contato ✅**: com sombras reais, uma mancha suave sob cada objeto (pegada = caixa de colisão),
proporcional à oclusão de ambiente, que some com a altura do pulo. Um lote só, para não pesar.

**Qualidade gráfica ajustável ✅**: baixa/média/alta no jogo (botão ⚙, salva no aparelho) e no editor;
nível inicial do jogo exportado no projeto. Cada nível desliga efeitos na montagem da cena (sombras reais,
luzes com sombra, reflexos, refração, oclusão), reduz os mapas de sombra (2048/1024, cubos 256/128) e a
resolução de desenho (100/85/70%, com os toques corrigidos).

**Linha de visão ✅** (condição e opção do inimigo): segmento entre os olhos e o alvo, percorrido em passos de
¼ de tile; 2D: tiles sólidos tapam (mão única não); 3D: só blocos acima da linha dos olhos (e abaixo da base de
pontes não); alcance e cone frontal; por tipo, quem enxerga vira "o próprio" nas ações.

**Trocar animação manualmente ✅**: animação de sprite e/ou do modelo 3D por cima da automática; uma vez,
por um tempo ou repetindo; volta sozinha ao automático.

Com isso, o catálogo não tem mais itens "planejados".

**Profundidade da água e cáusticas ✅**: distância de cada canto até a margem (busca em largura, até 4 tiles)
vira profundidade; absorção exponencial (Beer-Lambert) escurece a cor para a do fundo e aumenta a opacidade;
chão embaixo da água recebe cáusticas animadas (padrão procedural de ondas cruzadas) proporcionais ao sol e à
sombra. Limite: a profundidade é visual (o chão continua plano embaixo), não a distância real até o fundo.

**Partículas ✅**: comportamento com 6 tipos prontos e personalizado, modos sempre/ao pular/ao aterrissar/ao
andar, vários por objeto; chuva e neve na área da câmera; ação de rajada; simulação no World (gravidade, arrasto,
vento da neve, morrem no chão), até 2500; desenho 2D/iso (quads, brilho aditivo) e 3D (de frente para a câmera,
chuva em riscos), menos partículas nas qualidades menores.

**Caminhos de patrulha ✅**: caminhos por fase no projeto (pontos, fechado); ferramenta Caminho no editor
(adicionar, arrastar, desfazer; 2D, iso e 3D; desenho em amarelo/azul); comportamento Seguir caminho (velocidade,
dar a volta / ir e voltar / parar, espera) para objetos sem física, plataformas móveis (levam quem está em
cima) e inimigos (patrulha; com gravidade, só em x).

**Pausa e inventário ✅**: botão ⏸ e "voltar" do Android abrem a pausa (jogo parado; volta pausado ao reabrir o
app); inventário com ícones, Usar (cura, consumível, gatilho "Quando usar item") e Equipar/Desequipar; opções
gráficas e recomeçar no mesmo menu.

**Controle bluetooth e teclado ✅**: mapeamento em Java puro (testado fora do aparelho): direcional, analógico
com zona morta, A/B/X/Y/L1/R1, Start = pausa; várias fontes segurando a mesma entrada; teclado (setas, WASD,
espaço, Z/X/C/V, Esc); menus navegáveis com o direcional (A confirma, B volta); botões de toque escondidos ao
usar o controle.

**Sensação de jogo ✅**: tremor de câmera que diminui até parar (2D e 3D); câmera lenta e congelar por um
instante contados em tempo real (o passo fixo da física continua); vibrar o aparelho (permissão VIBRATE,
ignorado sem vibrador).

**RPG, núcleo ✅**:
- classes com atributos e ganho por nível, curva de EXP e subir de nível (enche vida e MP, gatilho);
- fórmula de dano com defesa, variação e crítico;
- inimigos com atributos no nível da fase (curvas configuráveis), EXP e ouro automáticos;
- equipamento com ataque, defesa, vida, MP e crítico; MP com regeneração;
- combo de até 3 golpes (finalizador e animações próprias);
- progresso salvo com classe, nível, EXP e MP;
- HUD com nível, barras de MP e EXP e números de dano; editor "RPG".

**Chefes ✅**:
- habilidades de inimigo com aviso (pancada, investida, rajada de tiros, invocar);
- várias por inimigo, recargas desencontradas;
- fúria abaixo de 50%;
- barra de vida do chefe no alto da tela.

**Poderes ✅**:
- 8 efeitos (corte, investida, projéteis, área, chuva, cura, escudo, fúria) com MP, recarga, nível para liberar,
  acertos múltiplos, atravessar e animação;
- 4 entradas novas (Poder 1..4) e poderes por classe;
- botões com recarga, falta de MP e bloqueio; teclado K, L, I, O e gatilhos do controle;
- editor "Poderes".

**Subir degrau ✅**: personagem de plataforma sobe degraus baixos (sólidos ou de mão única) andando e desce colado
nas rampas em escadinha (opção em px; 0 = desligado).

**Illusia → Motor Gráfico, etapa 1 ✅**: conversor (`tools/illusia/`) que roda o código do jogo para gerar as fases,
desenha no Chromium o que era vetorial, recorta tilesets por região e compõe o herói em camadas; 91 fases e 181
portais conferidos. 

**Illusia, etapa 2 ✅**:
- inimigos comuns das 9 regiões (fórmulas do jogo), ouro, EXP e drops;
- fase vencida libera o portal;
- ouro, poções, itens de missão e equipamentos (ataque e vida) com ícones;
- 22 missões com objetivos e recompensas;
- diálogos dos NPCs com missões em sequência, loja e cura;
- derrota leva de volta à vila.



**Illusia, etapa 3 ✅**:
- RPG ligado com as 3 classes, curvas e fórmula do jogo;
- inimigos com nível por fase;
- 24 poderes com as animações do jogo, em 4 botões que evoluem com o nível;
- troca de classe (aparência, poderes, arma, loja);
- HUD com nível, MP e EXP.



**Illusia, etapa 4 ✅**:
- 19 chefes com animações, habilidades do jogo e barra de vida;
- mapa do mundo com regiões e fases liberadas aos poucos;
- 11 músicas gravadas do tocador do jogo (Chromium offline, OGG);
- project.json compacto (5,7 MB).

O Illusia roda inteiro na engine.

**Scripts em Lua (opcional) ✅**: Lua 5.4.6 embutido (compilado como C++, só bibliotecas seguras, sem
load/dofile/require); limite de instruções por chamada e de memória; funções chamadas pela ação *Rodar script* e
pela condição *Script diz que sim* com (próprio, outro); inicio() e quadro(dt); tabela `jogo` com variáveis,
objetos, posições em tiles, criar/remover e `jogo.acao` para qualquer ação do catálogo; Verificar no editor
(linha do erro) e erros em vermelho no jogo; scripts só rodam no modo jogo.

**Efeitos sonoros e som 3D ✅**: gerador estilo sfxr no núcleo (5 ondas, envelope com impacto, deslize de tom,
vibrato, arpejo; 7 modelos com variação por semente; WAV 22 kHz); editor com modelos, variar, ajustes e prévia;
som posicional (volume pela distância, lado pela tela ou pela câmera 3D) em *Tocar som*; sons ambiente em loop
por objeto (os 4 mais altos), pausados com o jogo.

**Minimapa ✅**: elemento do HUD; grade da fase pelo motor (sólido, mão única, água, chão, vazio), buscada ao
trocar de fase ou ao explorar; modo "só o explorado" com raio; marcas por tipo (automática, jogador, inimigo,
item, saída, personagem, nenhuma) enviadas no pollGame.

**Diálogos com ramos e missões com objetivos ✅**: falas com rótulo, condição por variável, mudança de variável,
ações, "ir para"/fechar e escolhas por fala (com condição, mudança de variável e destino); {variável} no texto;
variáveis item:x e quest:x; compatível com as escolhas antigas no fim; missões com objetivos (contador),
conclusão automática, recompensas, gatilho *Quando concluir missão*; HUD com contador e diário na pausa.

**Máquina de estados dos inimigos ✅**: modo "Máquina de estados" do comportamento Inimigo; estados (parado,
patrulhar, perseguir com busca de caminho, fugir, vagar, voltar para casa, seguir caminho) com velocidade e ações
ao entrar; setas com 11 condições, a primeira que vale troca (uma por passo); gatilho *Quando o inimigo entrar no
estado*; diagrama no editor (caixas arrastáveis, setas com a condição escrita).

**Terreno automático (auto-tile) ✅**: terrenos por tileset (3×3 ou 16 por máscara de 4 vizinhos), pincel,
linha, retângulo, balde e borracha acertam a célula e os vizinhos; borda do mapa opcionalmente conectada;
refazer a camada ao mudar as peças; exemplo com "Chão (grama e terra)".

**Animação suave (tweens) ✅**: mover (x, y, altura), girar, tamanho e transparência por instância; sete
curvas; uma vez, ida e volta ou recomeçar; esperar antes; parar; condição *Está animando*; aplicadas antes dos
obstáculos (porta sólida colide na posição nova); quads girados no GLES2 e no desenho por software;
modelos 3D giram, mudam de tamanho e ficam transparentes.

**Transições entre fases ✅**: escurecer, cortina e círculo no jogador; padrão do projeto
(settings.transition: tipo, duração, cor) e escolha por ação (*Ir para a fase*, *Reiniciar a fase*); fecha →
carrega → abre com o jogo parado; o app desenha por cima e consulta o motor a cada quadro durante a transição.

**Andar em 360° (analógico) ✅**: entrada analógica contínua no motor (direção + intensidade, zona morta
radial de 15 %, comprimento limitado a 1); visto de cima/isométrico/3D andam em qualquer ângulo com velocidade
proporcional; plataforma com velocidade horizontal proporcional; escadas e *Botão segurado* aceitam o eixo;
analógico do controle bluetooth contínuo (o direcional segue digital); joystick virtual na tela
("kind":"stick" nos controles touch) com base e bolinha, criado em *Controles touch*.

**Corte automático de spritesheet ✅**: fundo pelo alfa ou pela cor do canto; tamanho do quadro escolhido
entre os divisores da imagem em que nenhum desenho atravessa a borda e cada célula tem no máximo um (o que
deixa menos células vazias); sem espaços, tira de quadros quadrados; células com desenho por linha; no editor,
"Detectar quadros" e "Criar animações (uma por linha)".

**Editor de pixel art ✅**: tela cheia com lápis, borracha, balde, conta-gotas, linha, retângulo; paleta e cor
própria; zoom/mover com dois dedos; quadros (navegar, novo, duplicar, excluir, espelhar), pele de cebola, prévia;
desfazer/refazer; salva PNG e cria a animação. Lógica de pixels em Java puro (PixelCanvas), testada fora do
aparelho.

**Cutscenes ✅**: passos no catálogo (grupo "steps": esperar, diálogo, texto, câmera, mover, escurecer) mais
qualquer ação; ação "Tocar cutscene"; controle do jogador bloqueado, câmera da cutscene (2D, iso e 3D),
movimentos com animação de andar, escurecimento com cor, pular (termina tudo na hora); painel no editor com os
mesmos formulários das regras.

**Terreno com relevo ✅**: alturas nos cantos dos tiles por fase (podem ser negativas); camada marcada como
relevo vira uma malha suave (normais pelas diferenças de altura, diagonal escolhida pela curva) que projeta e
recebe sombra; quem anda segue a altura interpolada, gruda nas descidas suaves e é barrado por degraus altos ou
inclinação > ~55°; objetos parados apoiados; ferramenta Relevo (subir, descer, suavizar, nivelar, raio, força,
desfazer; toque na vista 3D acerta o terreno; alturas coloridas na vista de cima). Exemplo: Fase 5.

**Colisão pela forma do modelo ✅**: sólidos com modelo em 3D colidem pelo envoltório convexo da pegada (mesma
escala, posição e giro do desenho) com teste de eixos separadores contra a caixa de quem anda; só barram entre a
base e o topo (dá para ficar em pé em cima); busca de caminho usa a caixa envolvente da pegada; opção por tipo.
Limite: a pegada é convexa (um modelo em "U" colide como se fosse cheio) e a altura é uma só (o topo do modelo).

**Ainda não incluído:** qualidade automática pelo FPS.

## O que não será prometido

Nenhuma etapa gera "qualquer mecânica automaticamente". Mecânicas novas entram como comportamentos,
condições ou ações implementados no `World` e registrados no catálogo; até lá aparecem como "(em breve)".

## Etapa 7 — editor para quem não programa e desempenho ✅

**Intuitivo** (pensando na Play Store):
- Tela inicial nova: **＋ Criar novo jogo** com modelos já jogáveis (Plataforma, Aventura vista de cima, Mundo 3D,
  Exemplo completo, Em branco), jogos em cartões com **⋮** (renomear, duplicar, cópia de segurança, excluir).
- Editor: a barra de cima passou de ~20 botões soltos para 4 grupos (**🎨 Arte**, **🎮 Jogo**, **📦 Publicar**,
  **❓ Ajuda**), cada opção com ícone e uma linha explicando para que serve; "Eventos" virou **Regras**.
- Ferramentas com ícone; segurar o dedo explica; faixa de dica no pé do mapa; **tour guiado** na primeira vez;
  receitas "Como fazer…"; **modo simples** (padrão) esconde o avançado sem apagar nada.
- Salvamento automático; barra "excluído · ↶ Desfazer"; atalhos quando o painel não tem o que mostrar
  (ex.: "Pintar na camada Chão").
- Ícone próprio do app (adaptativo, vetorial) e versão 0.2.0.

**Desempenho** (medido com `engine_bench`, `engine_bench3d` e callgrind):
- 3D: a geometria dos tiles (blocos, chão, água, relevo, oclusão) fica guardada e só é refeita quando o mapa muda —
  antes era recalculada a cada quadro. Distribuição das luzes com uma só passada pelos vértices por lote.
  Montagem da cena das fases de *Cinzas de Valtorre*: ~1,3–1,8 ms → ~0,5–0,8 ms por quadro (CPU do PC).
- Lógica: busca de caminho (A*) com paredes consultadas uma vez por passo; `playerIndex()` guardado; dano por contato
  só percorre quem tem vida. Bench de plataforma (800 objetos): 1,0 → 0,23 ms; isométrico com 200 A*: 2,5 → 1,4 ms
  (16,2 → 5,2 bilhões de instruções no total).
- Android: núcleo compilado com `-O2` (antes `-Os`, que prioriza tamanho); Lua, stb_image e JSON continuam `-Os`.

Falta medir no tablet (contador de FPS) e preparar o AAB com chave de upload para a Play Store.

## Etapa 8 — recursos das engines grandes ✅

- **Qualidade automática pelo FPS** (`AutoQuality`): desce abaixo de ~45 FPS, sobe com folga, não oscila.
- **Fontes próprias** (Arte → Fontes): texto do jogo e dos títulos; vão dentro do APK.
- **Efeitos de tela** (`GLPost`): cena desenhada fora da tela e uma passada final com brilho (bloom em 1/4 da
  resolução), cor, vinheta, pixelado, TV antiga, aberração, cinza, sépia e ondas; sem efeitos, custo zero.
  Predefinições por fase e regra "Efeito de tela" com transição. **Shaders do usuário** (`efeito(uv)`), com erro
  mostrado no jogo sem derrubar a cena.
- **Luzes 2D**: mapa de luz em meia resolução multiplicado sobre a cena; usa o mesmo comportamento Luz do 3D.
- **Física** (`Physics.cpp`, no estilo do Box2D-Lite): caixas com giro, bolas, atrito, quique, pilhas estáveis,
  juntas; tiles em faixas (sem tropeços nas emendas); herói empurra (caixas pesadas mais devagar) e sobe nelas.
- **Objetos compostos**: peças montadas ao carregar a fase (uids derivados); editar muda todas as cópias.
- **Vídeo**: regra "Tocar vídeo" (pausa o jogo; Pular opcional).
- **Depurador** (🐞 só ao testar pelo editor): pausa, quadro a quadro, câmera lenta, caixas, variáveis, regras.
- **Telas de interface**: textos com variáveis, botões com ações e condição, imagens, painéis, barras; modelos.
- **Navegação 3D por malha**: superfícies por célula (chão, topo de blocos, pontes) com espaço para a cabeça;
  inimigos sobem escadas e passam sob pontes; visualização "Onde os inimigos andam".
- **Animação 2D por ossos**: peças de uma folha presas em ossos, quadros-chave suaves por estado; boneco pronto e
  animações automáticas pelo nome dos ossos.
- **Biblioteca grátis** (`tools/biblioteca`): 40 itens originais gerados por código (CC0), 547 KB; "Adicionar" já
  cria objeto com animações, comportamento e, nos itens, a regra de pegar.

Falta testar no tablet: aparência das telas novas, desempenho dos efeitos de tela em GPUs fracas e o tocador de vídeo.


## Etapa 9 — simplificação, primeira pessoa, assistente e qualidade pelo aparelho ✅

Detalhes, decisões e limitações em [`docs/AUDITORIA.md`](AUDITORIA.md).

- **Primeira pessoa (FPS)**: câmera nos olhos, arrastar/mouse/analógico direito para olhar, mira, tiro na direção da
  mira, inimigos atiradores mirando em 3D; modelo **3D · Tiro em primeira pessoa**; ação *Câmera 3D* troca o modo.
- **Assistente** (✨ Descrever o jogo): frase em português → jogo pronto, sem internet; 2D, 2,5D, 3D e FPS; seis
  lugares, seis inimigos, dia/pôr do sol/noite, neblina, água, baú, tamanho e dificuldade.
- **Novo jogo por modalidade**: 2D, 2,5D, 3D e 3D em primeira pessoa com rótulos claros.
- **Qualidade automática começa pelo aparelho** (memória, núcleos, GPU, tela, temperatura) e desce se esquentar.
- Biblioteca: zumbi, cenário (árvore, pinheiro com neve, cacto, lápide) e blocos 3D de seis lugares.

Falta testar no tablet: arrastar para olhar, analógico direito, leitura de temperatura e a tela do assistente.


## Etapa 10 — Blueprint, três modos e versões automáticas ✅

Detalhes, papéis, decisões e limitações em [`docs/AUDITORIA.md`](AUDITORIA.md) (seções 8 a 12).

- **🧩 Blueprint**: lógica com blocos ligados por toque (eventos, fluxo, variáveis, matemática, objetos, IA, funções e
  todas as ações/condições das regras), com erros marcados, conserto automático, desfazer e exemplos prontos. Roda no
  mesmo motor das regras (tablet, APK, Web); o assistente gera a lógica da fase como blueprint; ferramenta MCP.
- **Correr** no FPS e na vista de cima (botão 🏃 / Shift).
- **Versões anteriores automáticas** do projeto (a cada 10 min, as 15 últimas).

Falta testar no tablet: o editor de blocos por toque (arrastar, ligar, pinça) e o botão 🏃.

## Etapa 11 — Armas do FPS, listas no Blueprint e carregamento em segundo plano ✅

Detalhes em [`docs/AUDITORIA.md`](AUDITORIA.md) (seção 13).

- **Munição, recarga e troca de arma** no FPS (pente, reserva, automática, 🔄/🔁, R/Q, dar arma/munição, HUD).
- **Blueprint**: variáveis locais e listas (globais e locais, com objetos), pino "qualquer".
- **Carregamento em segundo plano** de imagens e modelos, com barra de carregamento (Android, APK e Web).

Falta testar no tablet: botões 🔄/🔁, HUD de munição e a barra de carregamento num projeto grande.

## Etapa 12 — Estúdio de Criação (Módulo 16) ✅

Detalhes em [`docs/AUDITORIA.md`](AUDITORIA.md) (seção 14).

- Texto (e cores de uma imagem de referência) → **ficha** editável → modelo 3D com **esqueleto e 10 animações** ou
  **spritesheet 2D** (1, 4 ou 8 direções, quadros do mesmo tamanho, fundo transparente, pés alinhados).
- ~50 tipos: humanoides, quadrúpedes, aranha, slime, voadores, armas, armaduras, árvores, construções e objetos.
- **Auto-rig** de modelos importados; **exportar** GLB/glTF/OBJ/PNG; **importar** no jogo como tipo pronto; versões.
- Nuvem opcional (ex.: Tripo AI) com chave do usuário, custo antes, confirmação, limites e provedores trocáveis por
  arquivo.

Falta testar no tablet: a tela do Estúdio (toque, girar arrastando, animações) e a nuvem com uma conta real.

