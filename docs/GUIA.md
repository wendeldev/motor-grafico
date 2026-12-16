# Guia do editor no tablet

Tudo funciona por toque. O teclado virtual só aparece se você tocar num campo de texto (nomes);
números têm botões **−** e **+**.

## Onde fica cada coisa (editor novo)

- **Tela inicial**: **＋ Criar novo jogo** abre a escolha — **✨ Descrever o jogo (assistente)**, *2D · Plataforma*,
  *2,5D · Aventura vista de cima*, *3D · Mundo 3D*, *3D · Tiro em primeira pessoa*, *Exemplo completo* ou *Em branco*.
  Os modelos já vêm jogáveis (herói, inimigos, moedas, fases).
  Cada jogo da lista tem **⋮** (renomear, duplicar, cópia de segurança .zip, excluir). Em **⋯ Mais**: abrir uma cópia
  de segurança, trocar com o Claude e ligar as opções avançadas.
- **Barra de cima do editor**: ↶ Desfazer / ↷ Refazer, **🗺 fase atual ▾**, **▶ Jogar** e quatro grupos:
  - **🎨 Arte**: ✨ Estúdio de Criação, Biblioteca grátis, Imagens (sprites), Animações, Sons e música, Modelos 3D;
  - **🎮 Jogo**: Personagens e objetos, Regras (os antigos "Eventos"), Fases e camadas, Tela do jogo (HUD), Tela de
    título e transições, Botões na tela, Itens, Diálogos, Missões — e, com opções avançadas, Cutscenes, RPG, Poderes e
    Scripts (Lua);
  - **📦 Publicar**: Testar agora, Exportar APK, Salvar agora;
  - **❓ Ajuda**: tour guiado, receitas "Como fazer…", explicação das ferramentas e o liga/desliga das opções avançadas.
- **Ferramentas** (barra da esquerda) com ícone; **segure o dedo** num botão para ver o que ele faz. A faixa no pé do
  mapa sempre diz o que fazer com a ferramenta atual.
- **Salvamento automático**: alguns segundos depois de cada mudança (e ao sair). O botão mostra *Salvo ✓*.
- **Excluiu sem querer?** Aparece "excluído · ↶ Desfazer" no alto do mapa por alguns segundos.
- **Modo simples** (padrão em instalação nova): esconde Caminho, Relevo, Caixas, Destacar camada, FPS e os menus
  avançados. Nada é perdido — só fica escondido. Ligue tudo em ❓ Ajuda → *Mostrar opções avançadas*.

Nos passos abaixo, "Sprites", "Eventos", "Fases/Camadas", "HUD" etc. ficam dentro de **🎨 Arte** e **🎮 Jogo**.

## Recursos da etapa 8 (resumo rápido)

- **📚 Biblioteca grátis** (🎨 Arte): personagens, inimigos, itens, blocos, fundos, sons e músicas. "Adicionar" já
  cria o objeto com animações; itens vêm com a regra de pegar; blocos viram o tileset da fase; fundo e música vão
  para a fase atual.
- **🦴 Animação por ossos** (🎨 Arte): "+ Boneco pronto" cria um personagem de peças com parado/andar/pular/atacar/
  dano. Troque a imagem das peças pelos seus desenhos (cada peça num quadro) e ajuste os pinos.
- **🔤 Fontes** e **🎬 Vídeos** (🎨 Arte). Vídeo toca pela regra "Tocar vídeo".
- **🌈 Efeitos de tela e luzes** (🎮 Jogo): estilos com um toque (Noite, Filme antigo, Retrô, TV antiga, Sonho,
  Terror...), ajuste fino, fase escura com luzes 2D e **shaders** (exemplos prontos ou escreva `efeito(uv)`).
  Regras: "Efeito de tela", "Shader de tela", "Luzes 2D".
- **Física**: dê o comportamento **Corpo físico** (ou use os modelos "Caixa/Bola com física"). No objeto colocado,
  painel ⚙ Física: giro inicial e junta (dobradiça, haste, corda, mola). Regra "Empurrar / lançar".
- **📦 Objetos compostos** (🎮 Jogo): selecione um objeto → "Juntar com os objetos perto num composto"; coloque
  mais cópias com ➕ Colocar; mudar o composto muda todas.
- **🪟 Telas de interface** (🎮 Jogo): lojas, menus, placares; textos com `{moedas}`, `{vida}`, `{item:chave}`;
  botões executam ações (ex.: comprar só com 5 moedas).
- **🐞 Depurador**: ao testar pelo editor, botão 🐞 no canto: pausar, avançar um quadro, câmera lenta, caixas de
  colisão, variáveis e as regras que dispararam.
- **🧭 Onde os inimigos andam** (Ver em 3D, opções avançadas): mostra a malha de navegação; inimigos com busca de
  caminho sobem escadas e passam sob pontes.
- **Qualidade automática**: opção "Automática" em ⚙ Qualidade (padrão dos jogos exportados).

## ✨ Assistente: descreva o jogo e ele monta

Em **＋ Criar novo jogo → ✨ Descrever o jogo**, escreva (ou dite pelo microfone do teclado) o que você quer:

> *Quero criar uma fase em uma floresta com zumbis à noite*

O assistente mostra o que entendeu (*"Fase 3D na floresta, à noite, com morros, 5 zumbis, moedas para pegar"*) e,
se estiver certo, cria o jogo já jogável: terreno com relevo, muro em volta, caminho, árvores, pedras e caixas,
inimigos espalhados longe do herói (eles perseguem e atacam), moedas, fogueira com luz, céu da noite, a mensagem de
início e a regra de vitória (derrotar todos os inimigos; no 2D, chegar à bandeira). Toque em **Mudar a frase** se ele
entendeu errado. Funciona **sem internet** (lê palavras-chave da frase) e a mesma frase gera sempre a mesma fase.

O que ele entende:

| Na frase | Exemplos de palavras |
|---|---|
| Estilo | *2D, plataforma, de lado* · *2,5D, vista de cima, isométrico* · *3D* · *primeira pessoa, FPS, tiro* (padrão: 3D) |
| Lugar | *floresta, mata* · *caverna, mina* · *castelo, masmorra* · *neve, gelo* · *deserto, pirâmide* · *cemitério, terror* |
| Inimigos | *zumbis, esqueletos, fantasmas, morcegos, slimes, slimes de lava* — com quantidade: *"8 esqueletos"*, *"muitos"*, *"poucos"*, *"sem inimigos"* |
| Hora | *de dia* · *pôr do sol* · *à noite* (cemitério e caverna já são escuros) |
| Extras | *lago, rio* (água) · *neblina* · *baú, tesouro* · *morros* · *pequena, grande* · *fácil, difícil* · *sem moedas* |

Tudo o que ele cria é normal: depois mude o que quiser no editor. A arte vem da 📚 Biblioteca grátis (zumbi, árvores,
pinheiro com neve, cacto, lápide e blocos 3D de cada lugar).

## 🧩 Blueprint: lógica com blocos ligados

Em **🎮 Jogo → 🧩 Blueprint (blocos ligados)** você monta a lógica do jogo ligando blocos com o dedo, como no
Blueprint da Unreal, sem escrever código. Comece por **✨ De um exemplo pronto** (moeda dá ponto, inimigos perseguem,
vitória ao derrotar todos, contagem regressiva, ataque em área) e toque em **🧩 Abrir os blocos**.

- **⚡ Eventos** começam tudo: os mesmos gatilhos das Regras (*quando a fase começar*, *quando A tocar em B*, *botão*,
  *a cada X segundos*, *quando morrer*, *área*, *sinal*...). Cada evento entrega **o próprio** e **o outro** (azul).
- **Linha branca ▶** é a ordem: ligue a saída ▶ de um bloco na entrada ▶ do próximo.
- **Bolinhas coloridas** são dados: 🟢 número, 🔴 sim/não, 🟣 texto, 🔵 objeto, ⚪ qualquer (listas e variáveis
  locais; liga em todas). Uma entrada ligada usa o valor que chega
  (ex.: *Conta 2 × 3* → *Mudar variável*); sem ligação, vale o número escrito no bloco.
- **Blocos**: Fluxo (*se/senão, sequência, repetir N vezes, para cada objeto, só uma vez, esperar*), Variáveis (ler e
  mudar, globais ou do objeto), Matemática (contas, comparar, E/OU/NÃO, sorteio, juntar textos, tempo), Objetos (achar
  o mais perto, ler/mudar posição, vida e velocidade, distância, contar), IA (*andar até*, *virar para*), Funções suas
  (*definir* e *chamar*) e **todas** as ações e condições das Regras (movimento, combate, animação, física, câmera,
  inventário, missões e diálogos, som, interface, efeitos, fase).
- **Variáveis locais** (*Ler / Mudar variável local*): valem só enquanto aquele evento roda (cada função tem as suas)
  e continuam depois de *Esperar*. Boas para contas no meio do caminho sem criar variável global.
