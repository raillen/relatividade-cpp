#include "ui.h"

#include <RmlUi/Core.h>

#include "RmlUi_Platform_SDL.h"

namespace rel {

namespace {
Rml::DataModelHandle g_model;
}

Ui::Ui() = default;
Ui::~Ui() { shutdown(); }

bool Ui::init(SDL_Window* window, Rml::RenderInterface* renderer, const std::filesystem::path& assets_dir) {
    window_ = window;
    system_ = std::make_unique<SystemInterface_SDL>(window);

    Rml::SetSystemInterface(system_.get());
    Rml::SetRenderInterface(renderer);
    if (!Rml::Initialise()) return false;
    initialised_ = true;

    const auto fonts = assets_dir / "fonts";
    Rml::LoadFontFace((fonts / "LatoLatin-Regular.ttf").string());
    Rml::LoadFontFace((fonts / "LatoLatin-Bold.ttf").string());

    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    context_ = Rml::CreateContext("hud", Rml::Vector2i(w, h));
    if (!context_) return false;
    context_->SetDensityIndependentPixelRatio(SDL_GetWindowDisplayScale(window));

    // Data binding: o .rml le estes campos pelo nome.
    if (Rml::DataModelConstructor ctor = context_->CreateDataModel("hud")) {
        ctor.Bind("fps", &state_.fps);
        ctor.Bind("driver", &state_.driver);
        ctor.Bind("audio", &state_.audio);
        ctor.Bind("triangles", &state_.triangles);
        ctor.Bind("gravity", &state_.gravity);
        ctor.Bind("message", &state_.message);
        ctor.Bind("spinning", &state_.spinning);
        ctor.BindEventCallback("rotate_gravity",
            [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
                state_.request_rotate_gravity = true;
            });
        ctor.BindEventCallback("toggle_spin",
            [this](Rml::DataModelHandle handle, Rml::Event&, const Rml::VariantList&) {
                state_.spinning = !state_.spinning;
                handle.DirtyVariable("spinning");
            });
        g_model = ctor.GetModelHandle();
    }

    Rml::ElementDocument* doc = context_->LoadDocument((assets_dir / "ui" / "hud.rml").string());
    if (!doc) {
        SDL_Log("Nao consegui carregar ui/hud.rml");
        return false;
    }
    doc->Show();
    return true;
}

void Ui::mark_dirty() {
    if (g_model) g_model.DirtyAllVariables();
}

bool Ui::handle_event(SDL_Event& event) {
    if (!context_) return false;
    if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
        context_->SetDimensions(Rml::Vector2i(event.window.data1, event.window.data2));
        return false;
    }
    // RmlSDL::InputEventHandler devolve true quando o evento NAO foi consumido.
    return !RmlSDL::InputEventHandler(context_, window_, event);
}

void Ui::render() {
    if (!context_) return;
    context_->Update();
    context_->Render();
}

void Ui::shutdown() {
    if (!initialised_) return;
    g_model = {};
    // Rml::Shutdown libera texturas e geometria pelo RenderInterface: o backend
    // grafico ainda precisa estar vivo aqui (main chama ui.shutdown() antes).
    Rml::Shutdown();
    system_.reset();
    context_ = nullptr;
    initialised_ = false;
}

}  // namespace rel
