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

echo "== Compilação do Java do app contra android.jar (opcional)"
JAR="${ANDROID_JAR:-}"
if [ -z "$JAR" ]; then
  for c in "${ANDROID_HOME:-/nonexistent}"/platforms/android-*/android.jar /usr/lib/android-sdk/platforms/android-*/android.jar; do
    [ -f "$c" ] && JAR="$c"
  done
fi
if [ -n "$JAR" ]; then
  rm -rf build-jni/appclasses && mkdir -p build-jni/appclasses
  javac -source 8 -target 8 -Xlint:-options -encoding UTF-8 -cp "$JAR" -d build-jni/appclasses \
    $(find android/runtime android/editor android/player -name '*.java')
  echo "Java do app compila contra $JAR"
else
  echo "(pulado: android.jar não encontrado)"
fi
echo "TODOS OS TESTES PASSARAM"