- **📋 Listas**: *adicionar*, *trocar item*, *tirar item* (pela posição ou pelo valor), *esvaziar*, *item*, *tamanho*,
  *procurar* e *para cada item*. Guardam números, textos, sim/não e **objetos** (ex.: marcar inimigos e acertar todos
  depois). Posição 0 = primeiro, -1 = último. **Global** fica entre fases e no progresso salvo; **local** some quando
  o evento termina. Exemplo pronto: *Ataque marcado (lista)*.
- **Toque**: arraste um bloco para mover; arraste o fundo para andar; **dois dedos** aproximam/afastam; arraste de uma
  bolinha até outra para ligar; puxe uma entrada ligada para soltar; **segure** numa bolinha para apagar as ligações
  dela; **segure** num espaço vazio para colocar um bloco ali. Toque num bloco para ver as opções (duplicar, apagar).
- **Erros**: borda vermelha = erro (o bloco não roda como deveria), amarela = aviso (bloco solto, evento sem nada
  ligado). A barra de baixo diz o que falta; **✔ Conferir** lista tudo e leva ao bloco; **🔧 Consertar** arruma
  sozinho o que dá (ligação quebrada ou de cores diferentes, bloco desconhecido, círculo de dados, tipo de objeto
  escrito pelo nome). **↶ Desfazer** volta as últimas mudanças.
- Os blueprints rodam no mesmo motor das Regras (no tablet, no APK exportado e na Web) e aparecem no **depurador**
  com 🧩. Laço sem fim não trava o jogo: o blueprint para e o depurador avisa.
- O **✨ Assistente** agora monta a lógica da fase como um blueprint (*Lógica da fase (assistente)*): abra para ver e
  mudar como a vitória e as moedas funcionam.

## Primeira pessoa (FPS)

