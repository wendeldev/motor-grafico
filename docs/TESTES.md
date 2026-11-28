# Relatório de testes

Rode tudo com `tools/run_tests.sh` (Linux). O GitHub Actions roda o mesmo script e também compila os APKs.

## Verificado automaticamente (sem tablet)

**Núcleo C++** (`engine/tests/engine_tests.cpp`, 1601 verificações, com AddressSanitizer/UBSan):

- JSON: leitura/escrita, acentos e emoji, ordem preservada, erro em JSON inválido.
- Catálogo: itens prontos e planejados, valores padrão.
- Projeto: criar, salvar, abrir e comparar igual; projeto de exemplo completo.
- Física de plataforma: cair e pousar exatamente no chão, andar, virar, pulo com altura variável,
  plataforma de mão única (atravessa por baixo e pousa em cima).
- Inimigo: patrulha sem cair no buraco, perseguição, dano por contato com invencibilidade,
  ataque do jogador matando o inimigo.
- Eventos: pegar moeda (inventário +1, moeda some, som enfileirado), missão iniciada e concluída,
  equipamento, morte → reinicia a fase mantendo inventário, bandeira → Fase 2.
- Visto de cima em diagonal e ordenação por Y.
- Renderização: pixels conferidos, paralaxe (fundo move 1/10), sobreposições do editor.
- **Fluxo da primeira entrega simulando toques**: importar sprites, criar animação, criar personagem e
  inimigo por modelo, pintar o chão arrastando, desfazer/refazer, pinça (zoom 3× sem pintar sem querer),
  colocar e arrastar objetos com encaixe na grade, selecionar por toque, salvar, reabrir igual,
  continuar editando, jogar com botões (andar, pular) e confirmar que jogar não altera o projeto.
- **Etapa 2**: pincel 3×3; retângulo aplicado só ao soltar e desfeito num passo; balde que não vaza de
  uma área fechada e preenche o vazio externo; conta-gotas voltando para Pintar; pinça cancelando o
  retângulo; colisão por tile (arbusto decorativo vira sólido e o herói pousa nele; grama "sem colisão" é
  atravessada; mão única preservada); tile animado mudando de quadro e de UV na renderização; salvar e
  reabrir com essas definições; copiar/colar com encaixe e desfazer; variável por instância diferente
  da do tipo no jogo.
- **Etapa 4**: tiro do jogador acerta e some, tiro some na parede, inimigo atirador acerta o jogador e não
  o próprio time; plataforma móvel carrega o herói e volta; escada (sobe, fica parado sem cair, sai pulando);
  A* contorna uma parede (e sem A* o inimigo fica preso); entrar em área dispara uma vez por entrada;
  fim de animação; tremor de câmera; diálogo com duas falas e escolha (jogo pausado, escolha obrigatória,
  regra da escolha certa); salvar/carregar; tela de fim e recomeçar; o exemplo salva na fase 2.
- **Etapa 5**: projeção isométrica ida e volta; sombra fica no chão quando o objeto sobe; "cima" sobe na
  tela no isométrico; câmera segue no plano projetado; zoom suave chega ao dobro; descarte (só ~62 de 600
  objetos desenhados); no editor isométrico, tocar no losango pinta a célula certa, colocar objeto grava a
  posição do mapa e tocar no sprite seleciona.
- **Etapa 6**: projeção da câmera 3D (centro, direita, norte); malha (bloco isolado = 10 triângulos; vizinhos
  escondem a face comum; chão = 2); "cima" anda para o norte e, com a câmera girada 90°, para o leste;
  "Ver em 3D" só em fase 3D, arrastar gira a órbita sem pintar nada; jogar uma fase 3D usa o caminho 3D.
- **Modelos 3D**: .glb com hierarquia (translação do nó-filho aplicada) e cores de material; .glb com PNG
  embutido carregado como textura; .obj + .mtl com cor e normais calculadas; .gltf com buffer em base64 e nós
  com escala, rotação (quaternion) e matriz; erros para arquivo inexistente/inválido; na cena 3D o modelo
  substitui o sprite, apoia no chão e gira 90° com a direção do movimento; informações no editor.
