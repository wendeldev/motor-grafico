# Guia do editor no tablet

Tudo funciona por toque. O teclado virtual só aparece se você tocar num campo de texto (nomes);
números têm botões **−** e **+**.

## Primeiro contato: projeto de exemplo

1. Abra o app → **Criar projeto de exemplo**.
2. Toque em **▶ Jogar**. Use **◀ ▶** para andar, **A** para pular, **B** para atacar.
   Pegue as moedas (contador no canto), derrote os slimes, chegue à bandeira para ir à Fase 2.
3. **■ Parar** (ou o botão voltar) volta ao editor sem alterar o projeto.

## Fluxo da primeira entrega (do zero)

1. **+ Novo projeto** → dê um nome. Ele já vem com a Fase 1 e as camadas *Fundo*, *Chão* e *Objetos*.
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

**Controles** permite mudar texto, ação, posição e tamanho de cada botão. Os comportamentos usam:
Esquerda/Direita/Pular (plataforma), Cima/Baixo (visto de cima), Atacar (ataque corpo a corpo).
Ação 1 e Ação 2 servem para regras ("Quando apertar o botão").

## Backup

Na tela inicial, **Backup .zip** salva o projeto inteiro (JSON + imagens + sons) onde você escolher.
**Importar .zip** restaura.
