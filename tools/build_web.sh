#!/usr/bin/env bash
# Exporta um jogo para a Web (navegador): tools/build_web.sh <pasta do projeto> <pasta de saída>
# Precisa do Emscripten (emsdk) ativo: source <emsdk>/emsdk_env.sh
# A saída (index.html, motorgrafico.js/.wasm, game.data/.js) pode ir para qualquer site estático
# (GitHub Pages, itch.io...). Abrir o index.html direto do disco não funciona: precisa de um servidor.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PROJ="${1:?uso: tools/build_web.sh <pasta do projeto> <pasta de saída>}"
OUT="${2:?uso: tools/build_web.sh <pasta do projeto> <pasta de saída>}"
[ -f "$PROJ/project.json" ] || { echo "Não achei $PROJ/project.json"; exit 1; }
command -v emcc >/dev/null || { echo "Emscripten não encontrado (source emsdk_env.sh)"; exit 1; }
EMROOT="$(dirname "$(command -v emcc)")"
BUILD="$ROOT/build-web"
emcmake cmake -S "$ROOT/engine" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$BUILD" --target motorgrafico_web -j"$(nproc)"
mkdir -p "$OUT"
cp "$BUILD/motorgrafico.js" "$BUILD/motorgrafico.wasm" "$OUT/"
# Dados do jogo (project.json, imagens, sons, modelos...) montados em /game.
python3 "$EMROOT/tools/file_packager.py" "$OUT/game.data" --preload "$PROJ@/game" --js-output="$OUT/game.js" \
  --exclude '*.mgpack' --exclude '*.zip' --exclude '.git' >/dev/null
# Título da página = nome do jogo (escapado para HTML).
TITLE="$(python3 -c 'import json,sys,html; print(html.escape(json.load(open(sys.argv[1])).get("name","Jogo")))' "$PROJ/project.json")"
python3 - "$ROOT/engine/web/index.html" "$OUT/index.html" "$TITLE" <<'PY'
import sys
src, dst, title = sys.argv[1:4]
open(dst, "w", encoding="utf-8").write(open(src, encoding="utf-8").read().replace("MG_TITULO", title))
PY
echo "Pronto: $OUT (abra com um servidor, ex.: python3 -m http.server -d \"$OUT\")"
