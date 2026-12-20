#include "game/tour.h"

#include <array>
#include <cmath>

namespace rel::game {

namespace {

struct Waypoint {
    glm::vec3 feet;
    SurfaceId surface;
};

// Mesma rota do prototipo: chao -> oeste -> teto -> norte -> chao.
const std::array<Waypoint, 8> kRoute{{
    {{-12, 14, 3.5f}, SurfaceId::West},
    {{-12, 10.8f, -4.5f}, SurfaceId::West},
    {{2, 24, -4.5f}, SurfaceId::Ceiling},
    {{9.5f, 24, 1.5f}, SurfaceId::Ceiling},
    {{9.5f, 10.5f, -12}, SurfaceId::North},
    {{5.5f, 12.8f, -12}, SurfaceId::North},
    {{5.5f, 0, 2.5f}, SurfaceId::Floor},
    {{3, 0, 3.5f}, SurfaceId::Floor},
}};

}  // namespace

PlayerInput Tour::input(Player& player, float dt, bool first_person) {
    PlayerInput in;
    const Waypoint& wp = kRoute[static_cast<std::size_t>(index_)];
    const glm::vec3 u = player.up();
    glm::vec3 to = wp.feet - player.feet();
    to -= u * glm::dot(to, u);
    const float dist = glm::length(to);
    if (player.surface_id() == wp.surface && dist < 1.0f) {
        index_ = (index_ + 1) % static_cast<int>(kRoute.size());
        if (index_ == 0) ++laps_;
        best_ = 1e9f;
        stuck_ = 0.0f;
        return in;
    }
    if (dist < best_ - 0.05f) {
        best_ = dist;
        stuck_ = 0.0f;
    } else {
        stuck_ += dt;
    }
    if (stuck_ > 6.0f) {  // preso: recomeca do inicio
        player.respawn();
        reset();
        return in;
    }
    // Direcao desejada no referencial do personagem.
    const glm::vec3 local = glm::inverse(player.frame()) * (to / std::max(dist, 1e-4f));
    const float want = std::atan2(-local.x, -local.z);
    float err = want - player.yaw;
    err = std::atan2(std::sin(err), std::cos(err));
    const float turn = std::min(std::abs(err), 3.0f * dt);
    player.yaw += err < 0 ? -turn : turn;
    const float target_pitch = first_person ? -0.12f : -0.28f;
    player.pitch += (target_pitch - player.pitch) * std::min(1.0f, dt * 3.0f);
    in.z = std::abs(err) > 1.0f ? 0.25f : 1.0f;
    return in;
}

}  // namespace rel::game
