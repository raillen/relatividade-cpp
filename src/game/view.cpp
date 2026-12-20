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
glm::quat pitch_quat(float pitch) { return glm::angleAxis(pitch, glm::vec3(1, 0, 0)); }

// Gira o vetor unitario `from` em direcao a `to`, a fracao `p` do caminho. Se forem
// opostos (180 graus), gira em volta do eixo `hint` (a direcao do olhar), para a
// cabeca acompanhar o giro da camera em vez de escolher um eixo qualquer.
glm::vec3 turn_toward(const glm::vec3& from, const glm::vec3& to, float p, const glm::vec3& hint) {
    glm::quat r;
    if (glm::dot(from, to) < -0.999f) {
        glm::vec3 axis = hint - from * glm::dot(hint, from);
        if (glm::length(axis) < 1e-4f) axis = glm::cross(from, glm::vec3(1, 0, 0));
        if (glm::length(axis) < 1e-4f) axis = glm::cross(from, glm::vec3(0, 0, 1));
        r = glm::angleAxis(glm::pi<float>(), glm::normalize(axis));
    } else {
        r = rotation_between(from, to);
    }
    return glm::normalize(glm::slerp(glm::quat(1, 0, 0, 0), r, p) * from);
}

}  // namespace

const char* turn_mode_name(TurnMode mode) {
    switch (mode) {
        case TurnMode::Continuous: return "Contínuo";
        case TurnMode::Cut: return "Corte";
        case TurnMode::Fall: return "Queda";
        default: return "Giro";
    }
}

const char* ease_name(Ease ease) {
    switch (ease) {
        case Ease::Out: return "começa rápido";
        case Ease::Linear: return "constante";
        case Ease::Prey: return "Prey";
        default: return "acelera e freia";
    }
}

float apply_ease(Ease ease, float t) {
    t = glm::clamp(t, 0.0f, 1.0f);
    switch (ease) {
        case Ease::Out: return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
        case Ease::Linear: return t;
        case Ease::Prey: {
            // sin de um angulo que vai de 0 a 60 graus na primeira metade e de 60 a 90 na segunda.
            const float deg = t < 0.5f ? 120.0f * t : 60.0f + 60.0f * (t - 0.5f);
            return std::sin(glm::radians(deg));
        }
        default: return t * t * (3.0f - 2.0f * t);
    }
}

std::string settings_to_text(const ViewSettings& s) {
    std::ostringstream o;
    o << "person=" << s.person << "\nfov=" << s.fov << "\ndistance=" << s.distance << "\nsensitivity=" << s.sensitivity
      << "\ninvert_y=" << s.invert_y << "\nhead_bob=" << s.head_bob << "\ncenter_dot=" << s.center_dot
      << "\nnose=" << s.nose << "\nmode=" << s.mode << "\nduration=" << s.duration << "\nease=" << s.ease
      << "\nhorizon=" << s.horizon << "\nvignette=" << s.vignette << "\ncolor_by_gravity=" << s.color_by_gravity
      << "\ntrigger=" << s.trigger << "\nfall_gravity=" << s.fall_gravity << "\nfall_delay=" << s.fall_delay
      << "\nfall_duration=" << s.fall_duration << "\nfall_ease=" << s.fall_ease << "\nfall_pivot_eye=" << s.fall_pivot_eye
      << "\nfall_keep_look=" << s.fall_keep_look << "\nfall_zero_velocity=" << s.fall_zero_velocity
      << "\nfall_cue=" << s.fall_cue << "\n";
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
        else if (k == "mode") s.mode = glm::clamp(static_cast<int>(v), 0, 3);
        else if (k == "duration") s.duration = glm::clamp(v, 0.0f, 2.0f);
        else if (k == "ease") s.ease = glm::clamp(static_cast<int>(v), 0, 3);
        else if (k == "horizon") s.horizon = glm::clamp(v, 0.0f, 0.6f);
        else if (k == "vignette") s.vignette = glm::clamp(v, 0.0f, 1.0f);
        else if (k == "color_by_gravity") s.color_by_gravity = b;
        else if (k == "trigger") s.trigger = glm::clamp(static_cast<int>(v), 0, 1);
        else if (k == "fall_gravity") s.fall_gravity = glm::clamp(v, 0.0f, 1.5f);
        else if (k == "fall_delay") s.fall_delay = glm::clamp(v, 0.0f, 0.3f);
        else if (k == "fall_duration") s.fall_duration = glm::clamp(v, 0.2f, 1.2f);
        else if (k == "fall_ease") s.fall_ease = glm::clamp(static_cast<int>(v), 0, 3);
        else if (k == "fall_pivot_eye") s.fall_pivot_eye = b;
        else if (k == "fall_keep_look") s.fall_keep_look = b;
        else if (k == "fall_zero_velocity") s.fall_zero_velocity = b;
        else if (k == "fall_cue") s.fall_cue = glm::clamp(v, 0.0f, 0.6f);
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
    fall_turn_ = false;
    head_up_ = head_from_ = player.up();
    hero_ = hero_from_ = player.frame() * yaw_quat(player.yaw);
    eye_correction_ = eye_correction0_ = glm::vec3(0.0f);
    dip_t_ = 1.0f;
}

