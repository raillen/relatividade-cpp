cmake_minimum_required(VERSION 3.24)

project(Relatividade
    VERSION 0.1.0
    DESCRIPTION "Metroidvania infinito inspirado em Relatividade, de M. C. Escher"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Tipo de build" FORCE)
endif()

option(RELATIVIDADE_TESTS "Compila os testes (doctest + CTest)" ON)

# Todas as bibliotecas de terceiros, com versao fixa.
include(cmake/Dependencies.cmake)
include(cmake/Shaders.cmake)

# ---------------------------------------------------------------------------
# Biblioteca do motor (tudo menos o main), para os testes poderem usar.
# ---------------------------------------------------------------------------
set(RELATIVIDADE_GPU_SOURCES
    src/render/gpu_backend.cpp
    ${rmlui_SOURCE_DIR}/Backends/RmlUi_Renderer_SDL_GPU.cpp)
if(EMSCRIPTEN)
    # No navegador nao ha SDL_GPU (o SDL 3.4 nao tem backend WebGPU): so o OpenGL, como WebGL2.
    set(RELATIVIDADE_GPU_SOURCES "")
endif()

add_library(relatividade_core STATIC
    src/model.cpp
    src/audio.cpp
    src/script.cpp
    src/ui.cpp
    src/map/brush.cpp
    src/map/map.cpp
    src/map/map_file.cpp
    src/game/world.cpp
    src/game/player.cpp
    src/game/tour.cpp
    src/game/view.cpp
    src/game/ratings.cpp
    src/game/director.cpp
    src/render/common.cpp
    src/render/gl_backend.cpp
    # Backends oficiais do RmlUi (vem do pacote do RmlUi):
    # plataforma SDL3, renderizador SDL_GPU e renderizador OpenGL 3 (fallback).
    ${rmlui_SOURCE_DIR}/Backends/RmlUi_Platform_SDL.cpp
    ${rmlui_SOURCE_DIR}/Backends/RmlUi_Renderer_GL3.cpp
    ${RELATIVIDADE_GPU_SOURCES}
)
if(EMSCRIPTEN)
    target_compile_definitions(relatividade_core PUBLIC RMLUI_PLATFORM_EMSCRIPTEN)
endif()
target_include_directories(relatividade_core PUBLIC src ${rmlui_SOURCE_DIR}/Backends)
target_compile_definitions(relatividade_core PUBLIC RMLUI_SDL_VERSION_MAJOR=3 GLM_FORCE_DEPTH_ZERO_TO_ONE GLM_ENABLE_EXPERIMENTAL)
target_link_libraries(relatividade_core PUBLIC
    SDL3::SDL3
    SDL3_image::SDL3_image
    RmlUi::RmlUi
    fastgltf::fastgltf
    glm::glm
    miniaudio
    Luau.VM
    Luau.Compiler
    Jolt
)
if(MSVC)
    target_compile_options(relatividade_core PRIVATE /W4)
else()
    target_compile_options(relatividade_core PRIVATE -Wall -Wextra)
endif()

# ---------------------------------------------------------------------------
# Executavel do jogo
# ---------------------------------------------------------------------------
add_executable(relatividade src/main.cpp)
target_link_libraries(relatividade PRIVATE relatividade_core)

# SDL_GPU: GLSL -> SPIR-V no build. OpenGL: GLSL 330 copiado como texto.
if(NOT EMSCRIPTEN)
    relatividade_compile_shaders(relatividade
        shaders/spirv/mesh.vert
        shaders/spirv/mesh.frag
    )
endif()
relatividade_copy_gl_shaders(relatividade
    shaders/gl/mesh.vert
    shaders/gl/mesh.frag
)

# Versao web: gera relatividade.html, .js e .wasm. Os assets e os shaders
# OpenGL vao embutidos no .wasm (a pagina do claude.ai nao serve arquivos .data).
if(EMSCRIPTEN)
    set_target_properties(relatividade PROPERTIES SUFFIX ".html")
    target_link_options(relatividade PRIVATE
        -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2
        -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=64MB -sSTACK_SIZE=1MB -sMINIFY_HTML=0
        "SHELL:--shell-file ${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html"
        "SHELL:--embed-file ${CMAKE_CURRENT_SOURCE_DIR}/assets@/assets"
        "SHELL:--embed-file ${CMAKE_CURRENT_SOURCE_DIR}/shaders/gl@/shaders/gl")
    set_property(TARGET relatividade APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html)
endif()

# Gerador de mapas: grava os mapas montados em C++ (build_room_map) como .map.
# `cmake --build build --target mapas` atualiza assets/maps/ no codigo-fonte.
if(NOT EMSCRIPTEN)
    add_executable(relatividade_mapas tools/gerar_mapas.cpp)
    target_link_libraries(relatividade_mapas PRIVATE relatividade_core)
    add_custom_target(mapas
        COMMAND relatividade_mapas ${CMAKE_CURRENT_SOURCE_DIR}/assets/maps
        DEPENDS relatividade_mapas
        COMMENT "Gravando assets/maps a partir dos geradores")
endif()

# Copia assets (modelos, UI, fontes) para perto do executavel a cada build,
# assim mudar um .rml ou .rcss nao exige recompilar nada.
add_custom_target(relatividade_assets ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:relatividade>/assets
    COMMENT "Copiando assets")
add_dependencies(relatividade relatividade_assets)

# ---------------------------------------------------------------------------
# Testes
# ---------------------------------------------------------------------------
if(RELATIVIDADE_TESTS)
    enable_testing()
    add_executable(relatividade_tests tests/test_main.cpp tests/test_model.cpp tests/test_audio.cpp tests/test_script.cpp tests/test_player.cpp tests/test_view.cpp tests/test_fall.cpp tests/test_map.cpp)
    target_link_libraries(relatividade_tests PRIVATE relatividade_core doctest::doctest)
    target_compile_definitions(relatividade_tests PRIVATE
        RELATIVIDADE_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets")
    add_test(NAME unidade COMMAND relatividade_tests)

    # Teste de fumaca: abre a janela, desenha alguns quadros e salva um print.
    # Precisa de um driver de video (no CI Linux: Xvfb + lavapipe).
    add_test(NAME fumaca_sdl_gpu
        COMMAND relatividade --renderer gpu --no-audio --frames 30 --screenshot ${CMAKE_BINARY_DIR}/fumaca-gpu.png)
    add_test(NAME fumaca_opengl
        COMMAND relatividade --renderer opengl --no-audio --frames 30 --screenshot ${CMAKE_BINARY_DIR}/fumaca-opengl.png)
    # Passeio automatico com passo fixo: 12 s de jogo, ja no teto, em terceira pessoa.
    add_test(NAME fumaca_passeio
        COMMAND relatividade --renderer auto --no-audio --tour --camera 3 --dt 0.0166 --frames 700
                --screenshot ${CMAKE_BINARY_DIR}/fumaca-passeio.png)
    # O mesmo passeio no modo Queda: a escada avisa, a gravidade muda aos poucos e o corpo cai.
    add_test(NAME fumaca_queda
        COMMAND relatividade --renderer auto --no-audio --tour --camera 3 --mode queda --dt 0.0166 --frames 700
                --screenshot ${CMAKE_BINARY_DIR}/fumaca-queda.png)
    set_tests_properties(fumaca_sdl_gpu fumaca_opengl fumaca_passeio fumaca_queda PROPERTIES LABELS "gpu")
endif()