- Comece por **＋ Criar novo jogo → 3D · Tiro em primeira pessoa** (ou pelo assistente: *"fps no deserto com
  esqueletos"*). Em qualquer fase 3D: **🎮 Jogo → Fases e camadas → Câmera do jogo → Primeira pessoa**.
- **No celular**: o joystick anda (para a frente e para os lados); **arraste o dedo** em qualquer lugar livre da tela
  para olhar; **🔫** atira na direção da mira (cruz no centro). Controle: analógico esquerdo anda, **direito olha**.
- **No navegador** (exportação Web): clique na tela para prender o mouse; o mouse olha, o botão esquerdo atira,
  WASD anda, Esc solta o mouse.
- Ajustes da fase: **Sensibilidade do olhar** (0,1 a 5), **Altura dos olhos** (em tiles) e **para onde olha no
  início**. O herói não é desenhado (a câmera está nos olhos dele); inimigos atiradores também miram em 3D.
- **Correr**: segure **🏃** (no navegador, Shift; no controle, Y/R1). No comportamento *Movimento visto de cima*:
  *Correr: velocidade x* (1 = não corre; o modelo FPS vem com 1,7) e o botão.
- **Armas e munição**: no comportamento *Atirar projéteis* escolha *Balas no pente* (0 = sem fim), *Balas de
  reserva* (-1 = sem fim), *Tempo de recarga* e *Automática* (atira segurando). Para ter **várias armas**, adicione o
  comportamento mais de uma vez, cada uma com seu nome. O pente vazio recarrega sozinho; **🔄** recarrega antes
  (teclado **R**) e **🔁** troca de arma (teclado **Q**). Desmarque *Começa com esta arma* para o jogador ganhá-la
  depois com a ação **Dar arma**; a ação **Dar munição** (caixas de munição) e a condição **Munição da arma** completam.
  A arma e as balas aparecem no alto da tela; a munição passa para a próxima fase e fica no progresso salvo.
  O modelo FPS já vem com *Pistola de energia*, *Rajada* e caixas de munição.
- Regra **Câmera 3D** ganhou *Modo*: troque entre "De fora" e "Primeira pessoa" durante o jogo (ex.: ao entrar num
  veículo ou numa cutscene).

## Criar jogos junto com o Claude

O Claude edita projetos por um servidor MCP ligado ao núcleo da engine (veja `tools/mcp/LEIA-ME.md`) e publica cada
projeto como `projetos/<nome>.zip` no GitHub.

1. Na tela inicial, ligue as opções avançadas (**⋯ Mais**) e toque em **⋯ Mais → Baixar do Claude**. Na primeira vez, preencha o repositório
   (`wendeldev/motor-grafico`), o ramo onde o Claude publicou (vazio = principal) e um **token do GitHub**
   (o repositório é privado): GitHub → Settings → Developer settings → Fine-grained tokens → só este repositório,
   permissão *Contents* de leitura (ou leitura e escrita, para também enviar).
2. Toque em **Procurar projetos** e em **Baixar**. Quando o Claude publicar uma versão nova, o mesmo botão vira
   **Atualizar**: o projeto é trocado e a versão anterior fica guardada na pasta `backups` do app.
3. Mexeu no tablet e quer que o Claude continue dali? Toque em **⋮ → Enviar ao Claude** no projeto e avise na conversa.

## Primeiro contato: projeto de exemplo

1. Abra o app → **＋ Criar novo jogo** → **Exemplo completo**.
2. Toque em **▶ Jogar**. Use **◀ ▶** para andar, **A** para pular, **B** para atacar.
   Pegue as moedas (contador no canto), derrote os slimes, chegue à bandeira para ir à Fase 2.
3. **■ Parar** (ou o botão voltar) volta ao editor sem alterar o projeto.

## Fluxo da primeira entrega (do zero)

1. **＋ Criar novo jogo** → **Em branco** → dê um nome. Ele já vem com a Fase 1 e as camadas *Fundo*, *Chão* e *Objetos*.
2. **Sprites → + Importar imagem…** → escolha um PNG. Ajuste a largura/altura do quadro até a grade amarela
   coincidir com os desenhos. Importe a spritesheet do personagem, a do inimigo e um tileset.
3. **Animações → + Nova animação** → escolha a spritesheet e toque nos quadros na ordem (ex.: "andar").
4. **Objetos → + Novo a partir de modelo…**
   - *Personagem de plataforma*: ajuste velocidade, gravidade, força do pulo, vida, dano.
   - *Inimigo*: escolha patrulhar / perseguir, velocidades, distância de perseguição, dano ao encostar.
   - Em **Animações por estado**, associe "Parado", "Andando", "Pulando", "Atacando"…
5. Feche com **Concluir**. Na barra da direita, toque na camada **Chão**, escolha o **Tileset**, toque num tile
   e use a ferramenta **Pintar** arrastando o dedo no mapa. **Apagar** remove.
6. Ferramenta **Colocar** → escolha o objeto à direita → toque no mapa (continue arrastando para ajustar).
7. **Selecionar** → toque num objeto para arrastá-lo ou editar X, Y, altura Z, camada, duplicar ou excluir.
8. Dois dedos em qualquer ferramenta: **zoom e movimento** do mapa. **Ver tudo** recentraliza.
9. **▶ Jogar** para testar. **Salvar** grava o `project.json` (o app também salva sozinho ao sair ou trocar de app).
10. Feche e reabra o projeto: tudo volta como estava e continua editável.

## Ferramentas de tiles (etapa 2)

- **Pintar** com **Tamanho do pincel** de 1 a 5 (painel da direita). **Apagar** usa o mesmo tamanho.
- **Retângulo**: arraste no mapa; o retângulo azul mostra a área, que é preenchida ao soltar o dedo.
- **Balde**: toque numa área; todos os tiles iguais e ligados a ela recebem o tile escolhido.
- **Conta-gotas**: toque num tile do mapa para escolhê-lo; a ferramenta volta para Pintar.
- Tudo entra no **Desfazer** como um passo só. Colocar o segundo dedo cancela um retângulo em andamento.

## Colisão por tile e tiles animados (etapa 2)

Em **Sprites**, escolha o tileset e mude o **Modo**:

- **Colisão por tile**: cada toque alterna *padrão da camada → sólido → mão única → sem colisão*. Ex.: deixe a
  grama sólida e as flores sem colisão na mesma camada; ou torne um arbusto da camada de decoração sólido.
- **Tile animado**: toque no tile que você pinta no mapa e depois nos quadros da animação, na ordem
  (ex.: água, tocha). Ajuste a velocidade. Os tiles animam no editor e no jogo.

## Copiar, colar e variáveis por instância (etapa 2)

- Com um objeto selecionado: **Copiar**; depois **Colar** cria uma cópia no centro da tela (alinhada à grade).
- **Duplicar** existe também nos painéis de Objetos, Animações e Eventos.
- **Variáveis desta instância**: um inimigo pode ter `pontos = 5` e outro do mesmo tipo `pontos = 1`.
  "Usar o valor do tipo" volta ao padrão. As regras leem com a condição *Variável do objeto*.

## Regras (eventos) sem código

**Eventos → + Nova regra**. Cada regra tem:

- **QUANDO**: o gatilho (ao tocar A em B, ao apertar um botão, a cada X segundos, quando a fase começar,
  quando um objeto morrer, a todo momento).
- **E SE**: condições opcionais (variável, item no inventário, quantidade de objetos, vida, está no chão,
  estado da missão, item equipado, chance…). "Inverter (NÃO)" nega a condição.
- **ENTÃO**: ações em ordem (adicionar/remover item, equipar, remover objeto, dano, cura, variáveis,
  impulsionar, criar objeto, ir para fase, reiniciar fase, tocar som, mensagem, iniciar/concluir missão).

Exemplo: *QUANDO Herói tocar em Moeda → Adicionar item "Moedas" (1) → Remover objeto (o outro objeto)*.
No gatilho de contato, **"o próprio objeto"** é o A e **"o outro objeto"** é o B.

## 2.5D nesta etapa

- **Camada de imagem** com paralaxe < 1 fica ao fundo e se move mais devagar.
- **Camada de objetos → Ordenar por Y**: quem está mais abaixo na tela é desenhado na frente.
- **Altura Z** de um objeto o desenha acima do chão mantendo a ordenação pela base.
- O modelo *Personagem visto de cima* anda em 8 direções (use botões Cima/Baixo em **Controles**).

## Controles touch

**Controles** permite mudar texto, ação, posição e tamanho de cada botão. A miniatura da tela no topo
mostra os botões: toque para selecionar e arraste para posicionar. Os comportamentos usam:
Esquerda/Direita/Pular (plataforma), Cima/Baixo (visto de cima), Atacar (ataque corpo a corpo).
Ação 1 e Ação 2 servem para regras ("Quando apertar o botão").

## Exportar o jogo como APK (etapa 3)

**Exportar APK** (barra de cima) gera um app só com o seu jogo, sem o editor, direto no tablet:

1. Preencha o **nome** que aparece na tela inicial e o **identificador** (ex.: `com.meunome.meujogo`).
   Não mude o identificador depois de instalar: é por ele que o Android reconhece as atualizações.
2. Escolha a imagem e toque no quadro que vira o **ícone**.
3. **Gerar APK** → **Instalar** (o Android pode pedir para permitir "instalar apps desconhecidos" do
   Motor Gráfico), **Compartilhar** ou **Salvar em…**.
4. O **número da versão** aumenta sozinho a cada exportação, então o novo APK instala por cima do antigo.

**Faça o backup da chave** ("Backup da chave…"). Ela assina os seus jogos; se o editor for
desinstalado sem backup, os jogos já instalados não aceitarão atualizações (será preciso desinstalá-los).

## Interface, diálogos, telas e progresso (etapa 4)

- **HUD**: adicione elementos (vida, item com ícone, inventário, variável, missões, texto) e arraste-os
  na pré-visualização. O ícone de um item é escolhido em **Itens**.
- **Diálogos**: escreva as falas e, se quiser, escolhas. Para conversar com um NPC:
  *Quando o jogador entrar numa área (NPC) → Mostrar diálogo*, ou *Quando apertar Ação 1* +
  condição *Está tocando em NPC*. Cada escolha dispara *Quando escolher no diálogo (número)*.
  No jogo, toque na caixa para avançar.
- **Título**: ligue a tela de título do jogo exportado (Jogar / Continuar).
  **Tela de fim**: ação *Mostrar tela de fim* (oferece "Jogar de novo").
- **Progresso**: ações *Salvar progresso* / *Carregar progresso*. Dica: salve no gatilho
  *Quando a fase começar* da fase nova (salvar junto com "Ir para a fase" gravaria a fase antiga).
  No editor, o progresso de teste fica separado do jogo exportado.
- **Tiros**: crie um objeto com *Projétil* e, no personagem ou inimigo, *Atirar projéteis*
  apontando para ele. **Plataforma móvel**: indique o deslocamento (ex.: 0, -128 para um elevador).
  **Escada**: um objeto com *Escada*; o personagem sobe com Cima/Baixo (adicione esses botões em Controles).

## 2.5D avançado e desempenho (etapa 5)

- **Fase isométrica**: em *Fases/Camadas*, mude a **Projeção** para *Isométrica*. O exemplo tem a
  "Fase 3 (isométrica)" (abra pelo botão **Fase**). Pinte, coloque e selecione objetos tocando nos
  losangos normalmente. Para o jogador, use *Personagem visto de cima* e os botões ▲ ▼.
- **Tileset isométrico**: cada quadro com o dobro da largura do tile (ex.: tile 32 → quadro 64 de largura),
  com o losango na parte de baixo; quadros mais altos aparecem como blocos com altura.
- **Sombra**: em *Objetos*, marque *Sombra no chão*. Combine com *Altura Z* (propriedades) para objetos
  flutuando.
- **Zoom**: ação *Zoom da câmera* (1 = normal, 2 = aproxima).
- **Medir desempenho**: ligue **FPS ao jogar** (barra da esquerda) e toque em Jogar. Mostra quadros por
  segundo, tempo da engine, chamadas de desenho, quads e objetos.

## Fases 3D de blocos (etapa 6)

- Em *Fases/Camadas*, **Projeção → 3D**. Ajuste a câmera (giro, inclinação, distância, campo de visão).
- Em cada camada de tiles: **altura 3D** (0 = chão; 1 = bloco de um tile; 1,5 = muro mais alto) e
  **elevação** (para blocos "flutuando", como pontes).
- Edite vista de cima ou toque em **Ver em 3D** (barra da esquerda) para **editar em perspectiva**: as
  ferramentas funcionam tocando direto na cena — *Pincel* pinta blocos da camada ativa no chão, *Borracha*
  apaga o bloco tocado (inclusive tocando no topo dele), *Colocar* põe o objeto onde o dedo toca o chão,
  *Selecionar* pega um objeto tocando nele (moldura amarela) e arrasta pelo chão. Dois dedos: pinça
  aproxima, arrastar gira e inclina. Com *Mover*, ou arrastando no vazio com *Selecionar*, um dedo gira.
- Jogador: *Personagem visto de cima* com *Câmera segue*; "cima" anda para a frente da câmera.
  Use a ação **Câmera 3D** (ex.: num botão) para girar a câmera.
- O exemplo tem a **Fase 4 (3D)** (abra pelo botão Fase); o botão ⟳ gira a câmera.
- **Pulo e alturas**: em fases 3D, *Personagem visto de cima* pula com o botão **Pular** (força e gravidade
  no comportamento). O chão é o topo do bloco embaixo: suba em caixas e muros pulando; degraus de até
  ~1/3 de tile sobem andando; ao sair da beirada, cai. Blocos só barram quem está abaixo do topo.
  Objetos parados ficam sobre o que há na célula (ex.: a moeda em cima de uma caixa na Fase 4).
- **Luz e sombras**: em *Fases/Camadas* (fase 3D) ajuste o **sol** (direção, altura no céu, força, cor), a
  **luz ambiente** (baixe para fazer noite) e **Sombras reais** (muros, caixas e modelos 3D projetam sombra
  conforme a posição do sol, inclusive os sprites em pé). Para tochas e lampiões, dê a um objeto o
  comportamento **Luz** (cor, alcance em tiles, força, tremular). Podem existir até 64 luzes acesas na
  cena; cada pedaço do mapa recebe as 8 que o alcançam — espalhe as tochas (mais de 8 iluminando o mesmo
  ponto: as mais fracas ali são ignoradas).
- **Sombras das luzes**: as tochas e lampiões também fazem sombra (muros, caixas, modelos e sprites). Valem
  para as **4 luzes com sombra mais perto da câmera**; as outras iluminam sem sombra. Desligue por luz
  (*Projeta sombras*, no comportamento Luz) ou na fase inteira (*Sombras das luzes*, em Fases) se o FPS cair:
  cada luz com sombra desenha a cena mais 6 vezes.
- **Reflexos**: metais e superfícies lisas dos modelos (material PBR) refletem o cenário de verdade — o chão,
  os muros, o céu — com um **mapa de ambiente** atualizado em volta da câmera. Quanto mais áspero o material,
  mais borrado o reflexo. Desligue em Fases (*Reflexos do cenário nos metais*) para voltar ao reflexo só do
  céu, mais leve.
- **Oclusão de ambiente**: cantos, a base dos muros e o chão encostado nos blocos ficam mais escuros, como na
  vida real (a luz do céu chega menos ali). Ajuste a força em Fases (*Oclusão de ambiente*, 0 = desligada).
  Modelos .glb com textura de oclusão (*Ambient Occlusion* assada no Blender) também a usam.
- **Transparência e água**: numa camada de tiles, **opacidade** menor que 1 a deixa transparente em 3D;
  marque **3D: água** para ela também refletir o céu e o cenário e ondular (o exemplo tem um lago assim, com o
  fundo de pedras aparecendo). Quem anda passa por dentro da água (o chão é o fundo). Modelos .glb seguem o
  modo de transparência do material (*Blend Mode* no Blender): **Opaque** ignora o alfa, **Alpha Clip**
  recorta (folhas, grades) e **Alpha Blend** mistura (vidro) — vidro reflete mais nos ângulos rasantes.
- **Profundidade e cáusticas**: numa camada de água, *profundidade* (tiles) faz a água ficar rasa e clara na
  margem e funda e escura no meio (na *cor do fundo*); *cáusticas* desenham a luz do sol dançando no chão
  embaixo da água (não aparecem na sombra nem na qualidade baixa).
- **Refração**: a água distorce o fundo conforme ondula. Modelos com vidro físico do Blender (*Transmission*
  no material, exportado como `KHR_materials_transmission`) também distorcem o que está atrás conforme o
  relevo do mapa de normais (vidro liso não desloca, como na vida real).
- **Sombra de contato**: com sombras reais, cada objeto ganha uma mancha suave logo embaixo dos pés (ele
  "pisa" no chão mesmo com o sol de lado); some quando pula. A força acompanha a *Oclusão de ambiente*.
- **Céu e neblina**: no mesmo lugar, *Céu em degradê* (cor do alto e do horizonte; o horizonte acompanha a
  inclinação da câmera) e a **neblina** (início e fim em tiles a partir da câmera; fim 0 = sem). A neblina
  usa a cor do horizonte, então o que está longe se funde ao céu. Para noite: céu escuro, ambiente baixo e
  luzes nos objetos.

### Modelos 3D

- **Modelos 3D → + Importar modelo…**: escolha um **.glb** (recomendado: um arquivo com tudo, como os
  exportados pelo Blender ou de pacotes gratuitos low-poly), ou selecione **juntos** o **.obj**, o **.mtl**
  e as texturas. O painel mostra triângulos, partes e tamanho — ou o motivo, se o arquivo não for suportado.
- Em **Objetos**, escolha o **Modelo 3D** de um tipo, a **escala** (1 = altura da caixa de colisão) e o
  **giro** (para corrigir a frente do modelo). Em fases 3D o objeto aparece como o modelo, virado para onde
  anda; em fases 2D continua usando o sprite.
- Use modelos leves (até alguns milhares de triângulos cada).
- **Materiais**: o .glb traz o material PBR — metal e rugosidade (valores ou textura), **mapa de normais**
  (relevo sem mais triângulos) e **emissivo** (brilho próprio, ex.: olhos, telas). O painel Modelos 3D
  mostra o que o modelo usa. Dica: se um modelo aparecer escuro como metal, no Blender ajuste *Metallic*
  para 0 (o padrão do glTF, quando o arquivo não diz nada, é metal).
- **Colisão pela forma do modelo**: objetos **sólidos** com modelo em fases 3D colidem pela pegada do modelo visto
  de cima (o contorno da pedra, do baú), não pela caixa — dá para passar rente a uma pedra redonda. Também dá para
  pular e ficar em pé em cima deles. Desligue em *Objetos* (*Colisão pela forma do modelo*) para voltar à caixa.
- **Animações**: modelos .glb com animações (ex.: personagens com esqueleto) animam sozinhos conforme o
  estado do objeto. Nomes comuns são reconhecidos: *Idle* (parado), *Walk*/*Run* (andando), *Jump*,
  *Attack*/*Punch*, *Hit* (levando dano), *Climb*. Se o seu modelo usa outros nomes, escolha em
  **Objetos → Modelo 3D → Animação do modelo em cada estado**. O painel Modelos 3D lista as animações.
- **Deformações (morph targets)**: modelos .glb com *shape keys* (Blender) — expressões como sorriso ou
  piscar — mostram os nomes no painel Modelos 3D. Animações do arquivo que mexem nesses pesos tocam
  sozinhas; nas regras, a ação **Deformação do modelo 3D** liga uma pelo nome (intensidade 0 a 1, com
  transição), ex.: sorrir ao pegar uma moeda e voltar a 0 depois.
- **Vento**: em **Objetos**, *Balanço ao vento* faz o modelo balançar como se estivesse preso no chão: a base fica
  parada e o topo vai e volta (0 = parado; 1 = grama alta; 0,2–0,4 = árvores; vale também para capas e bandeiras).
  Cada objeto balança no seu ritmo e rajadas passam pelo mapa em ondas.
- **Enfeite**: marque em **Objetos** para grama, flores e pedrinhas espalhadas às centenas. Na qualidade gráfica
  **baixa** eles não aparecem e na **média** aparece a metade (o editor mostra todos), então a qualidade automática
  corta os enfeites primeiro quando o FPS cai. Enfeites também não fazem a sombrinha de contato.
- **Transição**: ao trocar de estado (parado → andando), as animações se misturam por um instante
  (padrão 0,18 s; ajuste em *Transição entre animações*; 0 = troca imediata).

## Partículas

- Dê a um tipo de objeto o comportamento **Partículas** e escolha o **tipo**: *Fogo*, *Fumaça*, *Poeira*,
  *Faíscas*, *Chuva*, *Neve* ou *Personalizado* (cores, velocidade, abertura, duração, gravidade, tamanhos,
  brilho). **Quando**: *Sempre*, *Ao pular*, *Ao aterrissar* ou *Ao andar*. *Quantidade* e *Tamanho*
  multiplicam o padrão do tipo.
- Um objeto pode ter vários (ex.: fogo + fumaça numa fogueira; poeira ao pular + ao aterrissar no herói).
- **Chuva** e **neve** cobrem a tela inteira: ponha o comportamento em qualquer objeto da fase.
- Ação **Emitir partículas**: uma rajada saindo do alvo (ex.: faíscas ao pegar uma moeda).
- Funciona em 2D, isométrico e 3D. Fogo e faíscas *somam luz* (brilham). Na qualidade gráfica média saem
  70% das partículas; na baixa, 35%. Limite de 2500 ao mesmo tempo.
- No exemplo: poeira no pulo e no pouso do herói (fase 1), faíscas ao pegar moedas e uma fogueira na Fase 4.

## Caminhos de patrulha

- Ferramenta **Caminho** (barra da esquerda): no painel, **+ Novo caminho**; depois toque no mapa para adicionar
  pontos (com a grade magnética, no centro do tile) e arraste um ponto para movê-lo. *Fechado* liga o último ao
  primeiro; *Apagar último ponto*, *Renomear* e *Excluir* também ficam ali. Funciona em 2D, isométrico e na
  vista 3D. O caminho escolhido aparece em amarelo; os outros, em azul.
- Dê a um objeto o comportamento **Seguir caminho**: escolha o caminho, a velocidade, o que fazer no fim (*dar a
  volta*, *ir e voltar* ou *parar*) e uma espera em cada ponto.
  - **Plataforma móvel** com caminho leva quem está em cima por qualquer trajeto (não só ida e volta reta).
  - **Inimigo** com patrulha usa o caminho em vez de ir e voltar; se perseguir alguém, volta à ronda depois.
    Inimigos com gravidade (de plataforma) seguem só a posição horizontal dos pontos.
- No exemplo, a Fase 4 tem um **Guarda** fazendo a ronda num retângulo, que só persegue o herói se o enxergar.

## Terreno com relevo (3D)

- Em **Fases/Camadas**, marque **3D: relevo** na camada do chão. Depois use a ferramenta **Relevo** (barra da
  esquerda) — de preferência em **Ver em 3D** — e arraste para esculpir: **Subir**, **Descer**, **Suavizar** e
  **Nivelar** (iguala à altura onde o traço começou), com **raio** e **força**. *Zerar relevo* volta ao plano.
- Quem anda segue o terreno (sobe e desce ladeiras sem "voar"); paredões mais íngremes que ~55° barram; árvores e
  objetos parados ficam apoiados na encosta. Vales podem ficar abaixo do chão: ponha uma camada de **água** com
  elevação negativa para fazer lagos.
- O exemplo tem a **Fase 5 (relevo)**, com morros, um vale com lago e árvores.

## Desenhar em pixel art

- Em **Sprites**, **+ Desenhar (pixel art)…**: escolha o tamanho do quadro (16 a 64 px) e um nome; abre o editor em
  tela cheia. Num sprite que já existe, **Editar desenho (pixel art)**.
- Ferramentas: **lápis**, **borracha**, **balde**, **conta-gotas**, **linha**, **retângulo** e **mover**. Toque numa
  cor da paleta ou em **Cor** para digitar uma (#rrggbb). Dois dedos: aproximar/afastar e mover.
- **Quadros**: ◀ ▶ para navegar, **+ Quadro**, **Duplicar** (bom para animar mexendo pouco), **Excluir quadro**,
  **Espelhar**; **Pele de cebola** mostra o quadro anterior clarinho; **▶ Prévia** toca a animação (8/s).
- **Desfazer/Refazer** por traço. **Salvar** grava o PNG em `images/` e, num desenho novo com mais de um quadro,
  já cria a animação.

## Corte automático de spritesheet

- Em **Sprites**, depois de importar uma folha de animação: **Detectar quadros** acha a largura e a altura do
  quadro sozinho (pelos espaços vazios entre os desenhos; fundo transparente ou da cor do canto). Se os desenhos
  estiverem colados, usa quadros quadrados do tamanho da altura (tira) — confira na grade.
- **Criar animações (uma por linha)**: cria uma animação para cada linha da folha, só com os quadros que têm
  desenho (8 quadros/s, repetindo). Depois renomeie e ajuste em **Animações**.

## Linha de visão e animação manual

- **Condição "Tem linha de visão"**: verdadeira se nada sólido estiver entre quem olha e o alvo (plataformas
  de mão única não tapam; em 3D, só blocos mais altos que os olhos — dá para ver por cima de caixas baixas).
  Ajuste o **alcance** (tiles) e **só olhando para a frente**. Em regras "A todo momento" ou "A cada X
  segundos", escolha o **Tipo de quem olha**: vale se *algum* objeto desse tipo enxergar, e ele vira "o próprio"
  nas ações. Ex.: *A todo momento — se algum Guarda enxerga o jogador — o próprio toca a animação "Alarme"*.
- **Inimigo**: marque *Só persegue se enxergar o alvo* no comportamento Inimigo para ele não "farejar" atrás
  de paredes.
- **Ação "Trocar animação manualmente"**: toca uma animação escolhida (acenar, dançar, comemorar) por cima da
  automática e depois volta ao normal. Duração 0 = uma vez inteira; com duração e *Repetir*, repete até o tempo
  acabar. Em modelos 3D, use o nome da animação do arquivo (vazio = o mesmo nome da animação de sprite).

## Cutscenes

- Menu **Cutscenes** → **+ Nova cutscene**: uma lista de **passos** que acontecem sozinhos, na ordem:
  *Esperar*, *Mostrar diálogo* (espera terminar), *Texto na tela*, *Câmera* (até um objeto, um ponto ou de volta
  ao jogador, com zoom), *Mover objeto* (em tiles, com duração), *Escurecer/clarear a tela* — e **+ Ação…** para
  qualquer ação das regras (tocar som, criar objeto, trocar animação, partículas, ir para a fase...). ▲▼ mudam a
  ordem.
- Toque a cutscene com a ação **Tocar cutscene** numa regra (ex.: *Quando a fase começar*, ou *Quando o jogador
  entrar numa área*). Durante ela o jogador fica sem controle e os botões somem; com *Pode pular*, aparece
  **Pular** (os passos terminam na hora, sem abrir diálogos).
- No exemplo, encostar na **fogueira** da Fase 4 aproxima a câmera, mostra um texto, cura o herói e volta.
- **Narração (abertura de história)**: com a tela escurecida (*Escurecer* com a cor preta), os passos *Texto na tela*
  aparecem grandes e centralizados por cima do escuro, como numa abertura de filme. Clareie a tela para os textos
  voltarem a aparecer em cima do jogo.
- **Áreas invisíveis**: em *Objetos*, marque **Invisível no jogo** num tipo usado só como área de gatilho (ex.: a porta
  da cripta em "Cinzas de Valtorre"). No editor ele aparece apagado; no jogo, não aparece.
- **Giro de cada objeto (3D)**: objetos colocados pelo Claude (MCP) podem ter um giro próprio (`yaw`, em graus), para
  virar casas e personagens; o giro também vale para a colisão pela forma do modelo.

## Pausa e inventário

- Durante o jogo, o botão **⏸** (canto superior direito) — ou o **voltar** do Android no app exportado — abre a
  **pausa**: *Continuar*, *Inventário*, *Qualidade gráfica e FPS*, *Recomeçar* e *Sair* (no app exportado). O jogo
  fica parado enquanto o menu está aberto; ao sair do app no meio do jogo, ele volta pausado.
- **Inventário**: cada item com ícone, quantidade e botões **Usar** (itens marcados como *Pode ser usado*: cura,
  gasta 1 se for consumível e dispara o gatilho **Quando usar item**) e **Equipar/Desequipar** (itens com
  encaixe, como arma e armadura, com os bônus).
- Em **Itens** no editor: *Pode ser usado no inventário*, *Cura ao usar* e *Gasta ao usar*.
- No exemplo, o guia da fase 1 entrega a Espada e duas **Poções de vida**.

## Controle bluetooth e teclado

- Pareie o controle (ou um teclado) no Android e jogue: **direcional/analógico esquerdo** anda, **A** pula,
  **B** ataca, **X** e **L1** = ação 1, **Y** e **R1** = ação 2, **Start** pausa. Teclado: setas ou WASD,
  espaço/Z pula, X ataca, C e V ações, Esc pausa.
- Ao usar o controle, os botões de toque somem; toque na tela para trazê-los de volta.
- Nos menus (pausa, inventário, diálogo, fim): direcional move entre os botões, **A** confirma, **B** volta.
- Vale no editor (ao testar) e no jogo exportado.

## Andar em 360° (analógico)

- O **analógico** do controle e o **joystick na tela** andam em **qualquer ângulo**, não só nas 8 direções,
  e a velocidade acompanha a inclinação: pouco inclinado anda devagar, até o fim corre.
- Vale para personagens *visto de cima*, fases **isométricas** e **3D** (a direção segue a câmera).
  No *personagem de plataforma*, o eixo horizontal dá a velocidade (andar devagar ou correr).
- Joystick na tela: **Controles touch → + Joystick analógico**. Posicione e ajuste o raio na
  pré-visualização. Dica: tire os botões ◀ ▶ se usar o joystick.
- Perto do centro há uma pequena **zona morta** (o personagem não escorrega com o dedo parado no meio).
  Botões e direcional continuam funcionando e têm prioridade quando apertados.
- Escadas e a condição *Botão segurado* entendem o analógico (inclinar mais da metade conta como apertar).
- Durante cutscenes o analógico é ignorado.

## Sensação de jogo: tremor, câmera lenta, congelar e vibrar

Ações novas nas regras (e passos de cutscene):

- **Tremer a câmera**: intensidade e duração. O tremor diminui até parar e agora vale também nas fases 3D.
- **Câmera lenta**: o jogo todo anda mais devagar, por exemplo a 0,3, durante N segundos de tempo real.
  Fica bom no último golpe no chefe.
- **Congelar por um instante**: para o jogo por uma fração de segundo (0,05 a 0,1 s), o "hit-stop" que dá
  peso aos golpes. Combine com *Tremer a câmera* e *Vibrar*.
- **Vibrar o aparelho**: vibração curta (ms) no tablet/celular. Sem vibrador, não faz nada.

## RPG: nível, EXP, atributos e combo

Menu **RPG → Ligar o RPG**. Com ele desligado (o padrão), nada muda nos jogos.

- **Classes**: vida, MP, ataque, defesa e crítico no nível 1, mais o ganho por nível. Escolha a classe inicial; a
  ação **Trocar classe** muda durante o jogo.
- **Nível e EXP**: EXP para o próximo nível = base × nível ^ expoente. Ao subir de nível, vida e MP enchem,
  aparece "Nível N!" e dispara **Quando subir de nível**. A ação **Dar EXP** e a condição **Nível do jogador**
  completam.
- **Dano**: ataque² ÷ (ataque + defesa × peso), com ±10% de variação e crítico (×2 por padrão). Vale para os
  golpes do jogador, os projéteis dele e o contato dos inimigos.
- **Equipamentos** (Itens): dano (ataque), defesa, vida, MP e crítico somam nos atributos. O inventário mostra
  os atributos de cada peça e os do personagem.
- **Inimigos**: comportamento **Atributos de RPG (inimigo)** com vida, ataque, defesa, EXP e ouro no nível 1. Cada
  fase tem **Nível dos monstros** (Fases), e a força cresce com o nível. Derrotar dá EXP e ouro sozinho.
- **MP** recupera devagar (2% por segundo por padrão). **Recuperar MP** enche.
- **Combo**: em **Ataque corpo a corpo**, *Golpes no combo* (até 3). Apertar de novo logo depois emenda o próximo
  golpe, e o último bate mais forte. As animações `attack2` e `attack3` do objeto são usadas no 2º e no 3º golpe.
- **HUD**: novos elementos **Nível e classe**, **Barra de MP** e **Barra de EXP**. Os números de dano sobem dos
  inimigos (amarelos no crítico, vermelhos no jogador).

## Chefes

- No inimigo, **Atributos de RPG**:
  - **Chefe** mostra uma barra de vida com o nome no alto da tela;
  - **Fúria** deixa o chefe mais rápido e com habilidades mais frequentes abaixo de 50% de vida.
- **Habilidade de inimigo** (pode adicionar várias):
  - **pancada no chão** (área em volta) e **investida**;
  - **rajada de tiros** em leque, mirando o jogador;
  - **invocar ajudantes** de um tipo escolhido.
- Toda habilidade tem **aviso antes**: um círculo vermelho e o chefe parado. Dá tempo de fugir, como no Illusia.
- Cada uma tem recarga, força (× ataque), raio, alcance, velocidade, quantidade e uma animação opcional.

## Poderes

Menu **Poderes**: cada poder tem custo de MP, recarga, nível para liberar e um efeito:
- **Corte**: área na frente, com um ou vários acertos.
- **Investida**: avança batendo em quem estiver no caminho, invencível.
- **Projétil**: um ou vários, em leque, podendo atravessar.
- **Área**: em volta ou à frente.
- **Chuva**: várias explosões à frente, uma depois da outra.
- **Cura**: parte da vida máxima.
- **Escudo**: o dano recebido cai para 30%.
- **Fúria**: ataque multiplicado por um tempo.

O dano é o ataque do jogador × o multiplicador do poder, contra a defesa do inimigo (sem RPG: o dano do golpe
× multiplicador). A animação do efeito vem de uma animação do projeto.

Em **RPG → Classes**, escolha os 4 **poderes nos botões** de cada classe. Para os botões na tela, adicione em
**Controles** botões com a ação **Poder 1** a **Poder 4**. O botão mostra a recarga (fatia escura), a falta de MP
(azulado) e o nível que libera (escuro com "Nv N"). Teclado: K, L, I, O. Controle: L2, R2 e os botões dos
analógicos.

## Bullet heaven: hordas, poderes automáticos e menu de nível

Para jogos no estilo "sobreviva à horda" (como *Cinzas de Valtorre*):

- **Gerador de hordas** (comportamento): ponha um objeto com ele na fase (marque *Invisível no jogo*). Inimigos nascem
  em volta do jogador, fora da tela, cada vez mais rápido (por segundo no começo → no máximo, em N segundos), até um
  máximo vivo. O 2º e o 3º tipo entram depois de alguns segundos, um **elite** aparece de tempos em tempos e a horda
  **endurece** (vida e ataque crescem por minuto). Para parar (ex.: amanheceu), use *Para quando esta variável > 0*.
  As variáveis **tempo** (segundos de horda) e **abates** ficam disponíveis para regras e textos; o HUD mostra o
  tempo e os abates no alto da tela.
- **Gema de EXP** (comportamento) + **RPG → Inimigos soltam gema**: cada inimigo derrotado solta uma gema com a EXP
  dele; o jogador puxa as gemas por perto (ímã). Com muitas no chão, elas se juntam.
- **Poderes automáticos**: em **Poderes**, marque *Automático*: o poder ataca sozinho quando a recarga acaba (mirando
  no inimigo mais perto). Os manuais continuam nos botões **Poder 1 a 6**, e o **⚔ ataque** continua manual (no 3D o
  golpe vira para o inimigo mais perto). Tipos novos: **Órbita** (lâminas girando em volta), **Aura** (dano
  contínuo em volta) e **Raio em cadeia** (salta de inimigo em inimigo).
- **Menu de subir de nível**: em **RPG → Menu de escolhas ao subir de nível**, o jogo pausa a cada nível e mostra 3
  cartas: aprender um poder novo, evoluir um que já tem (até o nível máximo do poder: mais dano, área, quantidade e
  recarga menor) ou uma **passiva** (dano, recarga, área, velocidade, vida, ímã, regeneração, armadura, EXP,
  projéteis a mais). Escolha os poderes iniciais. Os poderes manuais aprendidos ocupam o próximo botão livre (os
  botões sem poder ficam escondidos). Toque na carta, ou use ◀ ▶ e A no controle.
- Em 3D, os poderes são desenhados em camadas com brilho, na **cor do poder** (o miolo puxa para o branco): **círculo
  mágico** com runas girando (auras, curas, escudos), **onda de choque** que cresce com faíscas voando (áreas e golpes),
  **corte em meia-lua** virado para onde o herói golpeou, **tiros** com estrela girando e rastro de energia, **lâminas**
  com rastro em arco, **raio** em zigue-zague que muda de forma e **coluna de luz** caindo do céu (chuva). Os golpes dos
  chefes mostram antes um **selo vermelho** que enche até o golpe. As texturas são geradas pela engine (nenhum arquivo
  para importar); na qualidade gráfica baixa saem menos camadas e faíscas.

## Água que atrasa, grades e camadas que somem

- Numa camada **3D: água**, *Velocidade do jogador dentro dela* (`waterSlow`, padrão 0,7): o jogador anda mais devagar
  na água (inimigos não).
- Ação **Mostrar/esconder camada** (pelo nome): ex.: a água que escoa depois de puxar as alavancas.
- Ação **Remover todos de um tipo**: uma grade que abre, uma barreira que cai (com poeira).
- A ação **Mensagem** troca `{variável}` pelo valor (ex.: "Alavanca {alavancas}/3").

## Sons automáticos

Além da ação *Tocar som* nas regras, a engine toca sons sozinha (com um limite para muitos iguais juntos não virarem um
estouro):
- **Objetos** (campos `hurtSound`, `deathSound`, `attackSound`, `pickupSound` do tipo): ao levar dano, ao morrer, ao
  atacar e ao ser pego (gemas, saque). Inimigos soam pela posição (mais baixo longe, esquerda/direita).
- **Poderes**: campo `sound` (ao lançar; os automáticos tocam mais baixo).
- **RPG**: `levelUpSound` (subir de nível) e `loot.rareSound` (item raro/lendário caindo).
- **Música** de cada fase em *Fases → Música*.

## Saque estilo Diablo (itens gerados)

- **RPG → Saque → Ligar o saque**: inimigos soltam armas, armaduras, elmos, amuletos e anéis **gerados na hora**, com
  raridade (**comum**, **mágico** azul, **raro** dourado, **lendário** laranja) e atributos sorteados que crescem com o
  nível (ataque, defesa, vida, MP, crítico). Chance por inimigo e, em **Atributos de RPG (inimigo)**, *Chance de saque*
  (× a do RPG): ponha 25 num elite para ele sempre soltar algo. Chefes soltam sempre 2 itens, no mínimo raros.
- **Objeto do saque no chão**: um tipo (ex.: uma bolsa) que aparece com um **feixe de luz na cor da raridade**. Ao
  encostar, o item vai para o inventário e, com *Equipar sozinho*, é equipado se for melhor que o atual.
- **Baús e recompensas**: ação **Soltar saque** (quantos itens, raridade mínima, sorte, nível a mais).
- No **inventário** (pausa): nome na cor da raridade, nível, atributos, "▲ melhor / ▼ pior que o equipado" e
  **Vender** (vira ouro). Os itens gerados ficam no progresso salvo.

## Subir degrau (rampas em escadinha)

No comportamento **Personagem de plataforma**, a opção **Subir degrau andando (px)** faz o personagem subir
degraus baixos e plataformas de mão única ao andar, sem pular. Ele também desce colado no chão. Serve para rampas
feitas em escadinha de tiles. Com 0 (o padrão), nada muda.

## Illusia (Crônicas de Lumen) convertido

O jogo Illusia virou um projeto da engine: `exemplos/illusia-cronicas-de-lumen.zip`. No tablet, **Importar .zip**.
Tem a vila e as 90 fases das 9 regiões: terreno, panoramas, construções, portais e o Guerreiro.
- **Inimigos comuns** em todas as fases, com vida e dano calculados pelas fórmulas do jogo. Dão ouro, EXP e às
  vezes equipamentos. Vencer todos libera o portal da próxima fase.
- **NPCs da vila** (✋ perto): Ivy, Brida e Taro dão as 22 missões, com objetivos e recompensas. A Brida vende
  poções e equipamentos, o Taro cura.
- **HUD** com vida, ouro, EXP, missões e minimapa.
- **RPG**: nível e EXP, 3 classes (troque com a Ivy), combo de 3 golpes e 4 botões de poder (①②③④) que evoluem
  com o nível, nos 24 poderes do jogo.
- **Chefes** com barra de vida e habilidades com aviso, **mapa do mundo** (portal do portão leste) e a **música**
  de cada região. Detalhes e como converter de novo:
`tools/illusia/LEIA-ME.md`.

## Scripts em Lua (opcional)

As regras prontas resolvem quase tudo. Para lógica que ficaria complicada em regras (contas, laços, listas),
use o menu **Scripts (Lua)**:

- Um script define **funções**. As regras chamam essas funções pela ação **Rodar script** e pela condição
  **Script diz que sim** (verdadeiro se a função devolver `true`). As funções recebem `(eu, outro)`: o próprio
  objeto e o outro.
- Opcionais: `inicio()` roda quando a fase começa e `quadro(dt)` roda a cada passo.
- A tabela **jogo** dá acesso a: variáveis (`jogo.var`, `jogo.definir`, `jogo.somar`; com item:moeda e
  quest:id), mensagens, objetos (`jogo.jogador`, `jogo.objetos("Tipo")`, `jogo.posicao`, `jogo.mover`,
  `jogo.velocidade`, `jogo.vida`, `jogo.varobj`, `jogo.criar`, `jogo.remover`, `jogo.distancia`), tempo e botões.
  `jogo.acao({type = "...", ...})` executa **qualquer ação** das regras. Posições em tiles.
- Também: `jogo.sinal("nome")` (avisa as regras "Quando receber um sinal"), `jogo.grupo(obj, "inimigos")`,
  `jogo.doGrupo("inimigos")` (lista), `jogo.raio(obj, dx, dy, alcance, "wall"|"player"|"object"|"group:x")`
  (acertou, objeto, distância), `jogo.texto("nome", "valor")` (texto {nome} nas telas), `jogo.linhaDoTempo("nome", obj)`,
  `jogo.efeito(obj, "flash", segundos)`, `jogo.marca(x, y, tamanho, "#cor", segundos)`, `jogo.girar(obj, graus)` e
  `jogo.prender(filho, pai)`.
- **Verificar** acusa erros de escrita com a linha. Erros ao jogar aparecem em vermelho no canto da tela e o
  jogo continua.
- Seguro: sem acesso a arquivos ou internet. Um laço infinito vira erro em vez de travar o jogo, e há limite de
  memória.

## Efeitos sonoros e som 3D

- **Sons e músicas → + Criar efeito sonoro…**: escolha um modelo (Moeda, Pulo, Tiro, Explosão, Dano, Power-up,
  Clique), toque em **🎲 Variar** para sortear versões e ajuste onda, tom inicial e final, duração, vibrato e
  arpejo. **▶ Tocar** para ouvir. **Salvar** grava um WAV no projeto, sem precisar de arquivo de fora, e dá para
  editar depois.
- **Tocar som** nas regras tem **De onde vem** (o próprio objeto, o outro ou o jogador) e **Alcance**. Longe do
  jogador o som fica mais baixo e sai do lado certo (esquerda ou direita; em 3D, conforme a câmera).
- **Som ambiente** (em Objetos): som em loop que fica mais alto ao chegar perto, como cachoeira, fogueira ou
  máquina. A fogueira da Fase 4 do exemplo crepita com um som gerado no editor.

## Minimapa

- Em **Interface do jogo (HUD) → + Elemento → Minimapa**: a fase inteira vista de cima, com paredes, plataformas,
  água e chão. Arraste para posicionar e ajuste o tamanho.
- **Só mostrar o que o jogador já explorou**: o mapa vai aparecendo em volta do jogador (raio em tiles).
- Marcas: jogador (amarelo), inimigos (vermelho), itens (dourado), saída (verde) e personagens (azul).
  Em **Objetos → Marca no minimapa** você escolhe a de cada tipo. *Automática* marca o jogador e os inimigos.
- No exemplo, o minimapa da Fase 1 mostra as moedas, a bandeira e o guia.

## Diálogos com ramos e missões com objetivos

**Diálogos** (menu Diálogos): em cada fala, marque **Ramos** para ver as opções avançadas.
- **Rótulo**: um nome para poder pular para esta fala.
- **Só mostrar se**: a fala aparece apenas se a variável tiver o valor pedido.
- **Ao mostrar, mudar a variável**.
- **Depois desta fala**: seguir, pular para um rótulo ou fechar o diálogo.
- **Escolhas desta fala**: cada uma leva a outra fala ("Ir para"), pode aparecer só se uma variável valer algo
  e muda uma variável ao ser escolhida.
- Variáveis: um nome simples é uma variável global; **item:moeda** é a quantidade do item; **quest:id** é a
  missão (0 = não iniciada, 1 = em andamento, 2 = concluída).
- No texto, **{variável}** mostra o valor. Exemplo: "Você tem {item:moeda} moedas".
- O guia da Fase 1 do exemplo tem três escolhas. "Já sei de tudo" só aparece depois de pegar uma moeda.

**Missões** (menu Missões): **objetivos** com contador (texto, variável e alvo; por exemplo Moedas,
item:moeda, 10) e **recompensas** (ações). Quando todos os objetivos chegam no alvo, a missão se conclui
sozinha, dá as recompensas e dispara **Quando concluir missão** nas regras. Durante o jogo, o HUD mostra
"Moedas 3/10" e a pausa ganha **Missões**, com descrição e objetivos.

## Máquina de estados dos inimigos

- Em **Objetos → (inimigo) → Inimigo: patrulhar / perseguir**, toque em **Máquina de estados…**.
- O diagrama mostra cada **estado** numa caixa (a verde é a inicial) e as **setas** com a condição de troca.
  Toque numa caixa para editar e arraste para organizar.
- Cada estado faz uma coisa, com velocidade própria: **ficar parado**, **patrulhar**, **perseguir**, **fugir**,
  **vagar**, **voltar para casa** (onde começou) ou **seguir o caminho**.
- As setas trocam de estado quando: vê o alvo (paredes tapam), não vê, alvo perto ou longe, N segundos no estado,
  vida até N%, levou dano, sem alvo, chegou em casa, sorte (N% por segundo) ou variável do objeto ≥ N.
  Vale a primeira seta da lista que acontecer.
- **Ao entrar no estado**: ações como trocar animação, tocar som ou emitir partículas. Nas Regras,
  **Quando o inimigo entrar no estado** também funciona.
- Gravidade, dano ao encostar, alvo e ataque corpo a corpo continuam vindo do comportamento.
- Exemplo: o *Slime perseguidor* da Fase 3 vaga, persegue quando vê o herói, volta para casa quando o perde de
  vista e foge com pouca vida.

## Terreno automático (bordas e cantos sozinhos)

- Na **paleta de tiles**, em **Terreno automático**, escolha um terreno e pinte normalmente com pincel, linha,
  retângulo, balde ou borracha. O editor escolhe a peça certa (topo, lados, cantos, centro) olhando os vizinhos,
  e acerta os vizinhos também.
- O exemplo já traz o terreno **Chão (grama e terra)**: pintando um bloco, a linha de cima sai com grama e o
  resto com terra. Pinte um degrau em cima e a grama de baixo vira terra.
- **+ Novo terreno**: escolha o formato.
  - **9 tiles (3×3)**: cantos, bordas e centro. É o mais comum.
  - **16 tiles**: uma peça para cada combinação de vizinhos.
  - Desenhe as peças em bloco no tileset (linha a linha), selecione o tile do canto de cima à esquerda e toque
    em **Preencher em bloco**. Também dá para ajustar cada posição.
- *A borda do mapa conta como terreno*: o chão que vai até a borda não ganha contorno nela.
- Mudou as peças de um terreno? Ao concluir, o mapa já pintado é refeito com as peças novas (dá para desfazer).
- Para voltar a pintar tile a tile, toque num tile da paleta.

## Animação suave (portas, elevadores, itens flutuando)

Ações **Animar: mover / girar / tamanho / transparência** nas regras (e como passos de cutscene):

- **Mover**: tiles para o lado, para baixo e de altura (2.5D/3D), a partir de onde o objeto está.
  Exemplos: uma porta que sobe 2 tiles ao pegar a chave; um elevador indo e voltando.
- **Girar** (graus), **Tamanho** (1 = normal) e **Transparência** (0 = invisível) mudam só o desenho, não a
  colisão. Valem para sprites e modelos 3D.
- **Curva**: Constante, Acelerar, Frear, Suave, Passar e voltar, Quicar ou Mola.
- **Repetir**: Uma vez, Ida e volta (sempre) ou Recomeçar (sempre). Também dá para *Esperar antes*.
- **Parar animações suaves** deixa o objeto onde está. A condição **Está animando** diz se ainda está em movimento.
- Um objeto **Sólido** animado (porta, elevador) bloqueia na posição nova.
- Dica: moeda flutuando = *Quando a fase começar* → *Animar: mover* 0,25 tile para cima, Suave, Ida e volta.

## Transições entre fases

- Menu **Título e transições → Transição entre fases**: escolha **Escurecer**, **Cortina** ou
  **Círculo no jogador** (fecha num círculo em volta do herói e abre na fase nova), além da duração e da cor.
- Vale ao trocar de fase e ao reiniciar (por exemplo, quando o herói cai num buraco). Durante a transição o
  jogo fica parado.
- Cada ação **Ir para a fase** e **Reiniciar a fase** pode usar outra transição ou *Nenhuma (corte seco)*.
- O projeto de exemplo usa o círculo.

## Qualidade gráfica

- Durante o jogo, no menu de pausa (**⏸**), *Qualidade gráfica e FPS* escolhe a **qualidade gráfica** e liga o contador de FPS.
  A escolha fica salva no aparelho. No editor, o botão **Qualidade** (barra da esquerda) faz o mesmo e vale
  também para o *Ver em 3D*.
  - **Alta**: tudo (sombras do sol e de até 4 tochas, reflexos do cenário, refração, oclusão), resolução cheia.
  - **Média**: sombra do sol (mapa menor), sombra de 1 tocha, refração e oclusão; reflexos só do céu;
    resolução 85%.
  - **Baixa**: sem sombras reais (volta a sombra redonda), sem reflexos, refração nem oclusão; resolução 70%.
- Em **Exportar APK**, *Qualidade gráfica inicial* define o nível com que o jogo exportado começa (quem joga
  pode trocar no menu de pausa).
- **Automática** (padrão) começa **pelo aparelho**: 4 GB de memória ou mais começa na *Alta*; de 2 a 4 GB na
  *Média* (normal); menos de 2 GB na *Baixa*. Também pesam: pouca memória livre na hora, menos de 4 núcleos, placa
  de vídeo antiga, tela muito grande e **temperatura** (Android 10+). Depois o FPS ajusta durante a partida, e se o
  aparelho esquentar a qualidade desce sozinha (volta a subir quando esfria). O contador de FPS mostra o nível e o
  motivo, ex.: *"qualidade auto: média (3,0 GB de memória)"*. Na Web, usa a memória e os núcleos que o navegador
  informa (ou `?qualidade=0/1/2` no endereço).

## Dois jogadores no mesmo aparelho

- Em **Personagens e objetos**, abra o personagem do segundo jogador e marque **👥 Jogador 2**. Coloque os dois
  na fase: cada um anda, pula, ataca e atira com os próprios controles, e a câmera fica no meio deles.
- **Botões na tela → 👥 Botões para 2 jogadores** divide a tela: metade esquerda para o jogador 1, direita para o 2.
  Qualquer botão pode virar do jogador 2 (marque "Botão do jogador 2").
- Com dois controles bluetooth, o primeiro que for usado comanda o jogador 1 e o outro, o jogador 2.
- Limites desta versão: inimigos perseguem o jogador 1; a vida mostrada na tela é a do jogador 1.

## Pacotes (levar objetos para outro jogo)

- **🎮 Jogo → 🎁 Pacotes**: **Exportar** junta os personagens/objetos marcados com tudo o que usam (imagens,
  animações, sons, modelos, poderes, itens, diálogos, outros objetos) e as regras que falam deles num arquivo
  **.mgpack**. **Importar** junta um .mgpack ao jogo aberto.
- Nada é apagado: o que já existe igual é reaproveitado; o que existe diferente ganha outro nome ("Slime (2)").
  As regras do pacote valem em todas as fases.

## Depurador: inspecionar ao vivo e medidor de desempenho

- No teste pelo editor, abra o 🐞 depurador e toque em **🔎 Objetos**: aparecem os objetos mais perto do jogador.
  Toque num para ver posição, velocidade, vida, grupos e variáveis; mude x, y, vida, velocidade, giro, opacidade ou
  tamanho com − e + (só nesta partida), ou 🗑 para remover.
- **DESEMPENHO** mostra quanto cada parte do jogo leva por passo (regras e scripts, movimento e IA, física,
  colisões, partículas). O passo inteiro tem 16,7 ms; se a soma passar disso, o jogo fica lento.

## 3D: física, marcas, luz do céu, raios de sol e distância

- **Corpo físico** agora funciona em fases 3D (cai, quica, rola, bate em paredes e é empurrado).
- Ação **Deixar marca no chão**: mancha, queimado, pegada (imagem opcional), no 2D e no 3D.
- Em **Fases → luz 3D**: **Luz do céu e do chão** (faces para cima ganham a cor do céu, para baixo a do chão),
  **Raios de sol** (feixes quando o sol aparece na tela) e **Distância de desenho** (objetos longe não aparecem;
  combine com neblina).

## Publicar: Play Store e navegador (Web)

**Play Store (arquivo .aab)** — o GitHub Actions gera o pacote que a Google pede.
1. Crie uma vez a sua **chave de envio** (guarde-a e a senha para sempre; sem ela não dá para atualizar o jogo):
   `keytool -genkeypair -v -keystore envio.jks -alias envio -keyalg RSA -keysize 2048 -validity 10000`
2. No GitHub: **Settings → Secrets and variables → Actions** e crie os segredos
   `MG_UPLOAD_KEYSTORE_BASE64` (o arquivo em base64: `base64 -w0 envio.jks`), `MG_UPLOAD_STORE_PASSWORD`,
   `MG_UPLOAD_KEY_ALIAS` (ex.: `envio`) e `MG_UPLOAD_KEY_PASSWORD`.
3. **Actions → play-store → Run workflow**: escolha `jogo` (um projeto de `projetos/`, com identificador, nome e versão)
   ou `editor` (o próprio app Motor Gráfico). Aumente o **número da versão** a cada envio.
4. Baixe o artifact `play-store-aab` e envie o `.aab` no Play Console (ative a "Assinatura de apps do Google Play").

**Navegador (Web)** — o mesmo motor compilado para WebAssembly/WebGL, com teclado, controle (2 jogadores), toque,
sons, mensagens, diálogos e salvamento no próprio navegador.
- Pelo GitHub: **Actions → web → Run workflow** com o nome do projeto; baixe o artifact `jogo-web`.
- No computador: `source emsdk/emsdk_env.sh && tools/build_web.sh projetos/meu-jogo saida-web`.
- Publique a pasta em qualquer site estático (GitHub Pages, itch.io como "HTML", Netlify). Abrir o `index.html`
  direto do disco não funciona: precisa de um servidor (`python3 -m http.server -d saida-web`).
- No endereço: `?qualidade=0` (rápido), `1` (padrão) ou `2` (bonito); `?fase=<id>` começa numa fase específica.
- Teclas: setas/WASD andam, Espaço/Z pulam, X ataca, C/V são ações, K L I O U P são os poderes, Esc pausa.

## ✨ Estúdio de Criação (personagens, monstros, armas e objetos por texto)

**🎨 Arte → ✨ Estúdio de Criação.** Funciona sem internet, sem conta e sem custo.

1. Escreva o que quer: *"cavaleiro de armadura dourada com espada e escudo"*, *"lobo cinza gigante"*, *"slime azul"*,
   *"baú de madeira"*, *"espada de fogo"*, *"casa pequena"*. Use **sem** para tirar algo: *"orc sem machado"*.
2. Escolha **🧊 3D** ou **🖼 2D** e, se quiser, um estilo (Low poly, Cartoon, Realista, Pixel art).
3. Opcional: **📷 Referência** — escolha uma foto/desenho; as cores dela vão para o personagem.
4. Toque **✨ Gerar**. A prévia aparece: **arraste o dedo** sobre ela para girar; toque **Andar, Correr, Pular,
   Atacar, Defender, Dano, Morrer, Especial** para ver cada animação.
5. Em **Editar**, mude tipo, cores, tamanho, cabeça, braços, pernas, armas, armaduras e acessórios (capa, coroa,
   chifres, asas, cauda...), material, textura (listras, xadrez, escamas, manchas) e detalhe. A prévia se atualiza
   sozinha. **🎲 Nova versão** cria uma variação do mesmo pedido.
6. **➕ Pôr no jogo**: escolha o papel (herói, inimigo, NPC, item, cenário) e o formato. Vira um objeto pronto, com
   comportamento, animações ligadas (parado, andar, pular, atacar, dano, subir) e, no 3D, também a spritesheet para
   fases 2D. Coloque-o na fase com a ferramenta de objetos. Dá para desfazer (↶).
7. **💾 Exportar**: GLB ou glTF (com esqueleto e animações; abre no Blender, Godot, Unity), OBJ + MTL (só a forma) ou
   spritesheet PNG com um `.json` dos quadros. FBX não é gerado: use GLB.

Mais opções:
- **🦴 Animar um modelo do jogo**: pega um modelo 3D parado que você importou, põe esqueleto (humanoide, quadrúpede
  ou simples) e as animações. Funciona melhor com modelos de pé, de frente, braços abertos ou para baixo.
- **📜 Versões**: cada "Pôr no jogo" guarda uma versão em `studio/<nome>/` dentro do jogo; toque para reabrir.
- **☁️ Nuvem (opcional, paga)**: só para quem tem conta num serviço de IA 3D (ex.: Tripo AI). Fica **desligada** até
  você marcar *Permitir gastos na nuvem*. A chave fica só no aparelho. Antes de cada geração aparece o custo estimado
  e o restante do seu limite; nada é enviado sem o seu **sim**. Há limite por geração e por mês.

O gerador do aparelho monta os modelos por regras (não é uma rede neural): entende ~50 tipos de personagens,
criaturas, armas e objetos. Aparelhos com 4 GB de memória ou mais podem usar o detalhe *Alta*.

## Backup

Na tela inicial, **⋮ → Salvar cópia de segurança (.zip)** salva o projeto inteiro (JSON + imagens + sons) onde você escolher.
**Importar .zip** restaura.

**Versões anteriores (automáticas)**: enquanto você edita, o editor guarda sozinho uma versão do jogo a cada 10
minutos de trabalho (as 15 mais novas, só quando algo mudou). Em **⋮ → 🕘 Versões anteriores**, escolha a data e
hora para voltar; a versão de antes de voltar também fica guardada (dá para desfazer). Guarda o `project.json`
(fases, regras, blueprints, tipos); imagens e sons não são copiados.