- **Animação de modelos**: boneco com esqueleto de 7 juntas e 3 animações; pose de repouso = modelagem;
  andar leva o pé de um lado ao outro (t=0 e t=0,4 s) e repete na duração; ataque não repete; estados →
  animações (automático e escolha manual; "dano" sem animação usa "parado"); moeda com animação de nó;
  interpolação linear, degrau e esférica (rotação) em .gltf feito à mão; no jogo, o herói da Fase 4 andando
  muda a malha com o tempo no estado.
- **Pulo em 3D**: sobe degrau de 8 px andando; barrado por bloco de 32 px; pula e fica em cima (z = 32), com
  animação de pulo; sai pela beirada e cai até 0; muro de 3 tiles não passa nem pulando; "no chão" funciona;
  objeto colocado sobre bloco de 64 px começa em z = 64.
- **Transição de animações**: a troca parado→andando é registrada; no meio da transição a malha é a média
  das duas poses; depois da transição, só a nova; com 0 s, troca imediata.
- **Iluminação 3D**: luz da fase lida do projeto; direção do sol (leste = +X); luz de um objeto com o
  comportamento *Luz* coletada na posição e alcance certos; normais para cima no chão e horizontais nos
  muros; a matriz do sol enquadra a câmera; com sombras reais o modelo dispensa a sombra redonda; o lampião
  entra na lista de luzes com sombra, e some dela com "Sombras das luzes" desligado na fase; reflexos ligados
  por padrão, com o ponto de vista 1,5 tile acima do alvo da câmera, e desligáveis na fase.
- **Editar em 3D**: tocar no chão vazio com o pincel cria a caixa na célula certa; o toque no topo de uma
  caixa atinge a caixa (sem ela, o mesmo pixel cai no chão atrás); a borracha apaga e desfazer devolve;
  tocar no meio de uma árvore 3D a seleciona e arrastar a leva para o leste; arrastar no vazio desseleciona
  e gira a câmera; colocar põe o objeto no ponto tocado; pinça aproxima sem pintar nada.
- **PBR, sombras de sprites e luzes**: o baú do exemplo traz mapa de normais e metal/rugosidade em textura;
  árvore não metálica; .obj sem PBR; tangentes perpendiculares às normais e na direção de u; lote do baú com as
  três texturas; com sombras reais há silhuetas de sprites só para o mapa de sombras e nenhuma sombra
  redonda; 20 luzes num chão grande: lotes divididos, nenhum com mais de 8, todas as luzes usadas.
- **Oclusão de ambiente**: canto do chão encostado no pilar = 1 − 0,6 × ¼ (um vizinho); base da face = 2
  vizinhos (chão e diagonal); topo do pilar e chão longe = 1; força 0 = tudo 1; o baú traz textura de oclusão.
- **Transparência**: .gltf com vidro (BLEND), folhas (MASK 0,3) e opaco lidos certo; na cena, vidro num
  lote translúcido iluminado que não projeta sombra, por último e com triângulos de trás para a frente; o lago
  da Fase 4 é uma camada de água (ondas, reflexo) e o chão continua no fundo; camada com opacidade 0,5
  transparente; vidro com `KHR_materials_transmission` (mesmo marcado como exigido) abre, transparente;
  a água refrata; com sombras reais há só a sombra de contato (sem a redonda), que some sem oclusão e quando o
  herói pula alto.
- **Qualidade gráfica**: baixa = sem sombras reais (volta a sombra redonda), luzes com sombra, reflexos,
  refração nem oclusão; média = sombra do sol, 1 luz com sombra, refração e oclusão, sem reflexos; alta = tudo;
  valores fora da faixa limitados.
- **Linha de visão**: muro de 2 tiles tapa nos dois sentidos; sem ele enxerga (a plataforma de mão única não
  tapa); alcance de 5 tiles não chega, de 20 chega; de frente vê, de costas não; regra "A todo momento" por tipo:
  só o guarda do lado de cá do muro enxerga e recebe a variável; inimigo com "só persegue se enxergar" fica
  parado atrás do muro e vem quando o muro some.
