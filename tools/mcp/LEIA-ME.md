# Servidor MCP do Motor Gráfico

Permite que o Claude (ou outro assistente com MCP) **crie e edite projetos** usando o mesmo núcleo C++ do editor:
as mudanças passam pela normalização do projeto, `testar` joga a fase de verdade (sem tela) e `print` desenha a fase
com o rasterizador por software.

## Como funciona a troca com o tablet

```
Claude (MCP)                         GitHub (este repositório)            Tablet (editor)
criar/editar em projetos/<nome>/ ──► publicar → projetos/<nome>.zip ──►  Projetos → Baixar do Claude
receber ◄── projetos/<nome>.zip  ◄────────────────────────────────────── Enviar ao Claude
```

O repositório é privado, então o editor precisa de um token do GitHub (uma vez, em "Baixar do Claude"):
GitHub → Settings → Developer settings → Fine-grained tokens → acesso só a este repositório,
permissão **Contents**: *Read-only* para baixar, *Read and write* para também enviar.

## Iniciar

O `.mcp.json` da raiz já registra o servidor: o Claude Code carrega sozinho ao abrir o repositório
(`tools/mcp/mg-mcp.sh` compila o `mg_mcp` na primeira vez em `build-mcp/`). Manualmente:

```
bash tools/mcp/mg-mcp.sh            # projetos em ./projetos (ou MG_PROJETOS=...)
```

Requisitos: cmake e g++ (não precisa de OpenGL).

## Ferramentas

| Ferramenta | Para quê |
|---|---|
| `listar_projetos`, `criar_projeto`, `resumo` | ver e criar projetos (vazio, com arte de exemplo, o exemplo completo ou os modelos `plataforma`, `visto_de_cima`, `3d`, `fps`) |
| `assistente` | uma frase em português vira um jogo pronto (o mesmo assistente do app: estilo, lugar, inimigos, hora, extras) |
| `blueprint` | lógica com blocos ligados: `acao` = `blocos` (catálogo por categoria), `listar` (com problemas e exemplos), `ver`, `salvar`, `exemplo`, `consertar`, `apagar`. Inclui variáveis locais (`getLocal`/`setLocal`) e listas (`listAdd`, `listGet`, `forEachList`...; `scope` global ou local; pino `any`) |
| `ler`, `alterar` | ler e mudar qualquer parte do `project.json` por caminho (`objectTypes/Herói/behaviors/0`) — tudo ou nada |
| `ver_mapa`, `pintar` | tiles como texto (legenda caractere → tile) e pintura por linhas ou retângulos |
| `colocar_objetos`, `remover_objetos` | objetos por coluna/linha (pés na base da célula) ou pixels |
| `importar_imagem`, `importar_som`, `criar_tipo` | assets (com corte automático da spritesheet) e tipos prontos |
| `estudio` | Estúdio de Criação: `acao` = `catalogo`, `provedores`, `plano` (texto → ficha), `gerar` (ficha/texto → `.glb` com esqueleto e animações + prévia; `variar`, `animacao`, `giro`), `spritesheet`, `autorig` (modelo parado → esqueleto + animações), `exportar` (glb, gltf, obj, png → `<projeto>/exportado`), `historico`, `importar` (vira tipo do jogo: `papel`, `modo` 3d/2d) |
| `catalogo` | comportamentos, gatilhos, condições e ações disponíveis, com parâmetros |
| `validar`, `testar`, `print` | conferir referências, jogar com um roteiro de botões e ver a fase |
| `desfazer` | voltar mudanças da sessão |
| `publicar`, `receber` | gerar o `.zip` para o tablet / abrir o `.zip` que o tablet enviou |

Depois de `publicar`, faça commit e push do `.zip` (e da pasta do projeto). Antes de `receber`, `git pull`.

Teste automático: `python3 tools/mcp/test_mcp.py build/mg_mcp /tmp/mcp` (roda em `tools/run_tests.sh`).