void CameraRig::start_fall_turn(const GravitySwitch& sw) {
    // A camera continua mostrando o mesmo olhar de agora. Escolhemos o referencial
    // inicial do giro de modo que referencial * yaw * pitch (com o yaw e o pitch
    // novos) de exatamente o olhar de antes; o giro ate o referencial novo e entao
    // so o que falta (com "guardar o olhar", um giro em volta da direcao do olhar).
    const glm::quat look_before = visual_ * yaw_quat(sw.yaw_before) * pitch_quat(sw.pitch_before);
    from_ = glm::normalize(look_before * glm::inverse(yaw_quat(sw.yaw_after) * pitch_quat(sw.pitch_after)));
    head_from_ = head_up_;
    hero_from_ = hero_;
    fall_hint_ = look_before * glm::vec3(0, 0, -1);
    fall_turn_ = true;
    active_ = true;
    fall_elapsed_ = 0.0f;
    // O centro e o olho mostrados continuam onde estavam e deslizam ate os novos.
    correction0_ = correction_ + sw.center_before - sw.center_after;
    eye_correction0_ = eye_correction_ + sw.eye_before - sw.eye_after;
    correction_ = correction0_;
    eye_correction_ = eye_correction0_;
    correction_t_ = 1.0f;  // quem desliza aqui e o giro da Queda, nao o tempo fixo
}

void CameraRig::on_landing(float impact_speed) {
    // 3 a 5 cm, conforme a velocidade do impacto; quedas bem curtas quase nao mexem.
    dip_amount_ = 0.03f + 0.02f * std::min(1.0f, impact_speed / 12.0f);
    if (impact_speed < 1.5f) dip_amount_ *= impact_speed / 1.5f;
    dip_t_ = 0.0f;
}

