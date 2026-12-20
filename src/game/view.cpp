#include "game/view.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <sstream>

namespace rel::game {

namespace {

float smoothstep(float x, float lo, float hi) {
    const float t = glm::clamp((x - lo) / (hi - lo), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

glm::quat yaw_quat(float yaw) { return glm::angleAxis(yaw, glm::vec3(0, 1, 0)); }

}  // namespace

const char* turn_mode_name(TurnMode mode) {
    switch (mode) {
        case TurnMode::Continuous: return "Contínuo";
        case TurnMode::Cut: return "Corte";
        default: return "Giro";
    }
}

float apply_ease(Ease ease, float t) {
    t = glm::clamp(t, 0.0f, 1.0f);
    switch (ease) {
        case Ease::Out: return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
        case Ease::Linear: return t;
        default: return t * t * (3.0f - 2.0f * t);
    }
}

std::string settings_to_text(const ViewSettings& s) {
    std::ostringstream o;
    o << "person=" << s.person << "\nfov=" << s.fov << "\ndistance=" << s.distance << "\nsensitivity=" << s.sensitivity
      << "\ninvert_y=" << s.invert_y << "\nhead_bob=" << s.head_bob << "\ncenter_dot=" << s.center_dot
      << "\nnose=" << s.nose << "\nmode=" << s.mode << "\nduration=" << s.duration << "\nease=" << s.ease
      << "\nhorizon=" << s.horizon << "\nvignette=" << s.vignette << "\ncolor_by_gravity=" << s.color_by_gravity
      << "\n";
    return o.str();
}

ViewSettings settings_from_text(const std::string& text) {
    ViewSettings s;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq);
        const float v = std::strtof(line.c_str() + eq + 1, nullptr);
        const bool b = v != 0.0f;
        if (k == "person") s.person = v >= 2.0f ? 3 : 1;
        else if (k == "fov") s.fov = glm::clamp(v, 50.0f, 110.0f);
        else if (k == "distance") s.distance = glm::clamp(v, 2.0f, 9.0f);
        else if (k == "sensitivity") s.sensitivity = glm::clamp(v, 0.2f, 3.0f);
        else if (k == "invert_y") s.invert_y = b;
        else if (k == "head_bob") s.head_bob = b;
        else if (k == "center_dot") s.center_dot = b;
        else if (k == "nose") s.nose = b;
        else if (k == "mode") s.mode = glm::clamp(static_cast<int>(v), 0, 2);
        else if (k == "duration") s.duration = glm::clamp(v, 0.0f, 2.0f);
        else if (k == "ease") s.ease = glm::clamp(static_cast<int>(v), 0, 2);
        else if (k == "horizon") s.horizon = glm::clamp(v, 0.0f, 0.6f);
        else if (k == "vignette") s.vignette = glm::clamp(v, 0.0f, 1.0f);
        else if (k == "color_by_gravity") s.color_by_gravity = b;
    }
    return s;
}

void CameraRig::reset(const Player& player) {
    visual_ = camera_ = from_ = previous_ = player.frame();
    t_ = 1.0f;
    active_ = false;
    cut_ = 0.0f;
    correction_ = correction0_ = glm::vec3(0.0f);
    correction_t_ = 1.0f;
    pending_.reset();
    ready_.reset();
}

void CameraRig::on_gravity_switch(const GravitySwitch& sw, const ViewSettings& s) {
    // A camera continua mostrando o centro antigo e desliza ate o novo.
    correction0_ = correction_ + sw.center_before - sw.center_after;
    correction_ = correction0_;
    correction_t_ = 0.0f;
    switch (s.turn_mode()) {
        case TurnMode::Smooth:
            from_ = visual_;
            t_ = 0.0f;
            active_ = s.duration > 0.0f;
            correction_duration_ = std::max(s.duration, 0.001f);
            if (!active_) {
                correction_ = glm::vec3(0.0f);
                correction_t_ = 1.0f;
            }
            break;
        case TurnMode::Continuous: correction_duration_ = 0.35f; break;
        case TurnMode::Cut:
            cut_ = 1e-6f;
            from_ = visual_;
            correction_duration_ = 1e9f;
            break;
    }
    pending_ = RatingRequest{sw.from, sw.to};
    since_switch_ = 0.0f;
}

glm::quat CameraRig::target_frame(const Player& player, const Room& room, const ViewSettings& s) const {
    glm::quat out = player.frame();
    if (s.turn_mode() != TurnMode::Continuous) return out;
    // Continuo: o "cima" da camera e uma mistura dos dois "cimas" da escada,
    // conforme o quanto o personagem ja subiu.
    for (const Stair& st : room.stairs) {
        if (player.surface_id() != st.p && player.surface_id() != st.q) continue;
        const float t = stair_progress(st, player.feet());
        if (t < 0.0f) continue;
        const float w = smoothstep(t, 0.2f, 0.8f);
        const glm::vec3 up = glm::normalize(glm::mix(surface(st.p).up, surface(st.q).up, w));
        return rotation_between(player.up(), up) * out;
    }
    return out;
}

ViewResult CameraRig::update(float dt, float time, const Player& player, const Room& room, const ViewSettings& s) {
    ViewResult r;
    const glm::quat target = target_frame(player, room, s);
    switch (s.turn_mode()) {
        case TurnMode::Smooth:
            if (active_) {
                t_ += dt / std::max(s.duration, 1e-4f);
                if (t_ >= 1.0f) {
                    t_ = 1.0f;
                    active_ = false;
                }
                visual_ = glm::slerp(from_, target, apply_ease(s.ease_curve(), t_));
            } else {
                visual_ = target;
            }
            break;
        case TurnMode::Continuous: visual_ = target; break;
        case TurnMode::Cut:
            if (cut_ > 0.0f) {
                cut_ += dt;
                if (cut_ < 0.14f) {  // escurece segurando a vista antiga
                    r.fade = cut_ / 0.14f;
                    visual_ = from_;
                } else if (cut_ < 0.42f) {  // volta ja no novo "baixo"
                    r.fade = 1.0f - (cut_ - 0.14f) / 0.28f;
                    visual_ = target;
                    correction_ = glm::vec3(0.0f);
                    correction_t_ = 1.0f;
                } else {
                    cut_ = 0.0f;
                    visual_ = target;
                }
            } else {
                visual_ = target;
            }
            break;
    }
    if (correction_t_ < 1.0f) {
        correction_t_ = std::min(1.0f, correction_t_ + dt / correction_duration_);
        correction_ = correction0_ * (1.0f - apply_ease(Ease::InOut, correction_t_));
    }

    // Suavizacao do horizonte: a camera segue o referencial com um pequeno atraso.
    if (s.horizon > 0.0f && dt > 0.0f)
        camera_ = glm::slerp(camera_, visual_, 1.0f - std::exp(-dt / s.horizon));
    else
        camera_ = visual_;

    // Velocidade angular so do referencial (o mouse nao conta) -> vinheta.
    const float d = std::min(1.0f, std::abs(glm::dot(previous_, camera_)));
    const float angle = 2.0f * std::acos(d);
    angular_speed_ = dt > 0.0f ? angle / dt : 0.0f;
    previous_ = camera_;
    const float want = s.turn_mode() == TurnMode::Cut ? 0.0f : s.vignette * std::min(1.0f, angular_speed_ / 1.6f);
    vignette_ += (want - vignette_) * std::min(1.0f, dt * (want > vignette_ ? 14.0f : 4.0f));
    r.vignette = vignette_;

    // Pergunta de tontura quando o giro acaba e a camera parou.
    since_switch_ += dt;
    if (pending_) {
        const bool done = s.turn_mode() == TurnMode::Smooth ? !active_
                          : s.turn_mode() == TurnMode::Cut  ? cut_ == 0.0f
                                                            : since_switch_ > 0.7f;
        if (done && angular_speed_ < 0.3f) {
            ready_ = pending_;
            pending_.reset();
        }
    }

    // Camera: referencial suavizado * yaw * pitch. Olha para -Z.
    const glm::quat look = camera_ * yaw_quat(player.yaw) * glm::angleAxis(player.pitch, glm::vec3(1, 0, 0));
    const glm::vec3 cam_up = camera_ * glm::vec3(0, 1, 0);
    const glm::vec3 center = player.center() + correction_;
    const float speed = player.horizontal_speed();
    r.forward = look * glm::vec3(0, 0, -1);
    r.up = look * glm::vec3(0, 1, 0);
    r.fov = s.fov;
    if (s.person == 1) {
        r.eye = center + cam_up * (kEyeHeight - kCenterHeight);
        if (s.head_bob && player.grounded() && speed > 0.5f) {
            bob_phase_ += dt * speed * 1.7f;
            const glm::vec3 right = look * glm::vec3(1, 0, 0);
            r.eye += cam_up * (std::abs(std::sin(bob_phase_)) * 0.06f - 0.03f) + right * (std::cos(bob_phase_) * 0.025f);
        }
    } else {
        // Terceira pessoa: atras e um pouco acima da cabeca, sem atravessar paredes.
        const glm::vec3 head = center + cam_up * 0.55f;
        const glm::vec3 back = look * glm::normalize(glm::vec3(0, 0.35f, 1));
        const float dist = std::max(0.6f, ray_distance(room, head, back, s.distance) - 0.25f);
        r.eye = head + back * dist;
        r.show_hero = true;
    }

    // Personagem: segue o referencial visual (gira junto com a camera).
    const glm::vec3 body_up = visual_ * glm::vec3(0, 1, 0);
    const glm::vec3 feet = center - body_up * kCenterHeight;
    r.hero = glm::translate(glm::mat4(1.0f), feet) * glm::mat4_cast(visual_ * yaw_quat(player.yaw));
    r.limb_swing = player.grounded() ? std::sin(time * speed * 2.2f) * std::min(1.0f, speed / 4.0f) * 0.7f : 0.3f;
    return r;
}

std::optional<RatingRequest> CameraRig::take_rating_request() {
    auto r = ready_;
    ready_.reset();
    return r;
}

}  // namespace rel::game