- **Animação manual**: "Acenar" (1,0,1 a 10 fps) entra por cima do "parado", passa pelos quadros e volta ao
  automático depois de 0,3 s; com 1 s e repetir, continua aos 0,6 s e para depois; no boneco 3D, "Attack" pelo
  nome muda a malha e, ao terminar, volta ao automático.
- **Profundidade e cáusticas**: lago 5x5: canto no meio mais opaco e mais escuro que o da margem; profundidade
  0 = tudo igual; só os 25 tiles de chão embaixo da água recebem cáusticas; cáusticas desligadas na camada ou
  qualidade baixa = nenhuma.
- **Partículas**: fogueira (~40/s) com 20-45 vivas, todas subindo e com brilho; no 2D de lado não se espalham em
  profundidade; poeira ao pular (≥10) e ao aterrissar; quads de partícula no desenho 2D, só os de fogo aditivos;
  ação de rajada solta 30; chuva 10× em 3D chega a mais de 1000 sem passar de 2500, todas caindo, e aparece na
  cena 3D; qualidade baixa reduz; no exemplo o herói tem 2 emissores e pegar moeda solta faíscas.
- **Caminhos de patrulha**: num quadrado de 100 px a 100 px/s, "dar a volta" passa pelos cantos no tempo certo
  e volta ao início em 4 s; "ir e voltar" chega ao fim em 3 s e volta; "parar" fica no último ponto; espera de
  1 s segura no ponto; plataforma com caminho leva o herói junto; inimigo de plataforma vai até x = 350 sem sair
  do chão; no editor a ferramenta Caminho põe pontos no centro do tile, arrasta, desenha e desfaz; o Guarda do
  exemplo sai andando pela ronda.
- **Pausa e inventário**: poção cura 2 e gasta 1; chave não gasta e dispara "Quando usar item" (duas vezes);
  item que não pode ser usado ou que não tem é recusado; escudo equipado dá +3 de vida máxima e desequipar tira;
  sem encaixe não equipa; pausado o jogo não anda e continua depois; a poção do exemplo existe. Na ponte JNI:
  pausa/continuar aparecem no estado e usar item que não tem é recusado.
- **Corte de spritesheet**: grade 4×2 de 32 px com uma célula vazia (acha 32×32 e as 7 células com desenho);
  desenho pequeno no canto da célula não engana; tira sem espaços vira quadros de 24×24; fundo de cor (sem
  transparência); tira vertical; comando do editor na folha do herói do exemplo; arquivo inexistente recusado.
- **Cutscenes**: durante a cena segurar "direita" não move o herói; a câmera chega ao guarda; o guarda anda 2
  tiles; a cena espera o diálogo; escurece e clareia; a ação do meio roda; no fim o controle volta; pular termina
  na hora sem abrir o diálogo, roda a ação e põe o guarda no destino; encostar na fogueira do exemplo toca a cena.
- **Relevo**: altura interpolada no meio da célula; vértice da malha na altura certa com a normal inclinada;
  árvore apoiada na encosta; herói sobe a rampa sem ficar no ar (erro < 3 px); paredão barra; descida sem "voar";
  ferramenta Relevo sobe o centro com a força toda e não mexe longe, desce, suaviza, desfaz; toque na vista 3D acerta
  o topo do morro da Fase 5.
- **Sensação de jogo**: vibrar entra na fila do app; câmera lenta a 0,5 = metade da distância e acaba depois de
  1 s real; congelar não avança o tempo do jogo e depois volta; tremor mexe a câmera, diminui e para; em 3D o
  alvo da câmera treme e depois volta.
- **RPG**: atributos do nível 1 da classe; curva de EXP; equipamento soma ataque, defesa, vida e crítico; fórmula
  de dano dentro de ±10%, crítico dobra, nunca zero; inimigo na vida do nível; combo de 3 golpes passa pelos passos
  0, 1 e 2; derrotar dá 40 EXP (nível 2 com 6 de sobra), 5 de ouro, dispara "subir de nível" e enche a vida; MP
  recupera 2% por segundo; Dar EXP sobe vários níveis; Trocar classe; progresso salvo com classe e nível; inimigo
  numa fase de nível 10 com vida, ataque e EXP pela curva; contato machuca pela fórmula.
