// Modo Queda (Prey 2006) e troca de gravidade pela tecla G, sem janela.
#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>

#include "game/director.h"
#include "game/player.h"
#include "game/ratings.h"
#include "game/tour.h"
#include "game/view.h"
#include "game/world.h"

using namespace rel::game;

namespace {
bool near(const glm::vec3& a, const glm::vec3& b, float eps = 1e-3f) { return glm::length(a - b) < eps; }

glm::vec3 look_dir(const Player& p) {
    return p.frame() * glm::angleAxis(p.yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(p.pitch, glm::vec3(1, 0, 0)) *
           glm::vec3(0, 0, -1);
}

// Personagem parado no meio do chao, olhando para -X (parede oeste fica a 12 m).
struct Fall {
    Room room = build_room();
    Player player{room};
    CameraRig rig;
    ViewSettings settings;
    Fall() {
        SpawnPoint sp;
        sp.feet = {0, 0, 0};
        player.respawn(sp);
        for (int i = 0; i < 30; ++i) player.step(kPhysicsStep, {});
        settings.mode = static_cast<int>(TurnMode::Fall);
        settings.horizon = 0.0f;
        rig.reset(player);
    }
    // Avanca fisica e camera juntas; devolve o ultimo quadro da camera.
    ViewResult run(float seconds, std::optional<float>* landing = nullptr) {
        ViewResult r;
        for (float t = 0.0f; t < seconds; t += kPhysicsStep) {
            player.step(kPhysicsStep, {});
            if (auto l = player.take_landing()) {
                rig.on_landing(*l);
                if (landing) *landing = l;
            }
            r = rig.update(kPhysicsStep, t, player, room, settings);
        }
        return r;
    }
};
}  // namespace

TEST_CASE("curva Prey: sin de 0 a 60 a 90 graus, 87% na metade do tempo") {
    CHECK(apply_ease(Ease::Prey, 0.0f) == doctest::Approx(0.0f));
    CHECK(apply_ease(Ease::Prey, 0.5f) == doctest::Approx(0.866f).epsilon(0.01));
    CHECK(apply_ease(Ease::Prey, 1.0f) == doctest::Approx(1.0f));
    CHECK(apply_ease(Ease::Prey, 0.25f) > apply_ease(Ease::InOut, 0.25f));  // comeca mais rapido
}

TEST_CASE("Queda sem 'comecar sem peso': a gravidade vai do vetor velho ao novo em linha reta") {
    Fall f;
    FallSettings fs;
    fs.gravity_time = 1.0f;
    fs.zero_velocity = false;
    f.player.fall_switch(SurfaceId::West, fs);
    CHECK(f.player.gravity_changing());
    CHECK(near(f.player.gravity(), {0, -kGravity, 0}));
    for (int i = 0; i < 60; ++i) f.player.step(kPhysicsStep, {});  // 0,5 s
    const glm::vec3 g = f.player.gravity();
    // No meio de um giro de 90 graus: na diagonal e com ~71% da forca.
    CHECK(glm::length(g) == doctest::Approx(kGravity * 0.7071f).epsilon(0.03));
    CHECK(g.x < 0.0f);
    CHECK(g.y < 0.0f);
    for (int i = 0; i < 70; ++i) f.player.step(kPhysicsStep, {});
    CHECK_FALSE(f.player.gravity_changing());
    CHECK(near(f.player.gravity(), {-kGravity, 0, 0}));
}

TEST_CASE("Queda comecando sem peso: a gravidade parte de zero e aponta so para o lado novo") {
    Fall f;
    f.player.fall_switch(SurfaceId::West, {});
    CHECK(glm::length(f.player.gravity()) < 1e-4f);
    for (int i = 0; i < 60; ++i) f.player.step(kPhysicsStep, {});
    CHECK(near(f.player.gravity(), {-kGravity * 0.5f, 0, 0}, 0.3f));
}

TEST_CASE("Queda: pivo no olho, o corpo gira na hora e o olho nao sai do lugar") {
    Fall f;
    const glm::vec3 eye = f.player.eye();
    const GravitySwitch sw = f.player.fall_switch(SurfaceId::West, {});
    CHECK(sw.fall);
    CHECK(near(f.player.eye(), eye, 1e-4f));
    CHECK(near(f.player.frame() * glm::vec3(0, 1, 0), {1, 0, 0}));
    CHECK(f.player.surface_id() == SurfaceId::West);
}

TEST_CASE("Queda: guardar o olhar mantem a direcao exata para onde voce olhava") {
    Fall f;
    f.player.yaw = 0.7f;
    f.player.pitch = 0.2f;
    const glm::vec3 before = look_dir(f.player);
    FallSettings fs;
    fs.keep_look = true;
    f.player.fall_switch(SurfaceId::North, fs);
    CHECK(near(look_dir(f.player), before, 1e-3f));

    Fall g;
    g.player.yaw = 0.7f;
    g.player.pitch = 0.2f;
    fs.keep_look = false;
    g.player.fall_switch(SurfaceId::North, fs);
    CHECK_FALSE(near(look_dir(g.player), before, 0.1f));  // sem guardar, o olhar gira junto
}

TEST_CASE("Queda: cai ate a parede oeste, pousa e avisa o impacto uma vez") {
    Fall f;
    f.player.fall_switch(SurfaceId::West, {});
    std::optional<float> landing;
    // Antes de pousar, o personagem flutua: em 0,3 s anda bem menos que numa queda com gravidade cheia.
    f.run(0.3f, &landing);
    CHECK(f.player.eye().x > -1.0f);
    f.run(3.0f, &landing);
    REQUIRE(landing.has_value());
    CHECK(*landing > 5.0f);
    CHECK(f.player.grounded());
    CHECK(f.player.feet().x == doctest::Approx(-12.0f).epsilon(0.01));
    CHECK_FALSE(f.player.take_landing().has_value());
}

TEST_CASE("Queda: do chao para o teto") {
    SUBCASE("comecando sem peso: sobe direto, sem voltar para o chao") {
        Fall f;
        const float y0 = f.player.center().y;
        f.player.fall_switch(SurfaceId::Ceiling, {});
        float lowest = 1e9f;
        for (int i = 0; i < 240; ++i) {
            f.player.step(kPhysicsStep, {});
            lowest = std::min(lowest, f.player.eye().y);
        }
        CHECK(lowest > 1.55f);
        CHECK(f.player.center().y > y0);
        f.run(4.0f);
        CHECK(f.player.grounded());
        CHECK(f.player.surface_id() == SurfaceId::Ceiling);
        CHECK(f.player.feet().y == doctest::Approx(24.0f).epsilon(0.01));
        CHECK(f.player.respawn_count() == 0);
    }
    SUBCASE("sem comecar sem peso: passa por gravidade zero no meio e chega ao teto") {
        Fall f;
        FallSettings fs;
        fs.zero_velocity = false;
        f.player.fall_switch(SurfaceId::Ceiling, fs);
        for (int i = 0; i < 60; ++i) f.player.step(kPhysicsStep, {});
        CHECK(glm::length(f.player.gravity()) < 0.5f);
        f.run(5.0f);
        CHECK(f.player.grounded());
        CHECK(f.player.feet().y == doctest::Approx(24.0f).epsilon(0.01));
        CHECK(f.player.respawn_count() == 0);
    }
}

TEST_CASE("Queda na camera: olhar continuo, espera o atraso, gira no tempo e pede a nota so depois do pouso") {
    Fall f;
    f.settings.fall_delay = 0.1f;
    f.settings.fall_duration = 0.77f;
    f.player.yaw = 0.3f;
    const ViewResult before = f.run(0.05f);
    f.rig.on_gravity_switch(f.player.fall_switch(SurfaceId::West, f.settings.fall_settings()), f.settings);
    const ViewResult first = f.rig.update(1e-4f, 0.0f, f.player, f.room, f.settings);
    CHECK(near(first.forward, before.forward, 2e-3f));  // a tela nao pula
    CHECK(near(first.up, before.up, 2e-3f));
    CHECK(near(first.eye, before.eye, 2e-3f));          // pivo no olho
    const ViewResult waiting = f.run(0.08f);
    CHECK(near(waiting.up, before.up, 0.02f));           // ainda no atraso
    CHECK(near(waiting.forward, before.forward, 0.02f)); // guardando o olhar
    const ViewResult mid = f.run(0.4f);
    CHECK(f.rig.turning());
    CHECK(glm::dot(mid.up, glm::vec3(1, 0, 0)) > 0.3f);
    CHECK(near(mid.forward, before.forward, 0.02f));     // gira so em volta do olhar
    CHECK_FALSE(f.rig.take_rating_request().has_value()); // ainda no ar
    f.run(0.5f);
    CHECK_FALSE(f.rig.turning());
    f.run(3.0f);
    CHECK(f.player.grounded());
    const auto req = f.rig.take_rating_request();
    REQUIRE(req.has_value());
    CHECK(req->to == SurfaceId::West);
}

TEST_CASE("Queda na terceira pessoa: a camera nao pula na hora da troca") {
    Fall f;
    f.settings.person = 3;
    const ViewResult before = f.run(0.05f);
    f.rig.on_gravity_switch(f.player.fall_switch(SurfaceId::Ceiling, f.settings.fall_settings()), f.settings);
    const ViewResult first = f.rig.update(1e-4f, 0.0f, f.player, f.room, f.settings);
    CHECK(near(first.eye, before.eye, 0.02f));
    CHECK(near(first.forward, before.forward, 2e-3f));
    f.run(4.0f);
    CHECK(near(f.rig.camera_frame() * glm::vec3(0, 1, 0), {0, -1, 0}, 1e-3f));
}

TEST_CASE("tecla G: escolhe a superficie que voce olha ou o outro lado da escada") {
    CHECK(surface_in_view(SurfaceId::Floor, {-1, 0, 0}) == SurfaceId::West);
    CHECK(surface_in_view(SurfaceId::Floor, {0, 0, -1}) == SurfaceId::North);
    CHECK(surface_in_view(SurfaceId::Floor, {0, 1, 0}) == SurfaceId::Ceiling);
    CHECK_FALSE(surface_in_view(SurfaceId::Floor, {0, -1, 0}).has_value());  // olhando o proprio chao
    CHECK_FALSE(surface_in_view(SurfaceId::Floor, {1, 0, 0}).has_value());   // leste: nao e superficie

    const Room room = build_room();
    Player player(room);
    SpawnPoint sp;
    sp.feet = {-6.0f, 6.0f, 3.5f};  // meio da escada chao -> oeste
    player.respawn(sp);
    REQUIRE(player.stair_other_side().has_value());
    CHECK(*player.stair_other_side() == SurfaceId::West);
    GravityDirector d;
    ViewSettings s;  // modo Giro: troca na hora, sem aviso
    CHECK(d.request_key(player, {0, 1, 0}, s));  // olhando o teto, mas na escada vale a escada
    const auto sw = d.update(kPhysicsStep, player, s);
    REQUIRE(sw.has_value());
    CHECK_FALSE(sw->fall);
    CHECK(sw->to == SurfaceId::West);
}

TEST_CASE("tecla G no modo Queda: aviso antes, depois a troca com queda") {
    Fall f;
    f.settings.fall_cue = 0.4f;
    GravityDirector d;
    REQUIRE(d.request_key(f.player, {-1, 0, 0}, f.settings));
    CHECK(d.take_cue_started() == doctest::Approx(0.4f));
    CHECK_FALSE(d.request_key(f.player, {0, 1, 0}, f.settings));  // uma troca por vez
    std::optional<GravitySwitch> sw;
    int steps = 0;
    for (; steps < 120 && !sw; ++steps) {
        if (steps == 24) CHECK(d.cue_progress() == doctest::Approx(0.5f).epsilon(0.05));
        sw = d.update(kPhysicsStep, f.player, f.settings);
    }
    REQUIRE(sw.has_value());
    CHECK(sw->fall);
    CHECK(sw->to == SurfaceId::West);
    CHECK(steps == doctest::Approx(48).epsilon(0.05));
    CHECK(d.cue_progress() == 0.0f);
}

TEST_CASE("escada so pela tecla: no meio dela nada troca sozinho") {
    const Room room = build_room();
    Player player(room);
    player.stair_mode = StairMode::Off;
    SpawnPoint sp;
    sp.feet = {-6.0f, 6.4f, 3.5f};
    player.respawn(sp);
    for (int i = 0; i < 240; ++i) CHECK_FALSE(player.step(kPhysicsStep, {0, 1, false, false}).has_value());
    CHECK(player.surface_id() == SurfaceId::Floor);
    CHECK_FALSE(player.take_stair_crossing().has_value());
}

TEST_CASE("passeio automatico no modo Queda: avisa, cai e passa pelas quatro escadas") {
    const Room room = build_room();
    Player player(room);
    Tour tour;
    GravityDirector director;
    ViewSettings s;
    s.mode = static_cast<int>(TurnMode::Fall);
    player.stair_mode = GravityDirector::stair_mode(s, true);
    CHECK(player.stair_mode == StairMode::Report);
    std::set<SurfaceId> visited{player.surface_id()};
    int switches = 0, landings = 0;
    const int max_steps = static_cast<int>(180.0f / kPhysicsStep);
    int step = 0;
    for (; step < max_steps && tour.laps() == 0; ++step) {
        const PlayerInput in = tour.input(player, kPhysicsStep, true);
        CHECK_FALSE(player.step(kPhysicsStep, in).has_value());  // a escada so avisa
        if (auto to = player.take_stair_crossing()) director.request_stair(*to, s);
        if (auto sw = director.update(kPhysicsStep, player, s)) {
            CHECK(sw->fall);
            ++switches;
            visited.insert(sw->to);
        }
        if (player.take_landing()) ++landings;
    }
    INFO("passos: " << step << ", trocas: " << switches << ", pousos: " << landings << ", ponto: " << tour.waypoint());
    CHECK(tour.laps() == 1);
    CHECK(visited.size() == 4);
    CHECK(switches >= 4);
    CHECK(landings >= 4);
    CHECK(player.surface_id() == SurfaceId::Floor);
    CHECK(player.respawn_count() == 0);
}

TEST_CASE("ajustes e notas guardam o modo Queda e os parametros") {
    ViewSettings a;
    a.mode = 3;
    a.trigger = 1;
    a.fall_gravity = 0.6f;
    a.fall_delay = 0.05f;
    a.fall_duration = 0.5f;
    a.fall_ease = 1;
    a.fall_pivot_eye = false;
    a.fall_keep_look = false;
    a.fall_zero_velocity = false;
    a.fall_cue = 0.0f;
    const ViewSettings b = settings_from_text(settings_to_text(a));
    CHECK(b.mode == 3);
    CHECK(b.trigger == 1);
    CHECK(b.fall_gravity == doctest::Approx(0.6f));
    CHECK(b.fall_delay == doctest::Approx(0.05f));
    CHECK(b.fall_duration == doctest::Approx(0.5f));
    CHECK(b.fall_ease == 1);
    CHECK_FALSE(b.fall_pivot_eye);
    CHECK_FALSE(b.fall_keep_look);
    CHECK_FALSE(b.fall_zero_velocity);
    CHECK(b.fall_cue == doctest::Approx(0.0f));

    Ratings r;
    r.add(Ratings::from_settings(2, ViewSettings{}, false, SurfaceId::Floor, SurfaceId::West));
    r.add(Ratings::from_settings(1, a, false, SurfaceId::West, SurfaceId::Ceiling));
    const std::string text = r.to_text();
    CHECK(text.find("\tGiro\t") != std::string::npos);
    CHECK(text.find("troca automática") != std::string::npos);
    CHECK(text.find("\tQueda\t") != std::string::npos);
    CHECK(text.find("gravidade muda em 0.60s") != std::string::npos);
    CHECK(text.find("câmera gira em 0.50s") != std::string::npos);
    CHECK(text.find("pivô no centro do corpo") != std::string::npos);
    CHECK(text.find("começa sem peso não") != std::string::npos);
    CHECK(text.find("troca pela tecla G") != std::string::npos);
    bool has_queda = false;
    for (const auto& row : r.summary()) has_queda |= row.label == "1ª · Queda";
    CHECK(has_queda);

    // Grava e le de volta; um arquivo antigo (13 colunas) continua abrindo.
    const auto path = std::filesystem::temp_directory_path() / "relatividade-notas-teste.tsv";
    REQUIRE(r.save(path));
    std::ofstream(path, std::ios::app) << "19/12/2026 23:41:33\t2\t1\t0\t0.6\t0\t0.1\t0.5\t75\t0\t0\tChão\tParede oeste\n";
    Ratings back;
    REQUIRE(back.load(path));
    REQUIRE(back.items().size() == 3);
    CHECK(back.items()[1].mode == 3);
    CHECK(back.items()[1].trigger == 1);
    CHECK(back.items()[1].fall_gravity == doctest::Approx(0.6f));
    CHECK_FALSE(back.items()[1].fall_pivot_eye);
    CHECK(back.items()[2].trigger == 0);
    CHECK(back.items()[2].fall_ease == 3);
    std::filesystem::remove(path);
}
