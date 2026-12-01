# Biblioteca grátis do editor

Arte e sons **originais**, gerados por código por `gerar.py`: personagens, inimigos, itens, blocos (tilesets com
terreno automático), fundos, efeitos sonoros e músicas. Licença **CC0**: livres para qualquer uso, inclusive em
jogos vendidos, sem precisar dar crédito.

- `python3 tools/biblioteca/gerar.py` — refaz tudo em `android/editor/src/main/assets/biblioteca/` (precisa de
  Pillow e numpy; as músicas viram .ogg com o ffmpeg).
- `python3 tools/biblioteca/verificar.py` — confere arquivos, grades de quadros, animações e tamanho (roda em
  `tools/run_tests.sh`).
- `indice.json` descreve cada item (categoria, quadros, animações, comportamento do objeto criado, regra de pegar).
  O editor lê esse arquivo em 🎨 Arte → 📚 Biblioteca grátis.

Para acrescentar itens, crie uma função no `gerar.py` que desenhe a folha e chame `item(...)` com as informações.