- **Chefes**: pancada mostra o aviso (chefe parado, sem dano) e depois acerta; barra do chefe; fúria abaixo de 50%;
  rajada de 3 tiros chega ao jogador longe; invocar cria 2 ajudantes; investida avança e machuca.
- **Poderes**: corte gasta MP, entra em recarga e só acerta o de perto (dano pela fórmula); em recarga não repete;
  3 projéteis em leque atravessam e acertam o de longe; bloqueado pelo nível até o 5; cura metade da vida; sem MP
  não usa; escudo reduz o dano a 30%; atordoado não usa poder; fúria dobra; investida avança ~120 px invencível;
  chuva cria 4 explosões com atraso; sem RPG usa o dano do golpe × multiplicador.
- **Subir degrau**: com 34 px o herói sobe andando uma rampa de mão única em escadinha até o topo (quase sempre
  no chão) e passa um degrau sólido de 1 tile; sem a opção, a rampa não segura e o degrau barra.
- **Scripts Lua**: inicio() roda e print vai para o registro; condição por função (falsa sem chave, verdadeira
  com); abrir_bau cria 3 moedas na posição certa, soma item, mostra a mensagem com o número inteiro, executa uma
  ação do catálogo (tremor) e remove o baú; velocidade em tiles/s; laço infinito vira erro "demorou demais";
  erro de execução registrado e no lastError; função inexistente; sem os/io/load/require; regra de botão sem
  "próprio" dá erro tratado e o jogo segue; erro de sintaxe com a linha; tabela gigante esbarra no limite de
  memória; no editor os scripts não rodam; Verificar pela ponte JNI.
- **Efeitos sonoros e som 3D**: duração e pico do som; mesma semente = mesmas amostras; variação muda o tom;
  pulo sobe de tom (cruzamentos por zero); limites do JSON; WAV pelo editor em sounds/ com cabeçalho e tamanho
  certos, ".." recusado; posicional: no jogador cheio e no meio, à direita mais baixo e à direita, à esquerda,
  fora do alcance mudo; ação com "de onde vem" e normal; som ambiente perto toca e longe some; em 3D o lado segue
  a câmera; o exemplo gera o som de fogo e a fogueira tem som ambiente.
- **Minimapa**: grade com chão sólido e vazio; marcas automáticas (jogador, inimigo) e escolhidas (item), arbusto
  sem marca; raio do elemento do HUD; explorado perto e escondido longe; parado não muda; andando revela e o
  que já foi visto continua; exemplo com moedas, bandeira e guia marcados e minimapa no HUD; pollGame e comando
  da grade pela ponte JNI.
- **Diálogos com ramos e missões**: {item:moeda} no texto; fala com condição falsa é pulada; escolha com
  condição some; precisa escolher para seguir; escolha leva ao rótulo e a fala roda a ação (iniciar missão);
  escolha registrada pelo número original; "ir para" e última fala; objetivo com contador conclui sozinho uma vez
  só, com recompensa e regra "Quando concluir missão"; 2ª visita: fala de boas-vindas, compra muda itens e o texto
  mostra a poção; "end" fecha; exemplo com escolhas no guia e objetivo na missão.
- **Máquina de estados**: começa no primeiro estado; vaga sem ver o herói longe; vê a 3 tiles e persegue (ações
  ao entrar rodam) chegando mais perto; herói some: volta para casa (regra "ao entrar no estado" roda), chega e
  volta a vagar; vida baixa perseguindo: foge (distância aumenta) e depois de 1 s volta; seta para estado
  inexistente é ignorada; o slime da Fase 3 do exemplo usa estados.
- **Terreno automático**: escolha pura 3×3 e 16 pela máscara; linha de 3 com pontas e meio certos; tile em cima
  muda o do meio; borracha acerta os vizinhos e desfazer volta; escolher um tile desliga o terreno; retângulo do
  chão 3×3: grama em cima, terra embaixo, borda do mapa conectada; degrau em cima tira a grama de baixo;
  refazer a camada com peças novas e desfazer; exemplo traz o terreno.
