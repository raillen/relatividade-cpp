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
#include <vector>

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

// Luz e neblina da cena. Os dois backends usam os mesmos valores e o mesmo
// calculo no shader, para desenharem a mesma imagem.
struct Lighting {
    glm::vec3 sky_color{0.804f, 0.769f, 0.698f};      // fundo e neblina (#cdc4b2)
    float fog_near = 34.0f;
    float fog_far = 175.0f;
    glm::vec3 sun_direction{0.45f, 1.0f, 0.3f};       // direcao PARA o sol
    float sun_strength = 0.62f;
    glm::vec3 fill_direction{-0.35f, -1.0f, -0.5f};   // luz de preenchimento, de baixo
    float fill_strength = 0.22f;
    glm::vec3 hemisphere_sky{1.0f, 0.953f, 0.875f};   // luz do ceu (#fff3df)
    glm::vec3 hemisphere_ground{0.725f, 0.698f, 0.769f};  // luz que volta do chao (#b9b2c4)
    float hemisphere_strength = 0.5f;
};

// Uma malha enviada a GPU com upload_mesh().
using MeshHandle = int;
inline constexpr MeshHandle kNoMesh = -1;

// Um desenho: malha, posicao/giro/escala e uma cor que multiplica a dos vertices.
struct DrawItem {
    MeshHandle mesh = kNoMesh;
    glm::mat4 transform{1.0f};
    glm::vec4 tint{1.0f};
};

// Tudo o que um quadro da cena 3D precisa.
struct SceneFrame {
    Camera camera;
    Lighting lighting;
    std::vector<DrawItem> items;
};

// Matriz de projecao com profundidade de 0 a 1 (convencao do SDL_GPU, Vulkan, D3D, Metal).
glm::mat4 view_projection(const Camera& camera, float aspect);

// Uniforms da malha, iguais nos dois backends (layout std140).
struct MeshVertexUniforms {
    glm::mat4 view_proj;
    glm::mat4 model;
    glm::vec4 tint;
};
struct MeshFragmentUniforms {
    glm::vec4 sun;          // xyz direcao para o sol (normalizada), w forca
    glm::vec4 fill;         // xyz direcao da luz de preenchimento, w forca
    glm::vec4 hemi_sky;     // rgb luz do ceu, a forca da luz ambiente
    glm::vec4 hemi_ground;  // rgb luz do chao
    glm::vec4 fog;          // rgb cor da neblina, a sem uso
    glm::vec4 fog_range;    // x comeco, y fim da neblina
};
MeshFragmentUniforms fragment_uniforms(const Lighting& lighting);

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

    // Envia uma malha para a GPU. Devolve kNoMesh se falhar.
    virtual MeshHandle upload_mesh(const ModelData& model) = 0;
    // Libera a malha (ao recarregar o mapa). O handle deixa de desenhar.
    virtual void release_mesh(MeshHandle mesh) = 0;

    // O RenderInterface do RmlUi que combina com este backend.
    virtual Rml::RenderInterface* ui_render_interface() = 0;

    // Quadro: begin_frame -> draw_scene -> begin_ui -> (RmlUi desenha) -> end_ui -> end_frame.
    // begin_frame devolve false quando nao ha o que desenhar (janela minimizada).
    virtual bool begin_frame() = 0;
    virtual void draw_scene(const SceneFrame& frame) = 0;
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
