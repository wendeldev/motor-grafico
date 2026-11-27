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

## Etapa 3 — exportação para APK independente

**Onde compila:** no próprio tablet, **sem compilar código**. O jogo é só dados (`project.json`, imagens,
sons); o código já existe pronto no app `player`. A exportação será:

1. O CI gera um **APK modelo** do `player` (sem jogo), embutido no app do editor.
2. No tablet, o editor copia o modelo e insere os arquivos do projeto em `assets/game/` (é um zip).
3. Troca o identificador do pacote (`com.motorgrafico.player` → `com.seunome.meujogo`), o nome e o ícone.
   O nome do pacote fica no `AndroidManifest.xml` binário; o modelo é gerado com um identificador
   "reserva" de tamanho fixo para a troca ser uma substituição de bytes do mesmo tamanho.
4. Assina o APK com a biblioteca **apksig** (Java puro, roda no Android) usando uma chave do usuário.
5. Abre o instalador do Android (permissão `REQUEST_INSTALL_PACKAGES`).

Riscos conhecidos e alternativa: se a troca de identificador no manifesto binário se mostrar frágil, a
alternativa é um **serviço externo**: o editor envia o .zip do projeto para um workflow do GitHub Actions
(o mesmo que já compila os APKs), que gera o APK/AAB e o deixa para baixar. Isso exige conta no GitHub e
internet, mas também é o caminho necessário para publicar na Play Store (AAB + chave de upload).

A estrutura já prevê isso desde agora: módulo `player` separado, núcleo compartilhado no `runtime`,
jogo lido de uma pasta comum, e o `PlayerActivity` já roda um projeto colocado em `assets/game`.

## Etapa 4 — interface do jogo e conteúdo

- Editor de HUD (posicionar textos, ícones de itens, barras de vida).
- Diálogos com NPC e escolhas; tela de título e de fim; salvar progresso do jogador.
- Comportamentos: projétil/tiro, plataforma móvel, escada, busca de caminho; gatilho "entrar numa área".

## Etapa 5 — 2.5D avançado e desempenho

- Sombras projetadas, mapas isométricos, câmera com zoom por fase.
- Atlas de texturas e lotes maiores; perfil de desempenho no tablet.

## Etapa 6 — 3D (posterior)

Cenários 3D de verdade exigem outra base: malhas, materiais, câmera 3D, iluminação, profundidade e
física 3D. O plano é um renderer GLES 3.0 separado reaproveitando projeto, eventos e editor por toque.
Não está incluído nem prometido nas etapas anteriores.

## O que não será prometido

Nenhuma etapa gera "qualquer mecânica automaticamente". Mecânicas novas entram como comportamentos,
condições ou ações implementados no `World` e registrados no catálogo; até lá aparecem como "(em breve)".