- **Animação suave**: as sete curvas começam em 0 e terminam em 1; acelerar/frear/suave na metade; passar e
  voltar passa do destino; mover 2 tiles constante chega na metade em 0,5 s e exatamente no fim; girar, tamanho
  e transparência (com espera antes) chegam ao valor; o desenho sai girado e meio transparente; ida e volta sobe
  e volta e continua; parar deixa onde está; porta sólida animada barra o herói na posição nova; objeto removido
  leva a animação junto; quadrado girado 45° no desenho por software (e no GLES2, igual ao software).
- **Transições**: padrão do projeto novo = corte seco; escurecer sobe sem voltar até 1, recarrega no meio
  (0,4 s de 0,8), desce até 0; o herói fica parado e depois volta a andar; cortina com cor e duração do projeto;
  círculo centrado no herói na tela; a transição continua mesmo com o jogo congelado; exemplo fecha em círculo
  ao pegar a bandeira e ao morrer.
- **Andar em 360°**: analógico a 30° anda a 30° (±2°); meia inclinação = metade da velocidade no mesmo ângulo;
  zona morta não anda; diagonal cheia não é mais rápida que reto; isométrico e 3D andam; valor limitado a 1 e
  inválido vira centro; botão digital tem prioridade; plataforma: velocidade horizontal proporcional, zona morta
  e só vertical não andam para o lado.
- **Colisão pela forma do modelo**: a pedra vira uma pegada com topo acima de 20 px; o centro bloqueia e o canto da
  caixa envolvente (fora do losango) fica livre; o herói cai e fica em pé no topo; em cima não bloqueia; com a opção
  desligada volta à caixa; as pedras da Fase 4 usam a forma.
- **Morph targets**: .gltf com dois alvos nomeados; repouso usa os pesos padrão; pesos por nome
  substituem; animação de pesos no meio e no fim; no jogo, a ação leva o peso a 0,5 em 0,25 s e a 1 depois,
  e o vértice de cima do modelo sobe na cena 3D.

**Renderer 3D** (no teste GLES2 com EGL/Mesa): a Fase 4 desenhada (1822 triângulos, 9 chamadas de desenho contando a passada de sombra e o céu)
e **teste de profundidade**: um objeto atrás de um muro fica escondido e, na frente, aparece.
**Sombra real**: com o sol a leste, o chão a oeste de um pilar fica escuro (52 contra 118) e, sem sombras,
os dois lados ficam iguais. **Luz pontual**: numa fase escura, o chão perto de um lampião fica claro (129)
e longe, escuro (22). **Céu**: com a câmera baixa o horizonte fica a 32% da altura, o topo tem a cor do
alto e clareia perto do horizonte; olhando para baixo não há céu; sem céu, cor de fundo. **Neblina**: o chão
16 tiles ao norte fica com a cor do horizonte e o chão perto da câmera não muda. **PBR**: com o sol no
ângulo de espelho, o chão liso reflete 255 contra 101 do áspero; metal fora do reflexo fica mais escuro (26
contra 61); o mapa de normais inclinado para o sol clareia o chão (105 contra 42); emissivo brilha sem luz.
**Sombra de sprite**: a placa em pé escurece o chão a oeste (75 contra 121) sem escurecer a si mesma.
**12 luzes**: todas acendem o chão embaixo delas, com no máximo 8 por lote. **Sombras de luz pontual**: lampião no
centro com pilares nos quatro lados: o chão atrás de cada pilar fica escuro (6) e o chão livre à mesma
distância, claro (33); sem sombras de luzes, atrás do pilar fica claro (34) — confirma as 6 faces do cubo. **Reflexos**:
chão de metal liso com um muro vermelho ao norte reflete vermelho (224,25,25) com o mapa de ambiente e o
céu azul (57,93,225) sem ele; áspero, o vermelho fica mais fraco (149). **Oclusão de ambiente**: só com luz
ambiente, o chão encostado no pilar fica mais escuro (115 contra 149) e a base do pilar também (78 contra o
topo, 145); desligada, tudo igual. **Transparência**: placa vermelha com alfa 0,4 na frente de um
muro azul: opaco = vermelho (230,26,26), recorte 0,5 = some e aparece o muro (26,51,230), mistura = os dois
(108,41,148). **Refração**: vidro com mapa de normais inclinado na frente de um fundo metade vermelho,
metade azul: 15 px à esquerda da divisa aparece azul (59/234) com refração e vermelho (233/59) sem ela ou com
vidro liso. **Qualidade gráfica**: a Fase 4 jogando sai com 11 chamadas de desenho na baixa, 19 na
média e 30 na alta, sem erros de GL ao trocar (os mapas de sombra são refeitos no tamanho novo). Na ponte JNI,
o comando `graphics` responde o nível aplicado. **Cáusticas**: o fundo do lago ganha linhas claras (variação de brilho 46 contra 0) que se movem com o
tempo; **profundidade**: o meio do lago fica mais escuro que a margem (62 contra 149) e, rasa, tudo igual.
**Partículas**: a fogueira da Fase 4 depois de 1 s de jogo deixa o ar acima das pedras bem mais claro
(fogo aditivo) do que sem partículas.
**Relevo**: a Fase 5 desenhada (morros, vale com lago, árvores); o topo do morro aparece acima do plano.
**Maratona do jogo**: as 5 fases do exemplo nas 3 qualidades,
com botões aleatórios (sequência fixa), diálogos respondidos, salvar e carregar no meio: 1350 quadros
desenhados, 0 erros de GL, 0 vértices inválidos, sem erros de memória (AddressSanitizer). **Maratona do
editor**: 480 movimentos de toque com todas as ferramentas, em 2D e na vista 3D, com pinça; desfazer tudo
devolve o projeto idêntico ao original e refazer volta tudo.

