// Relatividade: a sala de quatro gravidades do prototipo web, em C++.
//
// O personagem anda pela sala (Jolt CharacterVirtual), sobe as escadas de 45
// graus e, no meio delas, a gravidade troca para a outra superficie. A camera
// (primeira ou terceira pessoa) gira junto de um dos tres jeitos: Giro,
// Continuo ou Corte. Depois de cada giro o jogo pergunta quanto ele deixou
// tonto, e o painel mostra as medias. O quarto jeito, Queda, segue o Prey de
// 2006: a gravidade muda aos poucos e voce cai ate a nova superficie.
//
// Usa os callbacks de main do SDL3 (SDL_AppInit/Event/Iterate/Quit): assim o
// mesmo codigo roda no desktop e no navegador (Emscripten), onde o laco
// principal e do navegador e nao do jogo.
//
// Controles: clique na cena para olhar com o mouse, WASD anda, Shift corre,
// Espaco pula, G troca a gravidade, V troca a camera, P liga o passeio automatico, R volta ao
// inicio, H mostra o painel, 1 a 5 respondem a pergunta, Esc solta o mouse
// (e sai, no desktop, se o mouse ja estiver solto).
//
// Opcoes de linha de comando:
//   --renderer auto|gpu|opengl  auto (padrao) tenta SDL_GPU e cai para OpenGL
//   --no-audio                  desliga o som
//   --camera 1|3                comeca em primeira ou terceira pessoa
//   --mode giro|continuo|corte|queda  jeito de girar a camera
//   --trigger escada|tecla      troca sozinha no meio da escada ou so pela tecla G
//   --tour                      comeca no passeio automatico
//   --frames N                  sai depois de N quadros
//   --dt SEGUNDOS               passo fixo por quadro (testes e prints reproduziveis)
//   --screenshot ARQ.png        salva o ultimo quadro em PNG
//   --no-panel                  esconde o painel de ajustes
//   --tab camera|giro|notas|controles  aba do painel aberta no inicio
//   --no-save                   nao le nem grava ajustes e notas
//   --map ARQ.map               mapa (padrao: assets/maps/sala.map). No desktop, o jogo
//                               relê o arquivo quando ele muda e continua de onde estava.

#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include "audio.h"
#include "game/director.h"
#include "game/player.h"
#include "game/ratings.h"
#include "game/tour.h"
#include "game/view.h"
#include "game/world.h"
#include "map/map_file.h"
#include "model.h"
#include "render/backend.h"
#include "script.h"
#include "ui.h"

namespace {

using namespace rel;

enum class RendererChoice { Auto, Gpu, OpenGL };

struct Options {
    RendererChoice renderer = RendererChoice::Auto;
    bool audio = true;
    int frames = -1;
    float fixed_dt = 0.0f;
    std::filesystem::path screenshot;
    int camera = 0;  // 0 = o que estiver salvo
    int mode = -1;
    int trigger = -1;
    bool tour = false;
    bool panel = true;
    int tab = -1;
    bool save = true;
    std::filesystem::path map;  // vazio = assets/maps/sala.map
};

Options parse_args(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool has_next = i + 1 < argc;
        if (a == "--renderer" && has_next) {
            const std::string r = argv[++i];
            o.renderer = r == "gpu" ? RendererChoice::Gpu : r == "opengl" ? RendererChoice::OpenGL : RendererChoice::Auto;
        } else if (a == "--no-audio") o.audio = false;
        else if (a == "--frames" && has_next) o.frames = std::atoi(argv[++i]);
        else if (a == "--dt" && has_next) o.fixed_dt = std::strtof(argv[++i], nullptr);
        else if (a == "--screenshot" && has_next) o.screenshot = argv[++i];
        else if (a == "--camera" && has_next) o.camera = std::atoi(argv[++i]) == 3 ? 3 : 1;
        else if (a == "--mode" && has_next) {
            const std::string m = argv[++i];
            o.mode = m == "continuo" ? 1 : m == "corte" ? 2 : m == "queda" ? 3 : 0;
        } else if (a == "--trigger" && has_next) {
            o.trigger = std::string(argv[++i]) == "tecla" ? 1 : 0;
        } else if (a == "--tour") o.tour = true;
        else if (a == "--no-panel") o.panel = false;
        else if (a == "--tab" && has_next) {
            const std::string t = argv[++i];
            o.tab = t == "giro" ? 1 : t == "notas" ? 2 : t == "controles" ? 3 : 0;
        }
        else if (a == "--no-save") o.save = false;
        else if (a == "--map" && has_next) o.map = argv[++i];
    }
    // Testes automaticos nao mexem nos ajustes e notas de quem joga.
    if (o.frames > 0) o.save = false;
    return o;
}

