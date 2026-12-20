// Fisica do personagem (Jolt) e troca de gravidade nas escadas, sem janela nem GPU.
#include <doctest/doctest.h>

#include <set>

#include "game/player.h"
#include "game/tour.h"
#include "game/world.h"

using namespace rel::game;

namespace {
bool near(const glm::vec3& a, const glm::vec3& b, float eps = 1e-3f) { return glm::length(a - b) < eps; }
}  // namespace

TEST_CASE("personagem cai e para em pe no chao") {
    const Room room = build_room();
    Player player(room);
    SpawnPoint sp;
    sp.feet = {3, 2, 3.5f};
    player.respawn(sp);
    for (int i = 0; i < 240; ++i) player.step(kPhysicsStep, {});
    CHECK(player.grounded());
    CHECK(player.feet().y == doctest::Approx(0.0f).epsilon(0.05));
    CHECK(player.surface_id() == SurfaceId::Floor);
}

TEST_CASE("andar para frente segue o yaw no referencial do personagem") {
    const Room room = build_room();
    Player player(room);
    player.respawn();  // yaw = pi/2: frente e -X
    for (int i = 0; i < 120; ++i) player.step(kPhysicsStep, {0.0f, 1.0f, false, false});
    CHECK(player.feet().x < 3.0f - 2.0f);
    CHECK(player.feet().z == doctest::Approx(3.5f).epsilon(0.02));
}

TEST_CASE("troca de gravidade mantem o centro do corpo e gira o referencial") {
    const Room room = build_room();
    Player player(room);
    SpawnPoint sp;
    sp.feet = {0, 0, 0};
    player.respawn(sp);
    const glm::vec3 c0 = player.center();
    const GravitySwitch sw = player.switch_gravity(SurfaceId::West);
    CHECK(sw.from == SurfaceId::Floor);
    CHECK(sw.to == SurfaceId::West);
    CHECK(near(sw.center_before, c0));
    CHECK(near(player.up(), {1, 0, 0}));
    // O "cima" do referencial do personagem agora e o cima da parede oeste.
    CHECK(near(player.frame() * glm::vec3(0, 1, 0), {1, 0, 0}));
    CHECK(near(player.center(), c0, 0.06f));
}

TEST_CASE("passeio automatico sobe as quatro escadas e volta ao chao") {
    const Room room = build_room();
    Player player(room);
    Tour tour;
    std::set<SurfaceId> visited{player.surface_id()};
    int switches = 0;
    const int max_steps = static_cast<int>(120.0f / kPhysicsStep);  // ate 2 minutos de jogo
    int step = 0;
    for (; step < max_steps && tour.laps() == 0; ++step) {
        const PlayerInput in = tour.input(player, kPhysicsStep, true);
        if (auto sw = player.step(kPhysicsStep, in)) {
            ++switches;
            visited.insert(sw->to);
            // Logo depois da troca, o referencial aponta o novo cima.
            CHECK(near(player.frame() * glm::vec3(0, 1, 0), surface(sw->to).up, 1e-3f));
        }
    }
    INFO("passos: " << step << ", trocas: " << switches << ", ponto da rota: " << tour.waypoint());
    CHECK(tour.laps() == 1);
    CHECK(visited.size() == 4);
    CHECK(switches >= 4);
    CHECK(player.surface_id() == SurfaceId::Floor);
    CHECK(player.respawn_count() == 0);
}