**Atlas de texturas** (no teste GLES2): a fase de exemplo (6 imagens, 57 quads) sai em 1 chamada de
desenho e 1 página, com a imagem igual à referência.

**Controle e teclado** (`engine/tests/input/InputMapperTest.java`, Java puro): A pula, repetição não duplica,
B/X/Y nas ações certas, Start = pausa, analógico contínuo (sem virar botão, só reenvia quando muda, limitado a 1,
inválido vira centro, quase no centro não conta como uso), direcional digital (um aperto só, diagonal), teclado
(setas e WASD), soltar tudo centraliza o analógico, uso do controle detectado.

**Pixel art** (`engine/tests/pixel/PixelCanvasTest.java`, Java puro): linha, balde que para na linha e não sai
do quadro, retângulo, desfazer/refazer, duplicar quadro (cópia certa, quadros seguintes empurrados), desenhar no
quadro novo sem mexer no anterior, espelhar, excluir quadro e desfazer, folha em grade que cresce uma linha,
coordenadas fora do quadro ignoradas.

**Desempenho** (`engine_bench`, CPU do servidor, build otimizado): plataforma 300×40 com 800 objetos
≈ 1 ms de lógica por quadro (pior ≈ 2 ms); isométrico 64×64 com 200 inimigos usando A* ≈ 2,3 ms (pior ≈ 5 ms).
O tablet é mais lento que o servidor: meça lá com **FPS ao jogar**.

**Renderer OpenGL ES 2.0** (`engine/tests/gl_render_test.cpp`): o mesmo `GLRenderer` do Android roda num
contexto EGL sem tela (Mesa llvmpipe); shaders compilam e a imagem bate com o rasterizador de referência
(diferença média 0,14 em 765; 0,07% dos pixels diferentes por arredondamento de borda).

**Ponte JNI** (`engine/tests/jni/JniSmokeTest.java`): a classe `NativeBridge` do app, carregada numa JVM de
desktop com a biblioteca nativa compilada para Linux: assinaturas JNI conferem, UTF-8/emoji ida e volta,
toques, jogar, HUD, salvar e reabrir.

**Código Java do app**: compila contra `android.jar` (verificação de tipos e APIs).

**Exportação de APK** (`engine/tests/export/ExportTest.java`): numa JVM, exporta um projeto a partir de um
APK modelo e confere assinatura v1+v2 com apksig, certificado da chave pessoal, identificador/nome com
acento/versão trocados, `project.json`, imagens e sons embutidos, ícone trocado, `resources.arsc` sem
compressão e alinhado, `.so` alinhada em página, atualização com a mesma chave e validação dos campos.
Conferido também com ferramentas independentes: `apksigner verify` e `aapt dump badging`.
Localmente o modelo é gerado com o `aapt`; no **CI o teste roda com o APK modelo real** gerado pelo
Gradle, e o jogo exportado vira o artifact `jogo-exportado-teste-apk`, que pode ser instalado no tablet.