std::string read_file(const std::filesystem::path& path) {
    std::ifstream f(path);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

#ifdef __EMSCRIPTEN__
// No navegador, Esc solta o mouse sem passar pelo jogo: perguntamos ao navegador.
bool browser_pointer_locked() { return EM_ASM_INT({ return document.pointerLockElement ? 1 : 0; }) != 0; }
#endif

// Cria a janela para o backend e inicia o backend. Se falhar, desfaz tudo.
SDL_Window* open_with_backend(RenderBackend& backend, const std::filesystem::path& shader_dir) {
    backend.before_window_created();
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | backend.window_flags();
#ifdef __EMSCRIPTEN__
    flags |= SDL_WINDOW_FILL_DOCUMENT;  // o canvas ocupa a pagina e acompanha o tamanho dela
#endif
    SDL_Window* window = SDL_CreateWindow("Relatividade", 1280, 720, flags);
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

struct App {
    Options opt;
    std::unique_ptr<RenderBackend> backend;
    SDL_Window* window = nullptr;

    game::Room room;
    std::unique_ptr<game::Player> player;
    game::CameraRig rig;
    game::GravityDirector director;
    game::Tour tour;
    game::Ratings ratings;
    Audio audio;
    Scripts scripts;
    Ui ui;

    game::RatingRequest asked{game::SurfaceId::Floor, game::SurfaceId::Floor};  // giro da pergunta aberta
    MeshHandle room_colored = kNoMesh, room_plain = kNoMesh, cube = kNoMesh, colmeia = kNoMesh;
    glm::mat4 colmeia_transform{1.0f};
    std::optional<game::Box> colmeia_bounds;  // colisao da casa-colmeia
    glm::vec3 look_forward{0.0f, 0.0f, -1.0f};  // para onde a camera olhou no ultimo quadro (tecla G)
    bool key_switch = false;                     // G apertado, esperando o proximo quadro

    std::filesystem::path map_path;                 // o .map em uso
    std::filesystem::file_time_type map_time{};     // ultima mudanca vista do arquivo
    float map_check_timer = 0.0f;
    std::filesystem::path data_dir;  // ajustes e notas
    std::string saved_settings;
    Uint64 last_ticks = 0;
    float accumulator = 0.0f;
    float clock = 0.0f;
    float save_timer = 0.0f;
    float capture_grace = 0.0f;  // tempo para o navegador prender o mouse
    double fps_timer = 0.0;
    int fps_frames = 0;
    int frame = 0;
    bool failed = false;

    HudState& hud() { return ui.state(); }

    bool init(int argc, char** argv);
    bool handle(const SDL_Event& ev);  // false = sair
    bool iterate();                    // false = sair
    void shutdown();

    bool load_world(bool first);  // le e monta o mapa; no inicio, cai para o gerador se falhar
    void watch_map(float dt);
    void on_switch(const game::GravitySwitch& sw);
    void set_tour(bool on);
    void refresh_notes();
    void rate(int score);
    void save_settings_if_changed(float dt);
    game::PlayerInput keyboard_input() const;
};

bool App::init(int argc, char** argv) {
    opt = parse_args(argc, argv);
    const char* base_path = SDL_GetBasePath();
    const std::filesystem::path base = base_path ? base_path : "./";
    const std::filesystem::path assets = base / "assets";
    const std::filesystem::path shaders = base / "shaders";

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init falhou: %s", SDL_GetError());
        return false;
    }

    // --- Grafico: SDL_GPU primeiro, OpenGL 3.3 como reserva ----------------------
#ifndef __EMSCRIPTEN__
    if (opt.renderer != RendererChoice::OpenGL) {
        backend = make_sdl_gpu_backend();
        window = open_with_backend(*backend, shaders);
        if (!window && opt.renderer == RendererChoice::Auto) SDL_Log("SDL_GPU nao abriu; usando o fallback OpenGL 3.3");
    }
#endif
    if (!window && opt.renderer != RendererChoice::Gpu) {
        backend = make_gl_backend();
        window = open_with_backend(*backend, shaders);
    }
    if (!window) {
        SDL_Log("Nenhum backend grafico abriu.");
        return false;
    }
    SDL_Log("Graficos: %s", backend->description().c_str());

    // --- Mundo --------------------------------------------------------------------
    map_path = opt.map.empty() ? assets / "maps" / "sala.map" : opt.map;
    std::string error;
    if (auto model = load_gltf(assets / "models" / "casa-colmeia.gltf", &error)) {
        // Mesmo lugar do prototipo: no chao, perto do canto sudeste, com colisao.
        colmeia_transform = game::placement(*model, game::SurfaceId::Floor, 6.2f, 7.2f, 5.2f, 0.3f, false);
        colmeia = backend->upload_mesh(*model);
        colmeia_bounds = game::transformed_bounds(*model, colmeia_transform);
    } else {
        SDL_Log("Modelo: %s", error.c_str());
    }
    cube = backend->upload_mesh(game::unit_cube());
    load_world(true);
    rig.reset(*player);

    // --- Audio espacial: um sino perto da casa-colmeia ---------------------------
    if (opt.audio && audio.init({})) audio.add_chime_emitter({6.2f, 1.5f, 4.0f}, 660.0f, 1.6f, 0.5f);
    SDL_Log("Audio: %s", audio.backend_name().c_str());

    // --- Scripts Luau ---------------------------------------------------------------
    if (scripts.init()) {
        std::string script_error;
        if (!scripts.run_file(assets / "scripts" / "main.luau", &script_error)) SDL_Log("Script: %s", script_error.c_str());
    }

    // --- Interface ----------------------------------------------------------------
    if (!ui.init(window, backend->ui_render_interface(), assets)) return false;
    HudState& s = hud();
    if (opt.save) {
        if (char* pref = SDL_GetPrefPath("Raillen", "Relatividade")) {
            data_dir = pref;
            SDL_free(pref);
            s.view = game::settings_from_text(read_file(data_dir / "ajustes.txt"));
            ratings.load(data_dir / "notas-tontura.tsv");
        }
    }
    if (opt.camera) s.view.person = opt.camera;
    if (opt.mode >= 0) s.view.mode = opt.mode;
    if (opt.trigger >= 0) s.view.trigger = opt.trigger;
    saved_settings = game::settings_to_text(s.view);
    s.panel_open = opt.panel;
    if (opt.tab >= 0) s.tab = opt.tab;
    s.driver = backend->description();
    s.audio = audio.backend_name();
    const game::Surface& g = game::surface(player->surface_id());
    s.gravity = g.name;
    s.gravity_color = g.hex;
    s.message = scripts.gravity_changed(g.name, g.up).value_or("");
    refresh_notes();
    if (opt.tour) set_tour(true);
    ui.mark_dirty();

    last_ticks = SDL_GetTicksNS();
    return true;
}

bool App::load_world(bool first) {
    std::string error;
    std::optional<game::Room> next;
    if (auto m = map::load_map(map_path, &error)) next = game::compile_room(*m, &error);
    std::error_code ec;
    map_time = std::filesystem::last_write_time(map_path, ec);
    if (!next) {
        SDL_Log("Mapa: %s", error.c_str());
        if (!first) return false;  // ao recarregar, fica com o mapa que ja estava
        SDL_Log("Mapa: usando a sala do gerador (build_room_map)");
        next = game::build_room();
    }
    // Guarda onde o jogador estava, para continuar dali.
    std::optional<game::SpawnPoint> here;
    float pitch = 0.0f;
    if (player) {
        here = game::SpawnPoint{player->feet(), player->surface_id(), player->yaw, player->frame()};
        pitch = player->pitch;
    }
    const game::StairMode mode = player ? player->stair_mode : game::StairMode::Instant;
    player.reset();  // a fisica aponta para o Room antigo
    room = std::move(*next);
    if (colmeia_bounds) room.add_blocker(*colmeia_bounds);
    if (room_colored != kNoMesh) backend->release_mesh(room_colored);
    if (room_plain != kNoMesh) backend->release_mesh(room_plain);
    room_colored = backend->upload_mesh(game::room_mesh(room, true));
    room_plain = backend->upload_mesh(game::room_mesh(room, false));
    player = std::make_unique<game::Player>(room);
    player->stair_mode = mode;
    if (here) {
        player->respawn(*here);
        player->pitch = pitch;
    }
    SDL_Log("Mapa: %s (%zu brushes, %zu escadas, %zu volumes, %d pedacos de colisao)",
            map_path.filename().string().c_str(), room.solids.size(), room.stairs.size(), room.volumes.size(),
            room.chunk_count);
    return true;
}

// No desktop, relê o .map quando o arquivo muda (o gerador ou um editor gravou).
void App::watch_map(float dt) {
#ifndef __EMSCRIPTEN__
    map_check_timer -= dt;
    if (map_check_timer > 0.0f) return;
    map_check_timer = 0.5f;
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(map_path, ec);
    if (ec || t == map_time) return;
    map_time = t;
    if (load_world(false)) {
        hud().message = "Mapa recarregado.";
        ui.mark_dirty();
    }
#else
    (void)dt;
#endif
}

void App::set_tour(bool on) {
    hud().tour = on;
    tour.reset();
    if (on) {
        player->respawn();
        rig.reset(*player);
        director.reset();
        on_switch({player->surface_id(), player->surface_id(), player->center(), player->center()});
    }
    ui.mark_dirty();
}

void App::on_switch(const game::GravitySwitch& sw) {
    if (sw.from != sw.to) rig.on_gravity_switch(sw, hud().view);
    const game::Surface& g = game::surface(sw.to);
    hud().gravity = g.name;
    hud().gravity_color = g.hex;
    hud().message = scripts.gravity_changed(g.name, g.up).value_or("");
    ui.mark_dirty();
}

void App::refresh_notes() {
    HudState& s = hud();
    s.notes.clear();
    for (const auto& r : ratings.summary()) {
        char mean[16];
        std::snprintf(mean, sizeof(mean), "%.1f", static_cast<double>(r.mean));
        std::string m = mean;
        for (char& c : m)
            if (c == '.') c = ',';
        s.notes.push_back({r.label, m, std::to_string(static_cast<int>(r.mean / 5.0f * 100.0f)) + "%", r.count});
    }
    s.note_count = static_cast<int>(ratings.items().size());
}

void App::rate(int score) {
    HudState& s = hud();
    if (!s.rating_open || score < 1 || score > 5) return;
    ratings.add(game::Ratings::from_settings(score, s.view, s.tour, asked.from, asked.to));
    if (!data_dir.empty()) ratings.save(data_dir / "notas-tontura.tsv");
    s.rating_open = false;
    refresh_notes();
    ui.mark_dirty();
}

void App::save_settings_if_changed(float dt) {
    save_timer += dt;
    if (save_timer < 1.0f) return;
    save_timer = 0.0f;
    const std::string now = game::settings_to_text(hud().view);
    if (now == saved_settings) return;
    saved_settings = now;
    if (!data_dir.empty()) std::ofstream(data_dir / "ajustes.txt") << now;
}

game::PlayerInput App::keyboard_input() const {
    game::PlayerInput in;
    const bool* k = SDL_GetKeyboardState(nullptr);
    if (k[SDL_SCANCODE_W] || k[SDL_SCANCODE_UP]) in.z += 1.0f;
    if (k[SDL_SCANCODE_S] || k[SDL_SCANCODE_DOWN]) in.z -= 1.0f;
    if (k[SDL_SCANCODE_D] || k[SDL_SCANCODE_RIGHT]) in.x += 1.0f;
    if (k[SDL_SCANCODE_A] || k[SDL_SCANCODE_LEFT]) in.x -= 1.0f;
    in.run = k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT];
    in.jump = k[SDL_SCANCODE_SPACE];
    return in;
}

