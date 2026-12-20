#include "game/director.h"

namespace rel::game {

std::optional<SurfaceId> surface_in_view(SurfaceId current, const glm::vec3& forward) {
    const glm::vec3 f = glm::normalize(forward);
    std::optional<SurfaceId> best;
    float best_dot = 0.5f;  // cos(60 graus)
    for (int i = 0; i < kSurfaceCount; ++i) {
        const SurfaceId id = static_cast<SurfaceId>(i);
        if (id == current) continue;
        // Olhar para a superficie e olhar contra o "cima" dela.
        const float d = glm::dot(f, -surface(id).up);
        if (d > best_dot) {
            best_dot = d;
            best = id;
        }
    }
    return best;
}

StairMode GravityDirector::stair_mode(const ViewSettings& s, bool tour) {
    // O passeio automatico sempre troca nas escadas, senao ficaria parado nelas.
    if (s.trigger_mode() == Trigger::Key && !tour) return StairMode::Off;
    return s.turn_mode() == TurnMode::Fall ? StairMode::Report : StairMode::Instant;
}

bool GravityDirector::start(SurfaceId to, const ViewSettings& s) {
    if (pending_) return false;
    const float cue = s.turn_mode() == TurnMode::Fall ? s.fall_cue : 0.0f;
    pending_ = Pending{to, cue, cue};
    if (cue > 0.0f) cue_started_ = cue;
    return true;
}

bool GravityDirector::request_key(const Player& player, const glm::vec3& forward, const ViewSettings& s) {
    std::optional<SurfaceId> to = player.stair_other_side();
    if (!to) to = surface_in_view(player.surface_id(), forward);
    if (!to || *to == player.surface_id()) return false;
    return start(*to, s);
}

bool GravityDirector::request_stair(SurfaceId to, const ViewSettings& s) { return start(to, s); }

std::optional<GravitySwitch> GravityDirector::update(float dt, Player& player, const ViewSettings& s) {
    if (!pending_) return std::nullopt;
    pending_->remaining -= dt;
    if (pending_->remaining > 0.0f) return std::nullopt;
    const SurfaceId to = pending_->to;
    pending_.reset();
    if (to == player.surface_id()) return std::nullopt;
    if (s.turn_mode() == TurnMode::Fall) return player.fall_switch(to, s.fall_settings());
    return player.switch_gravity(to);
}

float GravityDirector::cue_progress() const {
    if (!pending_ || pending_->total <= 0.0f) return 0.0f;
    return glm::clamp(1.0f - pending_->remaining / pending_->total, 0.0f, 1.0f);
}

std::optional<float> GravityDirector::take_cue_started() {
    auto c = cue_started_;
    cue_started_.reset();
    return c;
}

}  // namespace rel::game