## Ainda depende de teste no tablet

Não havia tablet nem emulador Android neste ambiente, e o SDK/NDK completo não pôde ser baixado aqui;
o APK é compilado pelo GitHub Actions. Itens a conferir no aparelho:

- [ ] O APK instala e abre (build do CI com NDK, permissões, ícone).
- [ ] Desenho na tela real (driver GLES do tablet), nitidez do pixel art, velocidade (60 fps?).
- [ ] Gestos: pintar arrastando, pinça para zoom, seleção e arraste com o dedo; tamanho dos botões.
- [ ] Botões touch durante o jogo: dois dedos ao mesmo tempo (andar + pular), deslizar entre botões.
- [ ] Seletor de arquivos do Android ao importar PNG e sons (Galeria, Arquivos, Google Drive).
- [ ] Sons (atraso do primeiro som) e música em loop.
- [ ] Painéis em tela cheia: rolagem, listas suspensas, teclado virtual nos campos de nome.
- [ ] Salvamento automático ao trocar de app / girar a tela; reabrir projeto após fechar o app.
- [ ] Backup e importação .zip.
- [ ] App `player` com um projeto copiado manualmente para `assets/game`.
- [ ] Animação 3D: o boneco da Fase 4 parado/andando/atacando (botão B); um personagem .glb animado seu.
- [ ] Modelos 3D: importar um .glb seu pelo seletor do Android (e um .obj com .mtl + textura selecionados
      juntos), escolher no tipo de objeto e ver na Fase 4 / Ver em 3D.
- [ ] Editar em 3D: precisão do toque nos blocos e objetos no tablet; girar com dois dedos.
- [ ] Colisão pela forma: contornar a pedra da Fase 4 rente; pular em cima do baú.
- [ ] Relevo: andar pelos morros da Fase 5; esculpir um morro novo em "Ver em 3D".
- [ ] Cutscenes: encostar na fogueira da Fase 4; criar uma cutscene de abertura numa fase sua.
- [ ] Pixel art: desenhar um personagem de 4 quadros, prévia, salvar e usar num objeto.
- [ ] Corte de spritesheet: importar uma folha sua, Detectar quadros e Criar animações.
- [ ] Tremor, câmera lenta, congelar e vibrar: criar uma regra "ao atacar o inimigo" com as quatro ações e
      ver se o golpe ganha peso; vibração no tablet.
- [ ] RPG: ligar o RPG num projeto, criar um inimigo com Atributos de RPG, subir de nível; ver os números de dano
      e as barras de MP e EXP; combo de 3 golpes.
- [ ] Illusia: Importar .zip com `exemplos/illusia-cronicas-de-lumen.zip`.
  - Andar pela vila, aceitar a missão da Ivy, comprar poção da Brida, curar com o Taro.
  - Trocar de classe com a Ivy (Maga, Assassino) e testar os poderes ①②③④; subir de nível.
  - Chefe da 1-5 e da 1-10 (aviso, barra, fúria); mapa do mundo; música de cada região tocando em loop.
  - Vencer a 1-1 (todos os monstros) e passar pelo portal.
  - Subir as rampas andando, ver as outras regiões.
  - Desempenho nas fases mais longas e com muitos inimigos.
- [ ] Scripts Lua: criar o script de exemplo, uma regra "Quando tocar no Baú" → Rodar script abrir_bau;
      provocar um erro de propósito e ver a mensagem vermelha; Verificar com uma vírgula a mais.
- [ ] Efeitos sonoros: criar Moeda, Variar 3 vezes e salvar; usar num "Tocar som"; fogueira da Fase 4 (som
      mais alto perto, lado certo ao girar a câmera).
