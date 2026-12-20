// Interface fina entre o jogo e a API grafica.
//
// Dois backends implementam esta interface:
//   - SdlGpuBackend: SDL_GPU (Vulkan, Direct3D 12, Metal). Caminho principal.
//   - GlBackend:     OpenGL 3.3 core. Fallback para maquinas sem Vulkan/D3D12/Metal
//                    funcionando (GPUs antigas, drivers quebrados, maquinas virtuais).
//
// Cada backend desenha a cena 3D E entrega ao RmlUi o RenderInterface que combina
// com ele (RmlUi_Renderer_SDL_GPU ou RmlUi_Renderer_GL3). O resto do jogo nao sabe
// qual API esta por baixo.
#pragma once

#include <SDL3/SDL.h>
#include <glm/glm.hpp>

#include <filesystem>
#include <memory>
#include <string>

#include "model.h"

namespace Rml {
class RenderInterface;
}

namespace rel {

struct Camera {
    glm::vec3 eye{0.0f, 0.0f, 10.0f};
    glm::vec3 target{0.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    float fov_y_degrees = 60.0f;
    float near_plane = 0.1f;
    float far_plane = 500.0f;
};

// Valores de cena iguais nos dois backends, para os dois desenharem a mesma imagem.
inline constexpr glm::vec4 kSkyColor{0.10f, 0.11f, 0.16f, 1.0f};
inline glm::vec4 light_direction_and_ambient() { return {glm::normalize(glm::vec3(0.4f, 1.0f, 0.3f)), 0.35f}; }

// Matriz de projecao com profundidade de 0 a 1 (convencao do SDL_GPU, Vulkan, D3D, Metal).
glm::mat4 view_projection(const Camera& camera, float aspect);

enum class BackendKind { SdlGpu, OpenGL };

class RenderBackend {
public:
    virtual ~RenderBackend() = default;

    virtual BackendKind kind() const = 0;

    // Chamado ANTES de criar a janela (o OpenGL precisa configurar atributos aqui).
    virtual void before_window_created() {}
    // Flags extras para SDL_CreateWindow (o OpenGL pede SDL_WINDOW_OPENGL).
    virtual SDL_WindowFlags window_flags() const { return 0; }

    virtual bool init(SDL_Window* window, const std::filesystem::path& shader_dir) = 0;
    virtual void shutdown() = 0;

    virtual bool upload_model(const ModelData& model) = 0;

    // O RenderInterface do RmlUi que combina com este backend.
    virtual Rml::RenderInterface* ui_render_interface() = 0;

    // Quadro: begin_frame -> draw_scene -> begin_ui -> (RmlUi desenha) -> end_ui -> end_frame.
    // begin_frame devolve false quando nao ha o que desenhar (janela minimizada).
    virtual bool begin_frame() = 0;
    virtual void draw_scene(const Camera& camera) = 0;
    virtual void begin_ui() = 0;
    virtual void end_ui() = 0;
    // Mostra o quadro. Se screenshot nao for vazio, salva o quadro em PNG.
    virtual bool end_frame(const std::filesystem::path& screenshot) = 0;

    // Texto para a tela, ex.: "SDL_GPU (vulkan)" ou "OpenGL 3.3 (llvmpipe)".
    virtual std::string description() const = 0;
};

std::unique_ptr<RenderBackend> make_sdl_gpu_backend();
std::unique_ptr<RenderBackend> make_gl_backend();

// Salva pixels RGBA8 (linhas de cima para baixo) em PNG. Usado pelos dois backends.
bool save_png_rgba(const std::filesystem::path& path, const void* pixels, int width, int height,
                   SDL_PixelFormat format);

}  // namespace rel
