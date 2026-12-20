// Camera: primeira e terceira pessoa e os tres modos de giro, sem janela.
#include <doctest/doctest.h>

#include "game/player.h"
#include "game/ratings.h"
#include "game/view.h"
#include "game/world.h"

using namespace rel::game;

namespace {
bool near(const glm::vec3& a, const glm::vec3& b, float eps = 1e-3f) { return glm::length(a - b) < eps; }

// Coloca o personagem no chao, olhando reto, e troca a gravidade para a parede oeste.
struct Scene {
    Room room = build_room();
    Player player{room};
    CameraRig rig;
    ViewSettings settings;
    Scene() {
        SpawnPoint sp;
        sp.feet = {0, 0, 0};
        player.respawn(sp);
        player.pitch = 0.0f;
        settings.horizon = 0.0f;  // sem atraso: deixa os testes exatos
        rig.reset(player);
    }
    ViewResult run(float seconds, float dt = 1.0f / 60.0f) {
        ViewResult r;
        for (float t = 0.0f; t < seconds; t += dt) r = rig.update(dt, t, player, room, settings);
        return r;
    }
    void flip() { rig.on_gravity_switch(player.switch_gravity(SurfaceId::West), settings); }
};
}  // namespace

TEST_CASE("primeira pessoa: olhos 1,6 m acima dos pes, cima da camera = cima da gravidade") {
    Scene s;
    const ViewResult r = s.run(0.1f);
    CHECK(near(r.eye, s.player.feet() + glm::vec3(0, kEyeHeight, 0)));
    CHECK(near(r.up, {0, 1, 0}));
    CHECK_FALSE(r.show_hero);
}

TEST_CASE("terceira pessoa: camera atras da cabeca e personagem visivel") {
    Scene s;
    s.settings.person = 3;
    const ViewResult r = s.run(0.1f);
    CHECK(r.show_hero);
    const glm::vec3 to_eye = r.eye - s.player.center();
    CHECK(glm::dot(to_eye, r.forward) < 0.0f);  // a camera esta atras de quem olha
    CHECK(glm::length(to_eye) > 1.0f);
}

TEST_CASE("modo Giro: gira ate o novo cima no tempo escolhido e pede a nota") {
    Scene s;
    s.settings.mode = static_cast<int>(TurnMode::Smooth);
    s.settings.duration = 0.6f;
    s.run(0.1f);
    s.flip();
    ViewResult half = s.run(0.3f);
    CHECK(s.rig.turning());
    CHECK(glm::dot(half.up, glm::vec3(1, 0, 0)) > 0.2f);   // ja inclinou
    CHECK(glm::dot(half.up, glm::vec3(1, 0, 0)) < 0.98f);  // mas nao chegou
    CHECK(half.vignette > 0.0f);
    const ViewResult done = s.run(0.5f);
    CHECK_FALSE(s.rig.turning());
    CHECK(near(done.up, {1, 0, 0}));
    const auto req = s.rig.take_rating_request();
    REQUIRE(req.has_value());
    CHECK(req->from == SurfaceId::Floor);
    CHECK(req->to == SurfaceId::West);
    CHECK_FALSE(s.rig.take_rating_request().has_value());  // so uma vez
}

TEST_CASE("modo Corte: escurece, troca e clareia sem girar aos poucos") {
    Scene s;
    s.settings.mode = static_cast<int>(TurnMode::Cut);
    s.run(0.1f);
    s.flip();
    const ViewResult dark = s.rig.update(0.13f, 0.0f, s.player, s.room, s.settings);
    CHECK(dark.fade > 0.8f);
    CHECK(near(dark.up, {0, 1, 0}));  // ainda a vista antiga
    const ViewResult back = s.rig.update(0.05f, 0.0f, s.player, s.room, s.settings);
    CHECK(near(back.up, {1, 0, 0}));  // ja no novo cima, de uma vez
    const ViewResult clear = s.run(0.5f);
    CHECK(clear.fade == doctest::Approx(0.0f));
    CHECK(clear.vignette == doctest::Approx(0.0f));
}

TEST_CASE("modo Continuo: no meio da escada o cima fica entre as duas superficies") {
    Scene s;
    s.settings.mode = static_cast<int>(TurnMode::Continuous);
    // Meio da escada chao -> oeste (x = -6, y = 6, largura z de 2 a 5).
    SpawnPoint sp;
    sp.feet = {-6.0f, 6.0f, 3.5f};
    s.player.respawn(sp);
    s.rig.reset(s.player);
    const ViewResult r = s.run(0.05f);
    const glm::vec3 diag = glm::normalize(glm::vec3(1, 1, 0));
    CHECK(glm::dot(r.up, diag) > 0.99f);
}

TEST_CASE("ajustes viram texto e voltam iguais") {
    ViewSettings a;
    a.person = 3;
    a.fov = 90;
    a.mode = 2;
    a.nose = true;
    a.duration = 1.25f;
    const ViewSettings b = settings_from_text(settings_to_text(a));
    CHECK(b.person == 3);
    CHECK(b.fov == doctest::Approx(90));
    CHECK(b.mode == 2);
    CHECK(b.nose);
    CHECK(b.duration == doctest::Approx(1.25f));
}

TEST_CASE("notas de tontura: media por camera e por modo") {
    Ratings r;
    ViewSettings s;
    r.add(Ratings::from_settings(2, s, false, SurfaceId::Floor, SurfaceId::West));
    s.mode = 2;
    r.add(Ratings::from_settings(4, s, false, SurfaceId::West, SurfaceId::Ceiling));
    const auto sum = r.summary();
    REQUIRE(sum.size() == 3);
    CHECK(sum[0].label == "1ª pessoa");
    CHECK(sum[0].mean == doctest::Approx(3.0f));
    CHECK(sum[0].count == 2);
    CHECK(r.to_text().find("Chão → Parede oeste") != std::string::npos);
}
