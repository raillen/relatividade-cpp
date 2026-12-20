# Compila shaders GLSL para SPIR-V (formato do Vulkan) na hora do build.
#
# Hoje: so SPIR-V, que cobre Linux e Windows pelo Vulkan.
# Proximo passo (ver documento da stack): passar os .spv pelo SDL_shadercross
# para gerar MSL (Metal, macOS) e DXIL (Direct3D 12), e escolher o formato em
# tempo de execucao com SDL_GetGPUShaderFormats().

find_program(GLSLANG_VALIDATOR NAMES glslangValidator glslang
    HINTS $ENV{VULKAN_SDK}/bin)
if(NOT GLSLANG_VALIDATOR AND NOT EMSCRIPTEN)
    message(FATAL_ERROR
        "glslangValidator nao encontrado. Instale o Vulkan SDK (Windows/macOS) "
        "ou o pacote glslang-tools (Debian/Ubuntu).")
endif()

function(relatividade_compile_shaders target)
    set(out_dir $<TARGET_FILE_DIR:${target}>/shaders/spirv)
    set(spv_files "")
    foreach(src IN LISTS ARGN)
        get_filename_component(name ${src} NAME)
        set(spv ${CMAKE_CURRENT_BINARY_DIR}/shaders/spirv/${name}.spv)
        add_custom_command(
            OUTPUT ${spv}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/shaders/spirv
            COMMAND ${GLSLANG_VALIDATOR} -V ${CMAKE_CURRENT_SOURCE_DIR}/${src} -o ${spv}
            DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${src}
            COMMENT "GLSL -> SPIR-V: ${name}"
            VERBATIM)
        list(APPEND spv_files ${spv})
    endforeach()
    add_custom_target(${target}_shaders DEPENDS ${spv_files})
    add_dependencies(${target} ${target}_shaders)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory ${out_dir}
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${spv_files} ${out_dir}
        COMMENT "Copiando shaders compilados")
endfunction()

# Shaders GLSL 330 do fallback OpenGL: o driver compila na hora, so copiamos.
function(relatividade_copy_gl_shaders target)
    set(sources "")
    foreach(src IN LISTS ARGN)
        list(APPEND sources ${CMAKE_CURRENT_SOURCE_DIR}/${src})
    endforeach()
    add_custom_target(${target}_gl_shaders ALL
        COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:${target}>/shaders/gl
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${sources} $<TARGET_FILE_DIR:${target}>/shaders/gl
        COMMENT "Copiando shaders OpenGL")
    add_dependencies(${target} ${target}_gl_shaders)
endfunction()
