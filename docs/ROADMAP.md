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
