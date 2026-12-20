// Relatividade: esqueleto do jogo.
//
// Abre uma janela SDL3, desenha um modelo glTF (casa-colmeia, do PolyCraft)
// com SDL_GPU (ou OpenGL 3.3, se o SDL_GPU nao abrir), mostra uma interface
// RmlUi por cima, toca um sino com audio espacial ao lado da casa e roda um
// script Luau (assets/scripts/main.luau) a cada troca de gravidade.
//
// Controles:
//   arrastar com o mouse  gira a camera
//   roda do mouse         aproxima/afasta
//   G                     gira a "gravidade" 90 graus (o "cima" da camera e do ouvinte)
//   Espaco                pausa/retoma o giro automatico
//   Esc                   sai
//
// Opcoes de linha de comando:
//   --renderer auto|gpu|opengl  auto (padrao) tenta SDL_GPU e cai para OpenGL
//   --no-audio                  desliga o som
//   --frames N                  sai depois de N quadros
//   --screenshot ARQ.png        salva o ultimo quadro em PNG
//   --model ARQ.gltf            abre outro modelo
//   --gravity N                 comeca na gravidade N (0 chao, 1 parede oeste, 2 teto, 3 parede leste)

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>

#include "audio.h"
#include "model.h"
#include "render/backend.h"
#include "script.h"
#include "ui.h"

namespace {

enum class RendererChoice { Auto, Gpu, OpenGL };

struct Options {
    RendererChoice renderer = RendererChoice::Auto;
    bool audio = true;
    int frames = -1;
    std::filesystem::path screenshot;
    std::filesystem::path model;
    int gravity = 0;
};

Options parse_args(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--renderer" && i + 1 < argc) {
            const std::string r = argv[++i];
            o.renderer = r == "gpu" ? RendererChoice::Gpu : r == "opengl" ? RendererChoice::OpenGL : RendererChoice::Auto;
        } else if (a == "--no-audio") o.audio = false;
        else if (a == "--frames" && i + 1 < argc) o.frames = std::atoi(argv[++i]);
        else if (a == "--screenshot" && i + 1 < argc) o.screenshot = argv[++i];
        else if (a == "--model" && i + 1 < argc) o.model = argv[++i];
        else if (a == "--gravity" && i + 1 < argc) o.gravity = std::atoi(argv[++i]);
    }
    return o;
}

// As quatro gravidades do prototipo web (chao, parede oeste, teto, parede leste),
// cada uma com o vetor "cima" que ela impoe.
const std::array<std::pair<const char*, glm::vec3>, 4> kGravities{{
    {"Chão", {0.0f, 1.0f, 0.0f}},
    {"Parede oeste", {1.0f, 0.0f, 0.0f}},
    {"Teto", {0.0f, -1.0f, 0.0f}},
    {"Parede leste", {-1.0f, 0.0f, 0.0f}},
}};

// Rotacao que leva o "cima" padrao (+Y) ao "cima" da gravidade `index`.
glm::quat gravity_rotation(std::size_t index) {
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 target = kGravities[index].second;
    // De +Y para -Y o giro e ambiguo (qualquer eixo serve): escolhemos o eixo Z.
    if (glm::dot(up, target) < -0.999f) return glm::angleAxis(glm::pi<float>(), glm::vec3(0.0f, 0.0f, 1.0f));
    return glm::rotation(up, target);
}

// Cria a janela para o backend e inicia o backend. Se falhar, desfaz tudo.
SDL_Window* open_with_backend(rel::RenderBackend& backend, const std::filesystem::path& shader_dir) {
    backend.before_window_created();
    SDL_Window* window = SDL_CreateWindow("Relatividade", 1280, 720,
                                          SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | backend.window_flags());
    if (!window) {
        SDL_Log("SDL_CreateWindow falhou: %s", SDL_GetError());
        return nullptr;
    }
    if (!backend.init(window, shader_dir)) {
        backend.shutdown();
        SDL_DestroyWindow(window);
        return nullptr;
    }
    return window;
}

}  // namespace