bool App::handle(const SDL_Event& ev) {
    HudState& s = hud();
    if (ev.type == SDL_EVENT_QUIT) return false;

    // Com o mouse preso, tudo vai para o jogo; solto, a interface ve primeiro.
    if (!s.captured) {
        SDL_Event copy = ev;
        if (ui.handle_event(copy)) return true;
    } else if (ev.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
        SDL_Event copy = ev;
        ui.handle_event(copy);
    }

    switch (ev.type) {
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (!s.captured && SDL_SetWindowRelativeMouseMode(window, true)) {
                s.captured = true;
                capture_grace = 1.0f;
                ui.mark_dirty();
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
            if (s.captured) {
                const float k = 0.0022f * s.view.sensitivity;
                player->yaw -= ev.motion.xrel * k;
                player->pitch -= ev.motion.yrel * k * (s.view.invert_y ? -1.0f : 1.0f);
                player->pitch = glm::clamp(player->pitch, -1.45f, 1.45f);
            }
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            SDL_SetWindowRelativeMouseMode(window, false);
            s.captured = false;
            ui.mark_dirty();
            break;
        case SDL_EVENT_KEY_DOWN:
            if (ev.key.repeat) break;
            switch (ev.key.key) {
                case SDLK_ESCAPE:
                    if (s.captured) {
                        SDL_SetWindowRelativeMouseMode(window, false);
                        s.captured = false;
                        ui.mark_dirty();
                    } else {
#ifndef __EMSCRIPTEN__
                        return false;
#endif
                    }
                    break;
                case SDLK_V: s.view.person = s.view.person == 1 ? 3 : 1; ui.mark_dirty(); break;
                case SDLK_P: set_tour(!s.tour); break;
                case SDLK_G: key_switch = true; break;
                case SDLK_R:
                    player->respawn();
                    rig.reset(*player);
                    director.reset();
                    set_tour(false);
                    on_switch({player->surface_id(), player->surface_id(), player->center(), player->center()});
                    break;
                case SDLK_H: s.panel_open = !s.panel_open; ui.mark_dirty(); break;
                case SDLK_1: case SDLK_2: case SDLK_3: case SDLK_4: case SDLK_5:
                    rate(static_cast<int>(ev.key.key - SDLK_0));
                    break;
                default: break;
            }
            break;
        default: break;
    }
    return true;
}

bool App::iterate() {
    HudState& s = hud();
    const Uint64 now = SDL_GetTicksNS();
    float dt = opt.fixed_dt > 0.0f ? opt.fixed_dt : static_cast<float>(now - last_ticks) / 1e9f;
    last_ticks = now;
    dt = std::min(dt, 0.1f);
    clock += dt;

#ifdef __EMSCRIPTEN__
    capture_grace -= dt;
    if (s.captured && capture_grace <= 0.0f && !browser_pointer_locked()) {
        SDL_SetWindowRelativeMouseMode(window, false);
        s.captured = false;
        ui.mark_dirty();
    }
#endif

    watch_map(dt);

    // Pedidos da interface.
    if (s.request_rate) {
        rate(s.request_rate);
        s.request_rate = 0;
    }
    if (s.request_toggle_tour) {
        s.request_toggle_tour = false;
        set_tour(!s.tour);
    }
    if (s.request_respawn) {
        s.request_respawn = false;
        player->respawn();
        rig.reset(*player);
        director.reset();
        set_tour(false);
        on_switch({player->surface_id(), player->surface_id(), player->center(), player->center()});
    }
    if (s.request_copy_notes) {
        s.request_copy_notes = false;
        const std::string text = ratings.items().empty() ? "sem notas" : ratings.to_text();
        s.notes_status = SDL_SetClipboardText(text.c_str()) ? "Notas copiadas. Cole na conversa para eu analisar."
                                                             : "Não consegui copiar as notas.";
        ui.mark_dirty();
    }
    if (s.request_clear_notes) {
        s.request_clear_notes = false;
        ratings.clear();
        if (!data_dir.empty()) ratings.save(data_dir / "notas-tontura.tsv");
        refresh_notes();
        ui.mark_dirty();
    }

    // --- Fisica em passos fixos de 1/120 s ------------------------------------------
    // Tecla G: troca para o outro lado da escada ou para a superficie que voce olha.
    if (key_switch) {
        key_switch = false;
        director.request_key(*player, look_forward, s.view);
    }

    accumulator += dt;
    const bool first_person = s.view.person == 1;
    player->stair_mode = game::GravityDirector::stair_mode(s.view, s.tour);
    while (accumulator >= game::kPhysicsStep) {
        const game::PlayerInput in = s.tour ? tour.input(*player, game::kPhysicsStep, first_person) : keyboard_input();
        if (auto sw = player->step(game::kPhysicsStep, in)) on_switch(*sw);
        if (auto to = player->take_stair_crossing()) director.request_stair(*to, s.view);
        if (auto sw = director.update(game::kPhysicsStep, *player, s.view)) on_switch(*sw);
        if (auto impact = player->take_landing()) {
            rig.on_landing(*impact);
            audio.play_landing(*impact);
        }
        accumulator -= game::kPhysicsStep;
    }
    if (auto cue = director.take_cue_started()) audio.play_switch_cue(*cue);

    // Aviso da troca (borda na cor da nova gravidade) e a dica da tecla G na escada.
    const float cue = director.cue_progress();
    if (std::abs(cue - s.cue) > 0.004f) {
        s.cue = cue;
        s.cue_color = game::surface(director.target()).hex;
        ui.mark_dirty("cue");
        ui.mark_dirty("cue_color");
    }
    const bool hint = s.view.trigger_mode() == game::Trigger::Key && !s.tour && !director.pending() &&
                      player->stair_other_side().has_value();
    if (hint != s.switch_hint) {
        s.switch_hint = hint;
        ui.mark_dirty("switch_hint");
    }

    // --- Camera ----------------------------------------------------------------------
    const game::ViewResult view = rig.update(dt, clock, *player, room, s.view);
    look_forward = view.forward;
    if (auto req = rig.take_rating_request()) {
        asked = *req;
        s.rating_open = true;
        s.rating_timer = 9.0f;
        s.rating_route = std::string("do ") + game::surface(req->from).name + " para " + game::surface(req->to).name;
        ui.mark_dirty();
    }
    if (s.rating_open && (s.rating_timer -= dt) <= 0.0f) {
        s.rating_open = false;
        ui.mark_dirty();
    }
    if (std::abs(s.vignette - view.vignette) > 0.004f || std::abs(s.fade - view.fade) > 0.004f) {
        s.vignette = view.vignette;
        s.fade = view.fade;
        ui.mark_dirty("vignette");
        ui.mark_dirty("fade");
    }

    SceneFrame scene;
    scene.camera.eye = view.eye;
    scene.camera.target = view.eye + view.forward;
    scene.camera.up = view.up;
    scene.camera.fov_y_degrees = view.fov;
    scene.camera.near_plane = 0.05f;
    scene.camera.far_plane = 600.0f;
    scene.items.push_back({s.view.color_by_gravity ? room_colored : room_plain, glm::mat4(1.0f), glm::vec4(1.0f)});
    if (colmeia != kNoMesh) scene.items.push_back({colmeia, colmeia_transform, glm::vec4(1.0f)});
    if (view.show_hero)
        for (const game::HeroPart& part : game::hero_parts(view.limb_swing))
            scene.items.push_back({cube, view.hero * part.transform, part.color});

    // O ouvinte e a camera: mesmo lugar, mesmo olhar, mesmo "cima".
    audio.set_listener(view.eye, view.forward, view.up);
    save_settings_if_changed(dt);

    fps_timer += dt;
    ++fps_frames;
    if (fps_timer >= 0.5) {
        s.fps = static_cast<int>(fps_frames / fps_timer);
        fps_timer = 0.0;
        fps_frames = 0;
        ui.mark_dirty("fps");
    }

    // --- Quadro -------------------------------------------------------------------
    const bool last_frame = opt.frames > 0 && frame + 1 >= opt.frames;
    ++frame;
    if (!backend->begin_frame()) return !last_frame;
    backend->draw_scene(scene);
    backend->begin_ui();
    ui.render();
    backend->end_ui();
    const std::filesystem::path shot = last_frame ? opt.screenshot : std::filesystem::path();
    if (!backend->end_frame(shot)) failed = true;
    else if (!shot.empty()) SDL_Log("Print salvo em %s", shot.string().c_str());
    if (last_frame) {
        SDL_Log("Fim: gravidade %s, pes (%.2f, %.2f, %.2f), passeio no ponto %d", hud().gravity.c_str(),
                static_cast<double>(player->feet().x), static_cast<double>(player->feet().y),
                static_cast<double>(player->feet().z), tour.waypoint());
    }
    return !last_frame;
}

void App::shutdown() {
    if (!data_dir.empty()) {
        std::ofstream(data_dir / "ajustes.txt") << game::settings_to_text(hud().view);
    }
    ui.shutdown();
    scripts.shutdown();
    audio.shutdown();
    player.reset();
    if (backend) backend->shutdown();
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
}

}  // namespace

SDL_AppResult SDL_AppInit(void** appstate, int argc, char** argv) {
    auto* app = new App();
    *appstate = app;
    return app->init(argc, argv) ? SDL_APP_CONTINUE : SDL_APP_FAILURE;
}

SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event) {
    return static_cast<App*>(appstate)->handle(*event) ? SDL_APP_CONTINUE : SDL_APP_SUCCESS;
}

SDL_AppResult SDL_AppIterate(void* appstate) {
    App* app = static_cast<App*>(appstate);
    if (app->iterate()) return app->failed ? SDL_APP_FAILURE : SDL_APP_CONTINUE;
    return app->failed ? SDL_APP_FAILURE : SDL_APP_SUCCESS;
}

void SDL_AppQuit(void* appstate, SDL_AppResult) {
    App* app = static_cast<App*>(appstate);
    if (!app) return;
    app->shutdown();
    delete app;
}
