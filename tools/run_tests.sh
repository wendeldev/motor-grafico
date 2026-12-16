#!/usr/bin/env bash
# Roda todos os testes que não dependem do tablet:
#   1) núcleo C++ (física, eventos, editor por toque, salvar/abrir, renderização) com AddressSanitizer
#   2) renderer OpenGL ES 2.0 real (EGL sem tela, Mesa) comparado ao rasterizador de referência
#   3) ponte JNI carregada numa JVM de desktop
# Requisitos (Ubuntu): cmake g++ libgles-dev libegl-dev libegl-mesa0 e JDK 17+.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

cmake -S engine -B build -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined" >/dev/null
cmake --build build -j"$(nproc)"
echo "== Testes do núcleo"
./build/engine_tests build/test-out
echo "== Shader por blocos (gerado pelo editor; o teste do OpenGL compila)"
mkdir -p build/blocks && javac -encoding UTF-8 -d build/blocks \
  android/editor/src/main/java/com/motorgrafico/editor/ShaderBlocks.java engine/tests/shaderblocks/ShaderBlocksTest.java
java -cp build/blocks ShaderBlocksTest build/blocks/blocos.glsl
export MG_BLOCKS_GLSL="$ROOT/build/blocks/blocos.glsl"
echo "== Renderer OpenGL ES 2.0"
if [ -x build/gl_render_test ]; then ./build/gl_render_test build/test-out; else echo "(pulado: sem EGL/GLES)"; fi

echo "== Servidor MCP (Claude cria e edita projetos)"
python3 tools/mcp/test_mcp.py build/mg_mcp build/test-out/mcp

echo "== Desempenho (CPU, build otimizado; no tablet use o contador de FPS)"
cmake -S engine -B build-bench -DCMAKE_BUILD_TYPE=Release -DMG_BUILD_GL_TEST=OFF >/dev/null
cmake --build build-bench -j"$(nproc)" --target engine_bench engine_bench3d >/dev/null
./build-bench/engine_bench
./build-bench/engine_bench3d projetos/cinzas-de-valtorre 120

echo "== Ponte JNI"
cmake -S engine -B build-jni -DMG_BUILD_JNI=ON -DMG_BUILD_TESTS=OFF -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build build-jni -j"$(nproc)"
rm -rf build-jni/classes build-jni/tmp && mkdir -p build-jni/classes build-jni/tmp
javac -encoding UTF-8 -d build-jni/classes \
  android/runtime/src/main/java/com/motorgrafico/runtime/NativeBridge.java engine/tests/jni/JniSmokeTest.java
java -Djava.library.path=build-jni -cp build-jni/classes JniSmokeTest "$ROOT" build-jni/tmp

echo "== Controle (gamepad) e teclado: mapeamento"
javac -encoding UTF-8 -d build-jni/input \
  android/runtime/src/main/java/com/motorgrafico/runtime/InputMapper.java engine/tests/input/InputMapperTest.java
java -cp build-jni/input InputMapperTest
javac -encoding UTF-8 -d build-jni/autoq \
  android/runtime/src/main/java/com/motorgrafico/runtime/AutoQuality.java \
  android/runtime/src/main/java/com/motorgrafico/runtime/DeviceTier.java engine/tests/input/AutoQualityTest.java
java -cp build-jni/autoq AutoQualityTest

echo "== Versões automáticas do projeto (backups)"
rm -rf build-jni/abk && javac -encoding UTF-8 -d build-jni/abk \
  android/editor/src/main/java/com/motorgrafico/editor/AutoBackup.java engine/tests/input/AutoBackupTest.java
java -cp build-jni/abk AutoBackupTest

echo "== Biblioteca grátis (arte e sons do editor)"
python3 tools/biblioteca/verificar.py

echo "== Baixar do Claude / Enviar ao Claude (GitHub falso)"
javac -encoding UTF-8 -nowarn -d build-jni/cloud \
  android/editor/src/main/java/com/motorgrafico/editor/CloudSync.java engine/tests/cloud/CloudSyncTest.java
java -cp build-jni/cloud CloudSyncTest

echo "== Editor de pixel art: desenho, quadros e desfazer"
javac -encoding UTF-8 -d build-jni/pixel \
  android/editor/src/main/java/com/motorgrafico/editor/PixelCanvas.java engine/tests/pixel/PixelCanvasTest.java
java -cp build-jni/pixel PixelCanvasTest

# apksig: pacote do Ubuntu (apksigner) ou o que vem no Android SDK (build-tools/*/lib/apksigner.jar).
APKSIG="${APKSIG_JAR:-}"
for c in /usr/share/java/apksig.jar "${ANDROID_HOME:-/nonexistent}"/build-tools/*/lib/apksigner.jar; do
  [ -z "$APKSIG" ] && [ -f "$c" ] && APKSIG="$c"
done
AAPT="$(command -v aapt || true)"
for c in "${ANDROID_HOME:-/nonexistent}"/build-tools/*/aapt; do [ -z "$AAPT" ] && [ -x "$c" ] && AAPT="$c"; done
echo "== Compilação do Java do app contra android.jar (opcional)"
JAR="${ANDROID_JAR:-}"
if [ -z "$JAR" ]; then
  for c in "${ANDROID_HOME:-/nonexistent}"/platforms/android-*/android.jar /usr/lib/android-sdk/platforms/android-*/android.jar; do
    [ -f "$c" ] && JAR="$c"
  done
fi
if [ -n "$JAR" ] && [ -n "$APKSIG" ]; then
  rm -rf build-jni/appclasses && mkdir -p build-jni/appclasses
  javac -source 8 -target 8 -Xlint:-options -encoding UTF-8 -cp "$JAR:$APKSIG" -d build-jni/appclasses \
    $(find android/runtime android/editor android/player -name '*.java')
  echo "Java do app compila contra $JAR"
else
  echo "(pulado: android.jar ou apksig.jar não encontrado)"
fi
echo "== Exportação de APK (modelo gerado com aapt; o CI testa com o modelo real)"
if [ -n "$JAR" ] && [ -n "$APKSIG" ] && [ -n "$AAPT" ]; then
  rm -rf build-jni/export && mkdir -p build-jni/export/cls
  AAPT="$AAPT" engine/tests/export/fake_template.sh "$JAR" "$ROOT/build-jni/export/modelo.apk"
  javac -encoding UTF-8 -cp "$APKSIG" -d build-jni/export/cls \
    android/editor/src/main/java/com/motorgrafico/export/*.java engine/tests/export/ExportTest.java
  java -cp "build-jni/export/cls:$APKSIG" ExportTest build-jni/export/modelo.apk build/test-out/demo build-jni/export/out
  if command -v apksigner >/dev/null; then apksigner verify build-jni/export/out/aventura.apk && echo "apksigner: assinatura ok"; fi
  "$AAPT" dump badging build-jni/export/out/aventura.apk | head -1
else
  echo "(pulado: precisa de android.jar, apksig.jar e aapt — Ubuntu: apt install apksigner aapt android-sdk-platform-23)"
fi
echo "TODOS OS TESTES PASSARAM"