void CameraRig::on_gravity_switch(const GravitySwitch& sw, const ViewSettings& s) {
    if (sw.fall) {
        start_fall_turn(sw);
        pending_ = RatingRequest{sw.from, sw.to};
        since_switch_ = 0.0f;
        return;
    }
    fall_turn_ = false;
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
        case TurnMode::Fall: correction_duration_ = 0.35f; break;  // troca instantanea com o modo Queda escolhido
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
        case TurnMode::Fall:
            if (active_ && fall_turn_) {
                fall_elapsed_ += dt;
                const float x = (fall_elapsed_ - s.fall_delay) / std::max(s.fall_duration, 1e-4f);
                const float p = apply_ease(static_cast<Ease>(s.fall_ease), glm::clamp(x, 0.0f, 1.0f));
                visual_ = glm::slerp(from_, target, p);
                head_up_ = turn_toward(head_from_, player.up(), p, fall_hint_);
                correction_ = correction0_ * (1.0f - p);
                eye_correction_ = eye_correction0_ * (1.0f - p);
                if (x >= 1.0f) {
                    active_ = false;
                    fall_turn_ = false;
                }
            } else {
                active_ = false;
                visual_ = target;
                head_up_ = player.up();
                correction_ = eye_correction_ = glm::vec3(0.0f);
            }
            break;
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
                          : s.turn_mode() == TurnMode::Fall ? !active_ && player.grounded()  // so depois de pousar
                                                            : since_switch_ > 0.7f;
        if (done && angular_speed_ < 0.3f) {
            ready_ = pending_;
            pending_.reset();
        }
    }

    // Camera: referencial suavizado * yaw * pitch. Olha para -Z.
    const bool fall = s.turn_mode() == TurnMode::Fall;
    const glm::quat look = camera_ * yaw_quat(player.yaw) * pitch_quat(player.pitch);
    // "Cima" da cabeca: na Queda gira a parte (o referencial da camera pode estar torcido
    // para guardar o olhar); nos outros modos e o cima do referencial.
    const glm::vec3 cam_up = camera_ * glm::vec3(0, 1, 0);
    if (!fall) head_up_ = cam_up;
    const glm::vec3 head_up = head_up_;
    const glm::vec3 center = player.center() + correction_;
    const float speed = player.horizontal_speed();
    r.forward = look * glm::vec3(0, 0, -1);
    r.up = look * glm::vec3(0, 1, 0);
    r.fov = s.fov;

    // Pouso do modo Queda: a camera desce uns centimetros e volta, em 0,25 s.
    float dip = 0.0f;
    if (dip_t_ < 1.0f) {
        dip_t_ = std::min(1.0f, dip_t_ + dt / 0.25f);
        dip = dip_amount_ * std::sin(glm::pi<float>() * dip_t_);
    }

    if (s.person == 1) {
        if (fall && s.fall_pivot_eye)
            r.eye = player.eye() + eye_correction_;  // o corpo foi posto em volta do olho
        else
            r.eye = center + head_up * (kEyeHeight - kCenterHeight);
        r.eye -= player.up() * dip;
        if (s.head_bob && player.grounded() && speed > 0.5f) {
            bob_phase_ += dt * speed * 1.7f;
            const glm::vec3 right = look * glm::vec3(1, 0, 0);
            r.eye += head_up * (std::abs(std::sin(bob_phase_)) * 0.06f - 0.03f) + right * (std::cos(bob_phase_) * 0.025f);
        }
    } else {
        // Terceira pessoa: atras e um pouco acima da cabeca, sem atravessar paredes.
        const glm::vec3 head = center + head_up * 0.55f - player.up() * dip;
        const glm::vec3 back = look * glm::normalize(glm::vec3(0, 0.35f, 1));
        const float dist = std::max(0.6f, ray_distance(room, head, back, s.distance) - 0.25f);
        r.eye = head + back * dist;
        r.show_hero = true;
    }

    // Personagem: segue o referencial visual (gira junto com a camera). Na Queda o
    // corpo gira por conta propria, rapido (0,3 s), como no Prey.
    const glm::quat body_target = player.frame() * yaw_quat(player.yaw);
    if (fall && fall_turn_) {
        const float pb = apply_ease(Ease::InOut, fall_elapsed_ / 0.3f);
        hero_ = glm::slerp(hero_from_, body_target, pb);
    } else if (fall) {
        hero_ = body_target;
    } else {
        hero_ = visual_ * yaw_quat(player.yaw);
    }
    const glm::vec3 body_up = hero_ * glm::vec3(0, 1, 0);
    const glm::vec3 feet = center - body_up * kCenterHeight;
    r.hero = glm::translate(glm::mat4(1.0f), feet) * glm::mat4_cast(hero_);
    r.limb_swing = player.grounded() ? std::sin(time * speed * 2.2f) * std::min(1.0f, speed / 4.0f) * 0.7f : 0.3f;
    return r;
}

std::optional<RatingRequest> CameraRig::take_rating_request() {
    auto r = ready_;
    ready_.reset();
    return r;
}

}  // namespace rel::game
