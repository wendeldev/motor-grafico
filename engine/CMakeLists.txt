# Núcleo da engine (C++17). Usado por:
#  - Android: android/runtime/src/main/cpp/CMakeLists.txt inclui este diretório (MG_ANDROID)
#  - Linux: testes automáticos (cmake -S engine -B build && cmake --build build && ctest)
cmake_minimum_required(VERSION 3.18)
project(motorgrafico_engine CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(MG_BUILD_TESTS "Compilar testes de desktop" ON)
option(MG_BUILD_GL_TEST "Compilar teste do renderer GLES2 com EGL (Mesa)" ON)
option(MG_BUILD_JNI "Compilar a ponte JNI" OFF)
option(MG_BUILD_MCP "Compilar o servidor MCP (tools/mcp) para o Claude editar projetos" ON)
option(MG_DESKTOP_GL "Exigir OpenGL ES no desktop (testes e ponte JNI); OFF = só núcleo + MCP" ON)

set(MG_CORE_SOURCES
    src/core/Json.cpp
    src/audio/Sfx.cpp
    src/game/Catalog.cpp
    src/game/Project.cpp
    src/game/Blueprint.cpp
    src/game/Assistant.cpp
    src/game/Pack.cpp
    src/game/World.cpp
    src/game/Horde.cpp
    src/game/Loot.cpp
    src/game/Physics.cpp
    src/render/Image.cpp
    src/render/AssetLoader.cpp
    src/studio/AssetStudio.cpp
    src/studio/StudioBake.cpp
    src/render/SceneRenderer.cpp
    src/render/Scene3D.cpp
    src/render/Model3D.cpp
    src/render/SoftRenderer.cpp
    src/editor/Editor.cpp
    src/script/Script.cpp
    third_party/stb_impl.cpp
)
# Lua 5.4 (scripts opcionais), compilado como C++: erros do Lua viram exceções.
set(MG_LUA_SOURCES
    third_party/lua/lapi.c
    third_party/lua/lauxlib.c
    third_party/lua/lbaselib.c
    third_party/lua/lcode.c
    third_party/lua/lcorolib.c
    third_party/lua/lctype.c
    third_party/lua/ldebug.c
    third_party/lua/ldo.c
    third_party/lua/ldump.c
    third_party/lua/lfunc.c
    third_party/lua/lgc.c
    third_party/lua/llex.c
    third_party/lua/lmathlib.c
    third_party/lua/lmem.c
    third_party/lua/lobject.c
    third_party/lua/lopcodes.c
    third_party/lua/lparser.c
    third_party/lua/lstate.c
    third_party/lua/lstring.c
    third_party/lua/lstrlib.c
    third_party/lua/ltable.c
    third_party/lua/ltablib.c
    third_party/lua/ltm.c
    third_party/lua/lundump.c
    third_party/lua/lutf8lib.c
    third_party/lua/lvm.c
    third_party/lua/lzio.c
)
set_source_files_properties(${MG_LUA_SOURCES} PROPERTIES LANGUAGE CXX COMPILE_OPTIONS "-w")
list(APPEND MG_CORE_SOURCES ${MG_LUA_SOURCES})

add_library(mgcore STATIC ${MG_CORE_SOURCES})
target_include_directories(mgcore PUBLIC src third_party)
if(NOT EMSCRIPTEN)
    # Carregamento em segundo plano (AssetLoader) usa uma thread.
    find_package(Threads REQUIRED)
    target_link_libraries(mgcore PUBLIC Threads::Threads)
endif()
if(NOT MSVC)
    target_compile_options(mgcore PRIVATE -Wall -Wextra -Wno-unused-parameter)
    set_source_files_properties(third_party/stb_impl.cpp PROPERTIES COMPILE_OPTIONS "-w")
endif()

if(ANDROID)
    # Biblioteca carregada por System.loadLibrary("motorgrafico").
    add_library(motorgrafico SHARED src/api/EngineApi.cpp src/api/JniBridge.cpp src/render/GLRenderer.cpp src/render/GLPost.cpp)
    target_link_libraries(motorgrafico mgcore GLESv2 log android)
    # Páginas de memória de 16 KB (Android 15+ em aparelhos novos): sem isso a biblioteca não
    # carrega nesses aparelhos. Funciona também nos de 4 KB.
    target_link_options(motorgrafico PRIVATE "-Wl,-z,max-page-size=16384")
    # Release (o AGP usa RelWithDebInfo) sem símbolos de depuração: jogos exportados bem menores.
    target_link_options(motorgrafico PRIVATE $<$<NOT:$<CONFIG:Debug>>:-s>)
    # Velocidade (-O2) no código que roda a cada quadro (física, IA, montagem da cena, modelos, renderer);
    # tamanho (-Os) no resto (Lua, leitura de imagens, JSON), que quase não pesa no FPS.
    target_compile_options(mgcore PRIVATE $<$<NOT:$<CONFIG:Debug>>:-O2>)
    target_compile_options(motorgrafico PRIVATE $<$<NOT:$<CONFIG:Debug>>:-O2>)
    set_source_files_properties(${MG_LUA_SOURCES} PROPERTIES COMPILE_OPTIONS "-w;$<$<NOT:$<CONFIG:Debug>>:-Os>")
    set_source_files_properties(third_party/stb_impl.cpp PROPERTIES COMPILE_OPTIONS "-w;$<$<NOT:$<CONFIG:Debug>>:-Os>")
    set_source_files_properties(src/core/Json.cpp PROPERTIES COMPILE_OPTIONS "$<$<NOT:$<CONFIG:Debug>>:-Os>")
    return()
endif()

if(EMSCRIPTEN)
    # Web (navegador): o mesmo núcleo e renderer, com WebGL 1. tools/build_web.sh monta a página com um jogo.
    target_compile_options(mgcore PRIVATE -O2 -fexceptions)
    set_source_files_properties(${MG_LUA_SOURCES} PROPERTIES COMPILE_OPTIONS "-w;-O2;-fexceptions")
    add_executable(motorgrafico_web web/main.cpp src/api/EngineApi.cpp src/render/GLRenderer.cpp src/render/GLPost.cpp)
    target_compile_options(motorgrafico_web PRIVATE -O2 -fexceptions)
    target_link_libraries(motorgrafico_web mgcore idbfs.js)
    set_target_properties(motorgrafico_web PROPERTIES OUTPUT_NAME "motorgrafico" SUFFIX ".js")
    target_link_options(motorgrafico_web PRIVATE -O2 -fexceptions -sFULL_ES2=1 -sMIN_WEBGL_VERSION=1 -sMAX_WEBGL_VERSION=1
        -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=134217728 -sSTACK_SIZE=4194304 -sFORCE_FILESYSTEM=1 -sEXIT_RUNTIME=0
        "-sEXPORTED_FUNCTIONS=['_main','_mg_input','_mg_axis','_mg_touch','_mg_poll','_mg_command','_mg_project','_mg_start']"
        "-sEXPORTED_RUNTIME_METHODS=['ccall','cwrap','FS','UTF8ToString']")
    return()
endif()

# ---------------------------------------------------------------- desktop
if(MG_BUILD_MCP)
    # Servidor MCP: só o núcleo (desenho por software), sem OpenGL.
    add_executable(mg_mcp ${CMAKE_CURRENT_SOURCE_DIR}/../tools/mcp/mg_mcp.cpp)
    target_link_libraries(mg_mcp mgcore)
    target_compile_definitions(mg_mcp PRIVATE MG_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
    # Com OpenGL ES + EGL (Mesa), os prints de fases 3D usam o renderer do jogo.
    find_library(MCP_GLES2_LIB GLESv2)
    find_library(MCP_EGL_LIB EGL)
    if(MCP_GLES2_LIB AND MCP_EGL_LIB)
        target_sources(mg_mcp PRIVATE src/render/GLRenderer.cpp src/render/GLPost.cpp)
        target_link_libraries(mg_mcp ${MCP_GLES2_LIB} ${MCP_EGL_LIB})
        target_compile_definitions(mg_mcp PRIVATE MG_MCP_GL=1)
    endif()
endif()
if(NOT MG_DESKTOP_GL)
    return()
endif()

find_library(GLES2_LIB GLESv2)
find_library(EGL_LIB EGL)

if(NOT GLES2_LIB)
    message(FATAL_ERROR "libGLESv2 não encontrada (Ubuntu: apt install libgles-dev libegl-dev)")
endif()
add_library(mgapi STATIC src/api/EngineApi.cpp src/render/GLRenderer.cpp src/render/GLPost.cpp)
target_link_libraries(mgapi PUBLIC mgcore ${GLES2_LIB})

if(MG_BUILD_JNI)
    find_package(JNI REQUIRED)
    add_library(motorgrafico SHARED src/api/JniBridge.cpp)
    target_include_directories(motorgrafico PRIVATE ${JNI_INCLUDE_DIRS})
    target_link_libraries(motorgrafico mgapi)
endif()

if(MG_BUILD_TESTS)
    enable_testing()
    add_executable(engine_tests tests/engine_tests.cpp)
    target_link_libraries(engine_tests mgapi)
    target_compile_definitions(engine_tests PRIVATE MG_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
    add_test(NAME engine_tests COMMAND engine_tests ${CMAKE_CURRENT_BINARY_DIR}/test-out)
    add_executable(engine_bench tests/bench.cpp)
    target_link_libraries(engine_bench mgcore)
    add_executable(engine_bench3d tests/bench3d.cpp)
    target_link_libraries(engine_bench3d mgcore)

    if(MG_BUILD_GL_TEST AND GLES2_LIB AND EGL_LIB)
        add_executable(gl_render_test tests/gl_render_test.cpp)
        target_link_libraries(gl_render_test mgapi ${EGL_LIB})
        target_compile_definitions(gl_render_test PRIVATE MG_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
        add_test(NAME gl_render_test COMMAND gl_render_test ${CMAKE_CURRENT_BINARY_DIR}/test-out)
    endif()
endif()
