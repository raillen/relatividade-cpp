// Interface do jogo com RmlUi. Quem desenha e o RenderInterface do backend
// grafico em uso (RmlUi_Renderer_SDL_GPU ou RmlUi_Renderer_GL3).
//
// O documento assets/ui/hud.rml mostra: a gravidade atual, o painel de ajustes
// da camera e do giro (como o do prototipo web), a pergunta de tontura, as
// notas, e as camadas por cima da cena (vinheta, tela preta do Corte, ponto
// central e nariz virtual).
#pragma once

#include <SDL3/SDL.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "game/view.h"

namespace Rml {
class Context;
class RenderInterface;
}  // namespace Rml

class SystemInterface_SDL;

namespace rel {

// Uma linha da tabela de medias das notas.
struct NoteRow {
    std::string label;
    std::string mean;  // "2,5"
    std::string bar;   // largura da barra, ex. "50%"
    int count = 0;
};

// Valores que a tela mostra. Ligados ao documento RML por data binding:
// no .rml, {{fps}} mostra o campo fps, data-event-click chama os eventos.
struct HudState {
    int fps = 0;
    std::string driver;
    std::string audio;
    std::string gravity = "Chão";
    std::string gravity_color = "#c4623f";
    std::string message;  // texto devolvido pelo script Luau
    bool tour = false;    // passeio automatico ligado
    bool captured = false;  // mouse preso na cena (olhar com o mouse)

    bool panel_open = true;
    int tab = 0;  // 0 camera, 1 giro, 2 notas, 3 controles

    game::ViewSettings view;  // os controles do painel mexem direto aqui

    // Camadas por cima da cena.
    float vignette = 0.0f;
    float fade = 0.0f;
    float cue = 0.0f;                  // aviso de troca do modo Queda (borda na cor da nova gravidade)
    std::string cue_color = "#c4623f";
    bool switch_hint = false;          // "G troca a gravidade" no meio da escada (troca pela tecla)

    // Pergunta de tontura.
    bool rating_open = false;
    std::string rating_route;  // "do Chão para a Parede oeste"
    float rating_timer = 0.0f;

    // Notas.
    std::vector<NoteRow> notes;
    int note_count = 0;
    std::string notes_status;
    bool clear_armed = false;

    // Pedidos feitos pela interface, lidos e zerados pelo jogo.
    int request_rate = 0;
    bool request_copy_notes = false;
    bool request_clear_notes = false;
    bool request_toggle_tour = false;
    bool request_respawn = false;
    bool settings_changed = false;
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
    void mark_dirty();                     // avisa o RmlUi que algum campo de state() mudou
    void mark_dirty(const char* name);     // so um campo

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
