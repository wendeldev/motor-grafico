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
echo "== Renderer OpenGL ES 2.0"
if [ -x build/gl_render_test ]; then ./build/gl_render_test build/test-out; else echo "(pulado: sem EGL/GLES)"; fi

echo "== Ponte JNI"
cmake -S engine -B build-jni -DMG_BUILD_JNI=ON -DMG_BUILD_TESTS=OFF -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build build-jni -j"$(nproc)"
rm -rf build-jni/classes build-jni/tmp && mkdir -p build-jni/classes build-jni/tmp
javac -encoding UTF-8 -d build-jni/classes \
  android/runtime/src/main/java/com/motorgrafico/runtime/NativeBridge.java engine/tests/jni/JniSmokeTest.java
java -Djava.library.path=build-jni -cp build-jni/classes JniSmokeTest "$ROOT" build-jni/tmp

APKSIG="${APKSIG_JAR:-/usr/share/java/apksig.jar}"
echo "== Compilação do Java do app contra android.jar (opcional)"
JAR="${ANDROID_JAR:-}"
if [ -z "$JAR" ]; then
  for c in "${ANDROID_HOME:-/nonexistent}"/platforms/android-*/android.jar /usr/lib/android-sdk/platforms/android-*/android.jar; do
    [ -f "$c" ] && JAR="$c"
  done
fi
if [ -n "$JAR" ]; then
  rm -rf build-jni/appclasses && mkdir -p build-jni/appclasses
  javac -source 8 -target 8 -Xlint:-options -encoding UTF-8 -cp "$JAR:$APKSIG" -d build-jni/appclasses \
    $(find android/runtime android/editor android/player -name '*.java')
  echo "Java do app compila contra $JAR"
else
  echo "(pulado: android.jar não encontrado)"
fi
echo "== Exportação de APK (modelo gerado com aapt; o CI testa com o modelo real)"
if [ -n "$JAR" ] && [ -f "$APKSIG" ] && command -v aapt >/dev/null; then
  rm -rf build-jni/export && mkdir -p build-jni/export/cls
  engine/tests/export/fake_template.sh "$JAR" "$ROOT/build-jni/export/modelo.apk"
  javac -encoding UTF-8 -cp "$APKSIG" -d build-jni/export/cls \
    android/editor/src/main/java/com/motorgrafico/export/*.java engine/tests/export/ExportTest.java
  java -cp "build-jni/export/cls:$APKSIG" ExportTest build-jni/export/modelo.apk build/test-out/demo build-jni/export/out
  if command -v apksigner >/dev/null; then apksigner verify build-jni/export/out/aventura.apk && echo "apksigner: assinatura ok"; fi
  aapt dump badging build-jni/export/out/aventura.apk | head -1
else
  echo "(pulado: precisa de android.jar, apksig.jar e aapt — Ubuntu: apt install apksigner aapt android-sdk-platform-23)"
fi
echo "TODOS OS TESTES PASSARAM"
