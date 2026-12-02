# Arquitetura

```
┌──────────────────────── App Android (Java) ─────────────────────────┐
│ editor/  ProjectListActivity, EditorActivity, painéis (Sprites,      │
│          Animações, Objetos, Eventos, Fases…) gerados do catálogo    │
│ player/  PlayerActivity (jogo exportado, sem editor)                 │
│ runtime/ GameView (GLSurfaceView) · TouchControlsView · PlaySession  │
│          (HUD + sons) · SoundPlayer · ProjectFiles · NativeBridge     │
└───────────────────────────────┬─────────────────────────────────────┘
                     JNI (strings JSON + toques)
┌───────────────────────────────┴─────────────────────────────────────┐
│ engine/ (C++17, sem Android)                                         │
│  api/     EngineApi (mutex: UI thread × GL thread) · JniBridge        │
│  editor/  Editor: ferramentas, gestos, pinça, desfazer, modo jogar    │
│  game/    Project (JSON) · Catalog · World (física, comportamentos,   │
│           eventos, inventário, missões, câmera)                       │
│  render/  SceneRenderer → DrawList → GLRenderer (GLES 2.0)            │
│                                  └→ SoftRenderer (testes)             │
│  core/    Json, Math                                                  │
└─────────────────────────────────────────────────────────────────────┘
```

## Decisões principais

- **O núcleo não conhece o Android.** Editor, física, eventos e montagem da cena são C++ puro, por isso
  rodam e são testados no Linux. O Java só cuida de janelas, seletor de arquivos, som e repasse de toques.
- **O projeto é um documento JSON** (`project.json`), fonte da verdade do editor. Na hora de jogar ou
  desenhar, o `World` compila o JSON em estruturas tipadas (tipos, camadas, instâncias, regras).
- **Ponte JNI pequena:** ~18 funções. Os painéis Java leem o projeto (`getProject`), editam com `org.json`
  e devolvem (`setProject`), o que entra no desfazer. Ferramentas do mapa usam `command` (JSON) e `touch`.
- **Catálogo único** (`Catalog.cpp`): comportamentos, gatilhos, condições e ações com parâmetros, valores
  padrão e status `pronto`/`planejado`. O editor monta os formulários a partir dele, e o runtime usa os
  mesmos padrões. Adicionar um recurso novo = implementar no `World` + uma entrada no catálogo.
- **Renderização independente da GPU:** a cena vira uma `DrawList` (quads em pixels de tela). O mesmo
  conteúdo vai para o OpenGL ES 2.0 no tablet e para um rasterizador de software nos testes — e o teste
  compara os dois.
- **Passo fixo de 1/60 s** na simulação; a entrada é "travada" por passo para toques rápidos não se perderem.
- **Threads:** o `GLSurfaceView` desenha na thread GL; a UI chama o núcleo na thread principal. Toda
  chamada passa por um mutex em `EngineApi`.

## Coordenadas

- Mundo em pixels; tile `tileSize` (padrão 32). Y cresce para baixo.
- Posição de um objeto = **centro da base da caixa de colisão** ("pés"). O sprite é desenhado alinhado
  pela base, o que dá a ordenação por Y natural para 2.5D; `z` levanta o desenho sem mudar a base.
- Câmera do jogo: `viewHeight` (pixels de mundo visíveis na vertical) define a escala em qualquer tela.

## Renderização 3D

`buildScene3D` (CPU, sem GL) monta triângulos com posição, UV, cor e normal, em lotes por textura, e
preenche a luz (`Lighting3D`: sol, ambiente, até 8 luzes pontuais, matriz do sol, céu e neblina).
`GLRenderer::render3D` faz três passadas: (1) mapa de sombras visto do sol, com a profundidade gravada em
RGBA (não depende de extensões de textura de profundidade); (2) céu em degradê; (3) cena com luz por pixel,
primeiro opacos (recorte de alfa) e depois translúcidos. Estado de framebuffer e viewport é restaurado.
Cada lote tem material (PBR ou difuso; texturas extras de normais, metal/rugosidade e emissivo nas unidades
2–4, recortadas do atlas por uniform) e a sua lista de até 8 luzes (`assignLights` divide lotes grandes por
pedaços do mapa). Lotes `shadowOnly` (silhuetas de sprites viradas para o sol) só entram no mapa de sombras.
Sombras de luzes pontuais: os lotes que projetam sombra vão para a GPU uma vez por quadro (`casterVbo_`) e são
redesenhados no mapa do sol e nas 6 faces do cubo de cada luz com sombra (o shader é
compilado com `POINT_SHADOWS` = quantos cubos cabem no aparelho, unidades 8–11). Refração: cópia da cena opaca
(`glCopyTexSubImage2D`) na unidade 7, feita entre a passada opaca e a translúcida. Oclusão do modelo: unidade 5;
oclusão dos blocos: atributo por vértice (`Vertex3D::ao`). Mapa de ambiente (unidade 6,
`ENV_MAP`): o mesmo desenho da cena (`drawBatches`) vai para uma face do cubo de reflexo por quadro, antes da tela.

## Formato do projeto

Ver o cabeçalho de `engine/src/game/Project.h`. Pastas: `project.json`, `images/`, `sounds/`.
`format` permite migrações futuras; campos ausentes são completados por `normalizeProject`.

## iOS/iPadOS (futuro)

O núcleo C++ é portátil. Uma versão Apple precisaria de: uma camada em **Objective-C++** (equivalente ao
`runtime/` Java: `MTKView`/`CAMetalLayer`, toques do UIKit, AVAudio) e um backend de desenho **Metal**
para a `DrawList` (OpenGL ES está obsoleto no iOS). Por isso a renderização já passa por uma lista
independente de API. Nada de Objective-C foi incluído na versão Android.
