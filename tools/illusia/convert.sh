#!/usr/bin/env bash
# Converte o Illusia (Crônicas de Lumen) num projeto do Motor Gráfico (etapa 1: sprites e fases).
# Uso: tools/illusia/convert.sh <pasta do illusia-2> [saída.zip] [fases]
#   fases: "all" (padrão, a vila e as 90 fases) ou ids separados por vírgula (ex.: lumen,s01,s02).
# Precisa de: node + npm (esbuild é baixado numa pasta temporária), Python 3 com Pillow e Playwright com Chromium
# (para desenhar as construções da vila e gravar as músicas, que no Illusia são feitas por código) e ffmpeg.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "${1:?pasta do illusia-2}" && pwd)"
ZIP="$(realpath -m "${2:-illusia.zip}")"
STAGES="${3:-all}"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

echo "== esbuild"
(cd "$WORK" && npm init -y >/dev/null 2>&1 && npm install esbuild@0.24.0 --silent >/dev/null 2>&1)
ESB="$WORK/node_modules/.bin/esbuild"

echo "== dados das fases (rodando o código do jogo)"
"$ESB" "$HERE/dump.ts" --bundle --platform=node --alias:@il="$REPO/src" --loader:.json=json \
  --outfile="$WORK/dump.cjs" --log-level=error
node "$WORK/dump.cjs" > "$WORK/illusia.json"

echo "== construções e portal (desenhados no Chromium)"
"$ESB" "$HERE/render.ts" --bundle --format=iife --alias:@il="$REPO/src" --loader:.json=json \
  --outfile="$WORK/render.js" --log-level=error
NODE_PATH="$(npm root -g)" node "$HERE/render.cjs" "$WORK/render.js" "$WORK/drawn"

echo "== músicas (gravadas no Chromium com o tocador do jogo)"
"$ESB" "$HERE/music.ts" --bundle --format=iife --alias:@il="$REPO/src" --loader:.json=json \
  --outfile="$WORK/music.js" --log-level=error
NODE_PATH="$(npm root -g)" node "$HERE/render.cjs" "$WORK/music.js" "$WORK/drawn"

echo "== projeto"
python3 -I "$HERE/convert.py" --repo "$REPO" --data "$WORK/illusia.json" --drawn "$WORK/drawn" \
  --out "$WORK/projeto" --zip "$ZIP" --stages "$STAGES"
echo "pronto: $ZIP (no app: Importar .zip)"
