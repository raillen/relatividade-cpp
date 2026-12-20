// Interface do jogo com RmlUi. Quem desenha e o RenderInterface do backend
// grafico em uso (RmlUi_Renderer_SDL_GPU ou RmlUi_Renderer_GL3).
#pragma once

#include <SDL3/SDL.h>

#include <filesystem>
#include <memory>
#include <string>

namespace Rml {
class Context;
class RenderInterface;
}  // namespace Rml

class SystemInterface_SDL;

namespace rel {

// Valores que a tela mostra. Ligados ao documento RML por data binding:
// no .rml, {{fps}} mostra o campo fps, data-event-click chama os eventos.
struct HudState {
    int fps = 0;
    std::string driver;
    std::string audio;
    int triangles = 0;
    std::string gravity = "Chão";
    std::string message;  // texto devolvido pelo script Luau
    bool spinning = true;

    // Pedidos feitos pela interface, lidos e zerados pelo jogo a cada quadro.
    bool request_rotate_gravity = false;
};

class Ui {
public:
    Ui();
    ~Ui();

    bool init(SDL_Window* window, Rml::RenderInterface* renderer, const std::filesystem::path& assets_dir);
    void shutdown();

    // Devolve true se a interface consumiu o evento (o jogo deve ignora-lo).
    bool handle_event(SDL_Event& event);

    HudState& state() { return state_; }
    void mark_dirty();  // avisa o RmlUi que algum campo de state() mudou

    // Atualiza e desenha a interface. Chame entre backend.begin_ui() e backend.end_ui().
    void render();

private:
    SDL_Window* window_ = nullptr;
    std::unique_ptr<SystemInterface_SDL> system_;
    Rml::Context* context_ = nullptr;
    HudState state_;
    bool initialised_ = false;
};

}  // namespace rel