- [ ] Minimapa: Fase 1 (moedas somem do mapa ao pegar); ligar "só o explorado"; fase 3D e isométrica.
- [ ] Diálogos e missões: falar com o guia da fase 1 antes e depois de pegar uma moeda (escolha "Já sei de
      tudo"); ver "Moedas 3/10" no HUD e em Pausa → Missões; criar uma loja com escolhas e condições.
- [ ] Máquina de estados: Fase 3, deixar o slime ver o herói, fugir dele, bater até ele fugir; editar o
      diagrama (arrastar caixas, nova seta "levou dano" → Fugir).
- [ ] Terreno automático: pintar o chão da fase 1 com "Chão (grama e terra)" (pincel, retângulo, balde, borracha);
      criar um terreno 3×3 próprio no pixel art e usar "Preencher em bloco".
- [ ] Animação suave: moeda flutuando (ida e volta), porta que sobe ao pegar uma chave, girar uma estrela
      com "Quicar"; modelo 3D girando e sumindo.
- [ ] Transições: pegar a bandeira da fase 1 (círculo no herói); trocar para Cortina e Escurecer em Título e
      transições; cair no buraco (reinício com transição).
- [ ] Andar em 360°: adicionar o joystick em Controles touch, andar em círculos na fase vista de cima e
      na 3D; com o analógico do controle, andar devagar inclinando pouco.
- [ ] Controle bluetooth: parear um controle, jogar a fase 1, Start pausa e navegar no menu com o direcional + A.
- [ ] Pausa e inventário: botão ⏸, voltar do Android no app exportado, usar a poção, equipar a espada.
- [ ] Caminhos: criar um caminho no tablet, plataforma e inimigo seguindo; Guarda da Fase 4.
- [ ] Partículas: fogueira da Fase 4, poeira do herói na fase 1, faíscas das moedas; FPS com chuva forte.
- [ ] Lago da Fase 4: cáusticas no fundo, meio mais escuro; FPS com e sem cáusticas.
- [ ] Linha de visão e animação manual: um guarda que só persegue vendo; uma regra que faz o herói acenar.
- [ ] Qualidade gráfica: FPS da Fase 4 em baixa, média e alta; toques certos com a resolução reduzida (editor em 3D).
- [ ] Refração e sombra de contato: fundo do lago distorcendo; pés do herói na Fase 4; FPS.
- [ ] Água e vidro: lago da Fase 4 (ondulação, reflexo do céu ao olhar rasante); um .glb seu com vidro.
- [ ] Oclusão de ambiente: aparência na Fase 4 (cantos de muros e caixas).
- [ ] Reflexos: FPS com e sem reflexos na Fase 4; aparência da moeda e da fechadura do baú.
- [ ] Sombras de tochas: FPS com 1 e com 4 luzes com sombra; serrilhado nas bordas.
- [ ] PBR: um .glb seu com mapa de normais e metal; FPS da Fase 4 com sombras de sprites; muitas tochas.
- [ ] Morph targets: um .glb seu com shape keys (Blender) e a ação nas regras.
- [ ] Céu e neblina: aparência no tablet (faixas no degradê?), FPS igual com neblina.
- [ ] Iluminação: sombras na Fase 4 sem "serrilhado" ou manchas no tablet; FPS com sombras ligadas e desligadas.
- [ ] Etapa 6: Fase 4 (3D) jogando (FPS, botão ⟳), "Ver em 3D" com um dedo e pinça, sprites e sombras.
- [ ] Etapa 5: fase isométrica (toques nos losangos, botões ▲ ▼), sombras, FPS real no tablet com o
      contador (anote o modelo e os números).
- [ ] Etapa 4: caixa de diálogo (tocar para avançar, botões de escolha), HUD arrastável no editor e no
      jogo, tela de título/Continuar no jogo exportado, tela de fim, escada com botões Cima/Baixo.
- [ ] Etapa 3: gerar o APK no tablet (tempo, memória), instalar pelo botão Instalar, abrir o jogo
      exportado, atualizar com versão maior, backup e restauração da chave, Compartilhar / Salvar em.
- [ ] Etapa 2: novas ferramentas na barra lateral (rolagem), modos do painel Sprites, miniaturas animadas,
      arrastar botões na pré-visualização dos controles, painel de variáveis por instância.

Se algo falhar, anote o modelo do tablet e a versão do Android; o log aparece com a tag `MotorGrafico`.
