# Motor Gráfico — notas para o Claude

- O dono do projeto escreve em português: responda em português.
- Projetos de jogo feitos com o dono ficam em `projetos/<nome>/` e são editados pelo servidor MCP `motor-grafico`
  (`.mcp.json`, código em `tools/mcp/`). Prefira as ferramentas do MCP a editar `project.json` na mão.
- Fluxo: `criar_projeto`/`receber` → editar → `validar` + `testar` + `print` → `publicar` → commit e push do
  `projetos/<nome>.zip` e da pasta. No tablet: Projetos → **Baixar do Claude**. O tablet devolve com **Enviar ao Claude**
  (vira `projetos/<nome>.zip` no GitHub; faça `git pull` e use `receber`).
- Testes: `tools/run_tests.sh` (tudo; só faça commit se terminar com sucesso).