int main(int argc, char** argv) {
    const Options opt = parse_args(argc, argv);
    const std::filesystem::path base = SDL_GetBasePath() ? SDL_GetBasePath() : "./";
    const std::filesystem::path assets = base / "assets";
    const std::filesystem::path shaders = base / "shaders";

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init falhou: %s", SDL_GetError());
        return 1;
    }

    // --- Grafico: SDL_GPU primeiro, OpenGL 3.3 como reserva ----------------------
    std::unique_ptr<rel::RenderBackend> backend;
    SDL_Window* window = nullptr;
    if (opt.renderer != RendererChoice::OpenGL) {
        backend = rel::make_sdl_gpu_backend();
        window = open_with_backend(*backend, shaders);
        if (!window && opt.renderer == RendererChoice::Auto)
            SDL_Log("SDL_GPU nao abriu; usando o fallback OpenGL 3.3");
    }
    if (!window && opt.renderer != RendererChoice::Gpu) {
        backend = rel::make_gl_backend();
        window = open_with_backend(*backend, shaders);
    }
    if (!window) {
        SDL_Log("Nenhum backend grafico abriu.");
        SDL_Quit();
        return 1;
    }
    SDL_Log("Graficos: %s", backend->description().c_str());

    std::string error;
    const auto model_path = opt.model.empty() ? assets / "models" / "casa-colmeia.gltf" : opt.model;
    auto model = rel::load_gltf(model_path, &error);
    if (!model) {
        SDL_Log("Modelo: %s", error.c_str());
        return 1;
    }
    backend->upload_model(*model);
    SDL_Log("Modelo %s: %zu triangulos, %zu primitivas", model_path.filename().string().c_str(),
            model->triangle_count(), model->primitive_count);

    // --- Audio espacial: um sino ao lado da casa ---------------------------------
    rel::Audio audio;
    if (opt.audio && audio.init({})) {
        const glm::vec3 bell = model->center() + glm::vec3(model->radius() * 0.9f, 0.0f, 0.0f);
        audio.add_chime_emitter(bell, 660.0f, 1.6f, 0.6f);
    }
    SDL_Log("Audio: %s", audio.backend_name().c_str());

    // --- Scripts Luau ---------------------------------------------------------------
    rel::Scripts scripts;
    if (scripts.init()) {
        std::string script_error;
        if (!scripts.run_file(assets / "scripts" / "main.luau", &script_error))
            SDL_Log("Script: %s", script_error.c_str());
    }

    // --- Interface ----------------------------------------------------------------
    rel::Ui ui;
    if (!ui.init(window, backend->ui_render_interface(), assets)) return 1;
    ui.state().driver = backend->description();
    ui.state().audio = audio.backend_name();
    ui.state().triangles = static_cast<int>(model->triangle_count());

    // Camera orbitando o centro do modelo.
    rel::Camera camera;
    camera.target = model->center();
    float yaw = 0.6f, pitch = 0.35f, distance = model->radius() * 2.2f;
    camera.far_plane = distance * 6.0f;
    std::size_t gravity_index = 0;
    glm::quat up_rotation(1.0f, 0.0f, 0.0f, 0.0f);  // giro suave entre gravidades
    glm::quat up_goal = up_rotation;
    bool dragging = false;
    if (opt.gravity > 0) {
        gravity_index = static_cast<std::size_t>(opt.gravity) % kGravities.size();
        up_rotation = up_goal = gravity_rotation(gravity_index);
    }
    ui.state().gravity = kGravities[gravity_index].first;
    ui.state().message = scripts.gravity_changed(kGravities[gravity_index].first, kGravities[gravity_index].second)
                             .value_or("");
    ui.mark_dirty();

    Uint64 last = SDL_GetTicksNS();
    double fps_timer = 0.0;
    int fps_frames = 0;
    bool running = true;
    int exit_code = 0;

    for (int frame = 0; running; ++frame) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) running = false;
            if (ui.handle_event(ev)) continue;
            switch (ev.type) {
                case SDL_EVENT_KEY_DOWN:
                    if (ev.key.key == SDLK_ESCAPE) running = false;
                    if (ev.key.key == SDLK_G) ui.state().request_rotate_gravity = true;
                    if (ev.key.key == SDLK_SPACE) {
                        ui.state().spinning = !ui.state().spinning;
                        ui.mark_dirty();
                    }
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN: dragging = true; break;
                case SDL_EVENT_MOUSE_BUTTON_UP: dragging = false; break;
                case SDL_EVENT_MOUSE_MOTION:
                    if (dragging) {
                        yaw -= ev.motion.xrel * 0.005f;
                        pitch = glm::clamp(pitch + ev.motion.yrel * 0.005f, -1.4f, 1.4f);
                    }
                    break;
                case SDL_EVENT_MOUSE_WHEEL:
                    distance = glm::clamp(distance * (1.0f - ev.wheel.y * 0.1f), model->radius() * 0.5f,
                                          model->radius() * 6.0f);
                    break;
                default: break;
            }
        }

        const Uint64 now = SDL_GetTicksNS();
        const float dt = static_cast<float>(now - last) / 1e9f;
        last = now;

        // Pedido de girar a gravidade (tecla G ou botao da interface).
        if (ui.state().request_rotate_gravity) {
            ui.state().request_rotate_gravity = false;
            gravity_index = (gravity_index + 1) % kGravities.size();
            up_goal = gravity_rotation(gravity_index);
            ui.state().gravity = kGravities[gravity_index].first;
            ui.state().message =
                scripts.gravity_changed(kGravities[gravity_index].first, kGravities[gravity_index].second)
                    .value_or("");
            ui.mark_dirty();
        }
        up_rotation = glm::slerp(up_rotation, up_goal, glm::clamp(dt * 4.0f, 0.0f, 1.0f));

        if (ui.state().spinning) yaw += dt * 0.25f;
        const glm::vec3 offset(std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw));
        camera.up = up_rotation * glm::vec3(0.0f, 1.0f, 0.0f);
        camera.eye = camera.target + (up_rotation * offset) * distance;

        // O ouvinte e a camera: mesmo lugar, mesmo olhar, mesmo "cima".
        audio.set_listener(camera.eye, camera.target - camera.eye, camera.up);

        fps_timer += dt;
        ++fps_frames;
        if (fps_timer >= 0.25) {
            ui.state().fps = static_cast<int>(fps_frames / fps_timer);
            fps_timer = 0.0;
            fps_frames = 0;
            ui.mark_dirty();
        }

        // --- Quadro -------------------------------------------------------------
        if (!backend->begin_frame()) continue;
        backend->draw_scene(camera);
        backend->begin_ui();
        ui.render();
        backend->end_ui();

        const bool last_frame = opt.frames > 0 && frame + 1 >= opt.frames;
        const std::filesystem::path shot = last_frame ? opt.screenshot : std::filesystem::path();
        if (!backend->end_frame(shot)) exit_code = 1;
        else if (!shot.empty()) SDL_Log("Print salvo em %s", shot.string().c_str());
        if (last_frame) break;
    }

    ui.shutdown();
    scripts.shutdown();
    audio.shutdown();
    backend->shutdown();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return exit_code;
}
