# Cinzas de Valtorre — história

## Abertura (cutscene narrada)
1. Há trezentos anos, a vila de Valtorre foi erguida sobre a Pedra-Selo — a rocha que tranca o Abismo de Morvath,
   onde dorme tudo o que já morreu de forma errada.
2. Os Vigilantes, guardiões da vila, mantiveram acesa a Chama do Selo por gerações. Enquanto ela queimasse, os mortos
   dormiriam.
3. Há sete noites, a terra tremeu. A torre do sino caiu... e a Chama se apagou.
4. Da cripta sob a capela subiram os mortos. Levaram o moleiro, os filhos do ferreiro, metade dos que moravam perto do
   cemitério.
5. Aldric, o último Vigilante, desceu à cripta para reacender a Chama. Nunca voltou.
6. Agora, a cada noite, eles voltam em maior número. E esta noite, um andarilho atravessa o portão de Valtorre...

## Personagens da vila
- **Ancião Bertram** — líder; explica o Selo e dá a missão "Reacender a Chama".
- **Irmã Lyra** — curandeira; o irmão Tomas foi levado. Dá 3 poções. "Os mortos têm medo do fogo e da luz."
- **Gorm** — ferreiro; Aldric pedia para afiar uma lâmina negra e dizia ouvir alguém chamando lá de baixo.
- **Nina** — menina; ouve uma voz de homem no fundo do poço que sabe o nome de todos.

## Etapa 2: a primeira noite (feita)
- Na porta da cripta, o cemitério desperta: o jogador vai para o **Cemitério de Valtorre** e precisa **sobreviver até o
  amanhecer (5:00)**. Esqueletos, zumbis (a partir de 0:40), carniçais (1:50), espectros e um **Cavaleiro Ossudo** (elite) a
  cada 70 s. A horda fica mais forte a cada minuto.
- Poderes automáticos: Dardo de Luz ✦, Lâminas Benditas ⚔, Corrente de Raios ⚡, Chama Sagrada 🔥, Chuva de Brasas ☄.
- Poderes nos botões: Onda de Luz ✺, Passo Sombrio ➶, Lança Celeste ➹, Bênção de Lyra ✚, Escudo de Fé ⛨, Fúria do Vigilante ♛.
- Passivas: Força, Agilidade, Vigor, Foco, Alcance, Ímã, Regeneração, Armadura, Sabedoria, Multiplicar.

## Etapa 3: a cripta e Aldric (feita) — fim do Ato I
- No amanhecer, a porta da cripta se abre. **Cripta dos Vigilantes**: salão de entrada, salão das colunas, ossário e
  sala dos sarcófagos (cada um com um baú de saque) e a arena do altar. Os mortos da cripta só atacam quando veem você.
- **Aldric, o Vigilante Caído**: conversa antes da luta, pancada no chão (aviso vermelho), investida, rajada de sombras
  e invoca esqueletos; furioso abaixo da metade da vida. Ao ser derrotado agradece, entrega a tocha benta e avisa:
  "a voz vem de mais fundo... do poço".
- Levar a tocha ao altar reacende a Chama do Selo (azul). Final: "no fundo do poço, alguém ainda chama o nome de Nina...".
- Saque estilo Diablo em todo o jogo: itens comuns, mágicos, raros e lendários com feixes de luz coloridos.

## Ato II — A Voz no Poço (em construção)
- **Abertura (feita):** três dias de paz; o sino volta a tocar; Nina some. Na vila **de dia**: Bertram conta que o poço é
  mais velho que a Pedra-Selo; Lyra dá o **Amuleto da Maré** (e poções); Gorm forja a **Lâmina do Vigilante** com o metal
  de Aldric; **Dália, a mercadora**, vende poções e o "saco misterioso" (item raro ou melhor). Descer pelo poço termina a
  abertura.
- **As Cisternas Afogadas (feita):** túneis alagados sob o poço (a água deixa mais lento), horda de **afogados** (e
  esqueletos, espectros, um Cavaleiro Ossudo de tempos em tempos); **3 alavancas** escoam a água, param a horda e erguem
  a grade do norte; numa sala lateral, a **fita vermelha de Nina**, ainda úmida.
- **As Catacumbas de Morvath (feita):** masmorra maior, com 3 baús, galerias alagadas e a **sala dos ossos**
  (armadilha: a grade desce, 10 esqueletos se levantam; quando todos caem, a grade sobe e sobra saque raro). Um
  **santuário verde** cura tudo uma vez. No fundo, **Mara, a Afogada**, a mãe de Nina: ela pede para ser libertada
  (lágrimas em leque, onda de água, chama afogados). Liberta, conta que Nina está mais fundo, com **o Sussurrante**, e
  avisa: "ele usa as nossas vozes".
- **Próxima etapa:** O Coração do Abismo (o chefe **Sussurrante**); final: Nina salva, o Sussurrante foge para o Abismo de
  Morvath (gancho do Ato III).
- **Modelos da KayKit (feito):** os esqueletos, carniçais, espectros e Cavaleiros Ossudos agora são os personagens do
  pacote KayKit Skeletons (CC0), com as animações juntadas e a malha simplificada para as hordas
  (`tools/valtorre/kaykit.py`).
- **Polimento 3D (feito):** capim, flores, capim seco e cogumelos espalhados pelas fases, balançando ao vento (árvores
  também); texturas de 64 px com variações (grama, calçamento, muro com musgo e rachado); o Andarilho ganhou peitoral,
  ombreiras, braçadeiras, cinto com bolsa e uma capa que esvoaça; zumbis (costelas, rasgos), afogados (algas), Aldric
  (coroa de espinhos, runas, capa) e Mara (cabelo longo, lágrimas que brilham) com mais detalhe.
- **Modelos do dono do projeto (feito):** o Andarilho virou o cavaleiro animado; zumbis, múmias (na cripta) e
  fantasmas (espectros) são os modelos enviados pelo tablet; Gorm, Lyra e Dália usam os aventureiros da KayKit. O
  Demônio fica guardado para ser o Sussurrante (`tools/valtorre/wendel/`).
- **Sons e música (feitos):** efeitos sintetizados (espada, acertos, ossos, gemidos, espectros, gemas, saque, raro, nível,
  poderes, baú, rugido) e três músicas (vila, cemitério, cripta), em `tools/valtorre/sons.py`.

## Rumo do jogo
- Etapa 2: o núcleo bullet heaven (ataque automático, hordas, energia, subir de nível escolhendo poderes).
- Etapa 3: itens no estilo Diablo, a cripta e o chefe — o Vigilante Caído (Aldric, corrompido pelo Abismo).
