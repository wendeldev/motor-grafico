#!/usr/bin/env bash
# Inicia o servidor MCP do Motor Gráfico (compila na primeira vez). Usado pelo .mcp.json da raiz do repositório.
# Os projetos ficam em projetos/ (ou em MG_PROJETOS). Toda a saída da compilação vai para stderr: o stdout é do MCP.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD="$ROOT/build-mcp"
BIN="$BUILD/mg_mcp"
SRC_NEWER=""
if [ -x "$BIN" ]; then
  SRC_NEWER="$(find "$ROOT/engine/src" "$ROOT/tools/mcp" -newer "$BIN" \( -name '*.cpp' -o -name '*.h' \) -print -quit)"
fi
if [ ! -x "$BIN" ] || [ -n "$SRC_NEWER" ]; then
  echo "mg-mcp: compilando o servidor (só na primeira vez ou após mudanças)..." >&2
  cmake -S "$ROOT/engine" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DMG_DESKTOP_GL=OFF -DMG_BUILD_TESTS=OFF >&2
  cmake --build "$BUILD" -j"$(nproc 2>/dev/null || echo 2)" --target mg_mcp >&2
fi
exec "$BIN" "${MG_PROJETOS:-$ROOT/projetos}"
