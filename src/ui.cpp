#include "ui.h"

#include <RmlUi/Core.h>

#include "RmlUi_Platform_SDL.h"

namespace rel {

namespace {
Rml::DataModelHandle g_model;

// Combinacoes prontas do painel "Giro", iguais as do prototipo.
void apply_preset(game::ViewSettings& v, int index) {
    switch (index) {
        case 0:  // Confortavel
            v.mode = 0; v.duration = 0.8f; v.ease = 0; v.horizon = 0.2f; v.vignette = 0.6f; v.fov = 80; v.center_dot = true;
            break;
        case 1:  // Rapido
            v.mode = 0; v.duration = 0.25f; v.ease = 1; v.horizon = 0.0f; v.vignette = 0.3f;
            break;
        case 2:  // Continuo
            v.mode = 1; v.horizon = 0.15f; v.vignette = 0.4f;
            break;
        case 3:  // Corte
            v.mode = 2; v.vignette = 0.0f; v.horizon = 0.0f;
            break;
        case 4:  // Sem ajuda
            v.mode = 0; v.duration = 0.6f; v.ease = 0; v.horizon = 0.0f; v.vignette = 0.0f; v.center_dot = false; v.nose = false;
            break;
        case 6: {  // Queda (Prey): a coluna "Comecar com" do estudo, FOV 60 vertical
            const int person = v.person;
            const game::ViewSettings d;
            v.mode = 3; v.trigger = 1;
            v.fall_gravity = d.fall_gravity; v.fall_delay = d.fall_delay; v.fall_duration = d.fall_duration;
            v.fall_ease = d.fall_ease; v.fall_pivot_eye = d.fall_pivot_eye; v.fall_keep_look = d.fall_keep_look;
            v.fall_zero_velocity = d.fall_zero_velocity; v.fall_cue = d.fall_cue;
            v.fov = 60; v.horizon = 0.0f; v.vignette = 0.5f; v.nose = false; v.center_dot = true;
            v.person = person;
            break;
        }
        default: {  // Padrao (mantem a camera escolhida)
            const int person = v.person;
            v = game::ViewSettings{};
            v.person = person;
        }
    }
}
}  // namespace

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
    Rml::DataModelConstructor ctor = context_->CreateDataModel("hud");
    if (!ctor) return false;
    if (auto row = ctor.RegisterStruct<NoteRow>()) {
        row.RegisterMember("label", &NoteRow::label);
        row.RegisterMember("mean", &NoteRow::mean);
        row.RegisterMember("bar", &NoteRow::bar);
        row.RegisterMember("count", &NoteRow::count);
    }
    ctor.RegisterArray<std::vector<NoteRow>>();

    HudState& s = state_;
    ctor.Bind("fps", &s.fps);
    ctor.Bind("driver", &s.driver);
    ctor.Bind("audio", &s.audio);
    ctor.Bind("gravity", &s.gravity);
    ctor.Bind("gravity_color", &s.gravity_color);
    ctor.Bind("message", &s.message);
    ctor.Bind("tour", &s.tour);
    ctor.Bind("captured", &s.captured);
    ctor.Bind("panel_open", &s.panel_open);
    ctor.Bind("tab", &s.tab);
    ctor.Bind("vignette", &s.vignette);
    ctor.Bind("fade", &s.fade);
    ctor.Bind("cue", &s.cue);
    ctor.Bind("cue_color", &s.cue_color);
    ctor.Bind("switch_hint", &s.switch_hint);
    ctor.Bind("rating_open", &s.rating_open);
    ctor.Bind("rating_route", &s.rating_route);
    ctor.Bind("notes", &s.notes);
    ctor.Bind("note_count", &s.note_count);
    ctor.Bind("notes_status", &s.notes_status);
    ctor.Bind("clear_armed", &s.clear_armed);
    // Ajustes da camera e do giro.
    ctor.Bind("person", &s.view.person);
    ctor.Bind("fov", &s.view.fov);
    ctor.Bind("distance", &s.view.distance);
    ctor.Bind("sensitivity", &s.view.sensitivity);
    ctor.Bind("invert_y", &s.view.invert_y);
    ctor.Bind("head_bob", &s.view.head_bob);
    ctor.Bind("center_dot", &s.view.center_dot);
    ctor.Bind("nose", &s.view.nose);
    ctor.Bind("mode", &s.view.mode);
    ctor.Bind("duration", &s.view.duration);
    ctor.Bind("ease", &s.view.ease);
    ctor.Bind("horizon", &s.view.horizon);
    ctor.Bind("vignette_strength", &s.view.vignette);
    ctor.Bind("color_by_gravity", &s.view.color_by_gravity);
    ctor.Bind("trigger", &s.view.trigger);
    ctor.Bind("fall_gravity", &s.view.fall_gravity);
    ctor.Bind("fall_delay", &s.view.fall_delay);
    ctor.Bind("fall_duration", &s.view.fall_duration);
    ctor.Bind("fall_ease", &s.view.fall_ease);
    ctor.Bind("fall_pivot_eye", &s.view.fall_pivot_eye);
    ctor.Bind("fall_keep_look", &s.view.fall_keep_look);
    ctor.Bind("fall_zero_velocity", &s.view.fall_zero_velocity);
    ctor.Bind("fall_cue", &s.view.fall_cue);

    auto event = [&](const char* name, auto fn) {
        ctor.BindEventCallback(name, [this, fn](Rml::DataModelHandle handle, Rml::Event&, const Rml::VariantList& args) {
            fn(args);
            state_.settings_changed = true;
            handle.DirtyAllVariables();
        });
    };
    auto arg = [](const Rml::VariantList& args) { return args.empty() ? 0 : args[0].Get<int>(); };
    event("set_person", [this, arg](const Rml::VariantList& a) { state_.view.person = arg(a) == 3 ? 3 : 1; });
    event("set_mode", [this, arg](const Rml::VariantList& a) { state_.view.mode = arg(a); });
    event("set_ease", [this, arg](const Rml::VariantList& a) { state_.view.ease = arg(a); });
    event("set_trigger", [this, arg](const Rml::VariantList& a) { state_.view.trigger = arg(a) == 1 ? 1 : 0; });
    event("set_fall_ease", [this, arg](const Rml::VariantList& a) { state_.view.fall_ease = arg(a); });
    event("set_pivot_eye", [this, arg](const Rml::VariantList& a) { state_.view.fall_pivot_eye = arg(a) == 1; });
    event("set_tab", [this, arg](const Rml::VariantList& a) { state_.tab = arg(a); });
    event("preset", [this, arg](const Rml::VariantList& a) { apply_preset(state_.view, arg(a)); });
    event("toggle_panel", [this](const Rml::VariantList&) { state_.panel_open = !state_.panel_open; });
    event("rate", [this, arg](const Rml::VariantList& a) { state_.request_rate = arg(a); });
    event("copy_notes", [this](const Rml::VariantList&) { state_.request_copy_notes = true; });
    event("clear_notes", [this](const Rml::VariantList&) {
        if (state_.clear_armed) state_.request_clear_notes = true;
        state_.clear_armed = !state_.clear_armed;
    });
    event("toggle_tour", [this](const Rml::VariantList&) { state_.request_toggle_tour = true; });
    event("respawn", [this](const Rml::VariantList&) { state_.request_respawn = true; });
    // Sliders e caixas de marcar mudam os campos sozinhos; este evento so avisa o jogo.
    event("changed", [](const Rml::VariantList&) {});
    g_model = ctor.GetModelHandle();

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

void Ui::mark_dirty(const char* name) {
    if (g_model) g_model.DirtyVariable(name);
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
