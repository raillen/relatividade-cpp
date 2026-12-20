#include "game/player.h"

// Jolt pede que Jolt.h venha antes de tudo dele.
#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <cmath>
#include <mutex>

namespace rel::game {

namespace {

constexpr JPH::ObjectLayer kLayerStatic = 0;
constexpr JPH::ObjectLayer kLayerMoving = 1;

JPH::Vec3 to_jolt(const glm::vec3& v) { return {v.x, v.y, v.z}; }
glm::vec3 from_jolt(JPH::Vec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
JPH::Quat to_jolt(const glm::quat& q) { return {q.x, q.y, q.z, q.w}; }

void init_jolt_once() {
    static std::once_flag once;
    std::call_once(once, [] {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory();  // vive ate o fim do programa
        JPH::RegisterTypes();
    });
}

}  // namespace

struct Player::Impl {
    // A ordem importa: os filtros precisam viver mais que o PhysicsSystem.
    JPH::ObjectLayerPairFilterTable layer_pairs{2};
    JPH::BroadPhaseLayerInterfaceTable broad_layers{2, 2};
    std::unique_ptr<JPH::ObjectVsBroadPhaseLayerFilterTable> object_vs_broad;
    JPH::TempAllocatorImpl temp{4 * 1024 * 1024};
    JPH::PhysicsSystem physics;
    JPH::Ref<JPH::CharacterVirtual> character;
    JPH::CharacterVirtual::ExtendedUpdateSettings update_settings;
    int static_bodies = 0;
};

// O alocador do Jolt precisa existir antes do Impl (os filtros alocam memoria).
Player::Player(const Room& room) : impl_((init_jolt_once(), std::make_unique<Impl>())), room_(room) {
    Impl& s = *impl_;
    s.layer_pairs.EnableCollision(kLayerMoving, kLayerStatic);
    s.layer_pairs.EnableCollision(kLayerMoving, kLayerMoving);
    s.broad_layers.MapObjectToBroadPhaseLayer(kLayerStatic, JPH::BroadPhaseLayer(0));
    s.broad_layers.MapObjectToBroadPhaseLayer(kLayerMoving, JPH::BroadPhaseLayer(1));
    s.object_vs_broad =
        std::make_unique<JPH::ObjectVsBroadPhaseLayerFilterTable>(s.broad_layers, 2, s.layer_pairs, 2);
    s.physics.Init(1024, 0, 1024, 1024, s.broad_layers, *s.object_vs_broad, s.layer_pairs);

    // Um corpo estatico por pedaco do mapa: um composto com uma forma por brush,
    // caixa quando o brush e caixa alinhada, casco convexo nos outros casos.
    for (int chunk = 0; chunk < room.chunk_count; ++chunk) {
        JPH::StaticCompoundShapeSettings compound;
        int shapes = 0;
        for (const Solid& b : room.solids) {
            if (!b.collide || b.chunk != chunk) continue;
            const glm::vec3 half = (b.bounds.max - b.bounds.min) * 0.5f;
            const float radius = std::min(0.02f, std::min({half.x, half.y, half.z}) * 0.5f);
            if (b.is_box) {
                compound.AddShape(to_jolt((b.bounds.min + b.bounds.max) * 0.5f), JPH::Quat::sIdentity(),
                                  new JPH::BoxShapeSettings(to_jolt(half), radius));
            } else {
                JPH::Array<JPH::Vec3> points;
                for (const glm::vec3& v : map::vertices(b.brush)) points.push_back(to_jolt(v));
                compound.AddShape(JPH::Vec3::sZero(), JPH::Quat::sIdentity(),
                                  new JPH::ConvexHullShapeSettings(points, radius));
            }
            ++shapes;
        }
        if (shapes == 0) continue;
        compound.SetEmbedded();  // vive na pilha: o Jolt nao deve tentar apaga-lo
        const auto result = compound.Create();
        if (result.HasError()) continue;  // brush degenerado: fica sem colisao
        JPH::BodyCreationSettings body(result.Get(), JPH::RVec3::sZero(), JPH::Quat::sIdentity(),
                                       JPH::EMotionType::Static, kLayerStatic);
        s.physics.GetBodyInterface().CreateAndAddBody(body, JPH::EActivation::DontActivate);
        ++s.static_bodies;
    }
    s.physics.OptimizeBroadPhase();

    // Capsula de 1,7 m com os pes na origem do personagem.
    const float half_height = (kPlayerHeight - 2.0f * kPlayerRadius) * 0.5f;
    JPH::RotatedTranslatedShapeSettings shape(JPH::Vec3(0, half_height + kPlayerRadius, 0), JPH::Quat::sIdentity(),
                                              new JPH::CapsuleShape(half_height, kPlayerRadius));
    shape.SetEmbedded();
    JPH::CharacterVirtualSettings settings;
    settings.mShape = shape.Create().Get();
    settings.mMaxSlopeAngle = JPH::DegreesToRadians(50.0f);
    settings.mMaxStrength = 100.0f;
    settings.mCharacterPadding = 0.02f;
    settings.mPenetrationRecoverySpeed = 1.0f;
    settings.mPredictiveContactDistance = 0.1f;
    // Contatos abaixo do centro da esfera de baixo da capsula contam como "chao".
    settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -kPlayerRadius);
    settings.mEnhancedInternalEdgeRemoval = true;
    s.character = new JPH::CharacterVirtual(&settings, JPH::RVec3::sZero(), JPH::Quat::sIdentity(), 0, &s.physics);

    respawn();
}

Player::~Player() = default;

int Player::static_body_count() const { return impl_->static_bodies; }

void Player::respawn() {
    SpawnPoint sp;
    sp.feet = room_.start.feet;
    sp.surface = room_.start.surface;
    sp.yaw = room_.start.yaw;
    sp.frame = glm::normalize(glm::quat_cast(surface_basis(room_.start.surface)));
    respawn(sp);
}

void Player::sync_character() {
    Impl& s = *impl_;
    const glm::vec3 u = up();
    s.character->SetUp(to_jolt(u));
    s.character->SetRotation(to_jolt(frame_));
    s.character->SetPosition(JPH::RVec3(to_jolt(feet_)));
    s.character->SetLinearVelocity(to_jolt(velocity_));
    s.update_settings.mStickToFloorStepDown = to_jolt(-u * 0.5f);
    s.update_settings.mWalkStairsStepUp = to_jolt(u * kStepUp);
}

void Player::respawn(const SpawnPoint& at) {
    feet_ = at.feet;
    surface_ = at.surface;
    frame_ = at.frame;
    yaw = at.yaw;
    pitch = 0.0f;
    velocity_ = glm::vec3(0.0f);
    grounded_ = false;
    safe_timer_ = 0.0f;
    gravity_t_ = 1.0f;
    awaiting_landing_ = false;
    landing_.reset();
    crossing_.reset();
    crossed_stair_ = -1;
    crossed_volume_ = -1;
    sync_character();
    impl_->character->RefreshContacts(impl_->physics.GetDefaultBroadPhaseLayerFilter(kLayerMoving),
                                      impl_->physics.GetDefaultLayerFilter(kLayerMoving), {}, {}, impl_->temp);
}

void Player::respawn_safe() {
    ++respawns_;
    if (safe_) respawn(*safe_);
    else respawn();
}

float Player::horizontal_speed() const {
    const glm::vec3 u = up();
    return glm::length(velocity_ - u * glm::dot(velocity_, u));
}

// Se a caixa do corpo ficou dentro de um degrau ou parede, empurra para "cima" aos poucos.
void Player::push_out_of_walls() {
    const Surface& g = surface(surface_);
    const auto body_box = [&](glm::vec3& mn, glm::vec3& mx) {
        for (int k = 0; k < 3; ++k) {
            if (k == g.axis) {
                const float a = feet_[k], b = feet_[k] + g.sign * kPlayerHeight;
                mn[k] = std::min(a, b);
                mx[k] = std::max(a, b);
            } else {
                mn[k] = feet_[k] - kPlayerRadius;
                mx[k] = feet_[k] + kPlayerRadius;
            }
        }
    };
    for (int i = 0; i < 60; ++i) {
        glm::vec3 mn, mx;
        body_box(mn, mx);
        if (!overlaps_any(room_, mn, mx)) break;
        feet_ += g.up * 0.05f;
    }
}

namespace {

// Yaw e pitch que fazem o referencial `frame` olhar para `forward` (direcao no mundo).
// Se o olhar ficar quase reto para cima ou para baixo, o yaw sai do "cima" antigo da camera.
void look_angles(const glm::quat& frame, const glm::vec3& forward, const glm::vec3& camera_up, float& yaw,
                 float& pitch) {
    const glm::quat inv = glm::inverse(frame);
    const glm::vec3 f = inv * glm::normalize(forward);
    pitch = std::asin(glm::clamp(f.y, -1.0f, 1.0f));
    const float flat = std::sqrt(f.x * f.x + f.z * f.z);
    if (flat > 0.05f) {
        yaw = std::atan2(-f.x, -f.z);
    } else {
        // Olhando ao longo do "cima": o "cima" da camera diz para onde e a frente.
        const glm::vec3 u = inv * camera_up;
        yaw = f.y < 0.0f ? std::atan2(u.x, u.z) : std::atan2(-u.x, -u.z);
    }
    pitch = glm::clamp(pitch, -1.45f, 1.45f);
}

}  // namespace

GravitySwitch Player::switch_gravity(SurfaceId to) {
    GravitySwitch sw;
    sw.from = surface_;
    sw.to = to;
    sw.center_before = center();
    sw.eye_before = eye();
    sw.frame_before = frame_;
    sw.yaw_before = sw.yaw_after = yaw;
    sw.pitch_before = sw.pitch_after = pitch;
    const glm::vec3 old_up = up(), new_up = surface(to).up;
    const glm::quat r = rotation_between(old_up, new_up);
    frame_ = glm::normalize(r * frame_);
    velocity_ = r * velocity_;
    surface_ = to;
    // O centro do corpo fica parado; os pes passam para o lado da nova superficie.
    feet_ = sw.center_before - new_up * kCenterHeight;
    push_out_of_walls();
    velocity_ -= new_up * glm::dot(velocity_, new_up);
    grounded_ = false;
    gravity_t_ = 1.0f;
    awaiting_landing_ = false;
    sync_character();
    sw.center_after = center();
    sw.eye_after = eye();
    sw.frame_after = frame_;
    return sw;
}

GravitySwitch Player::fall_switch(SurfaceId to, const FallSettings& fs) {
    GravitySwitch sw;
    sw.fall = true;
    sw.from = surface_;
    sw.to = to;
    sw.center_before = center();
    sw.eye_before = eye();
    sw.frame_before = frame_;
    sw.yaw_before = yaw;
    sw.pitch_before = pitch;
    const glm::vec3 old_up = up(), new_up = surface(to).up;
    // Para onde a camera olha agora (e o "cima" dela), antes de girar o corpo.
    const glm::quat look = frame_ * glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(pitch, glm::vec3(1, 0, 0));
    const glm::vec3 forward = look * glm::vec3(0, 0, -1);
    const glm::vec3 camera_up = look * glm::vec3(0, 1, 0);

    // A gravidade parte do vetor de agora (que pode estar no meio de outra troca),
    // ou de zero, se a troca comeca sem peso.
    gravity_from_ = fs.zero_velocity ? glm::vec3(0.0f) : gravity();
    gravity_time_ = fs.gravity_time;
    gravity_t_ = fs.gravity_time > 0.0f ? 0.0f : 1.0f;

    // O corpo gira na hora, como no Prey. A velocidade fica no mundo (e fisica).
    frame_ = glm::normalize(rotation_between(old_up, new_up) * frame_);
    if (fs.zero_velocity) velocity_ -= old_up * glm::dot(velocity_, old_up);
    surface_ = to;
    feet_ = fs.pivot_eye ? sw.eye_before - new_up * kEyeHeight : sw.center_before - new_up * kCenterHeight;
    push_out_of_walls();
    if (fs.keep_look) look_angles(frame_, forward, camera_up, yaw, pitch);
    grounded_ = false;
    awaiting_landing_ = true;
    landing_.reset();
    sync_character();

    sw.center_after = center();
    sw.eye_after = eye();
    sw.frame_after = frame_;
    sw.yaw_after = yaw;
    sw.pitch_after = pitch;
    return sw;
}

glm::vec3 Player::gravity() const {
    const glm::vec3 target = -up() * kGravity;
    if (gravity_t_ >= 1.0f) return target;
    return glm::mix(gravity_from_, target, gravity_t_);
}

std::optional<SurfaceId> Player::stair_other_side() const {
    for (const Stair& st : room_.stairs) {
        if (surface_ != st.p && surface_ != st.q) continue;
        const float t = stair_progress(st, feet_);
        if (t < 0.2f || t > 0.8f) continue;
        return surface_ == st.p ? st.q : st.p;
    }
    return std::nullopt;
}

std::optional<SurfaceId> Player::take_stair_crossing() {
    auto c = crossing_;
    crossing_.reset();
    return c;
}

std::optional<float> Player::take_landing() {
    auto l = landing_;
    landing_.reset();
    return l;
}

std::optional<GravitySwitch> Player::step(float dt, const PlayerInput& input) {
    Impl& s = *impl_;
    const glm::vec3 u = up();

    // Velocidade desejada no plano do "chao", no referencial do personagem.
    glm::vec3 want(input.x, 0.0f, -input.z);
    if (glm::dot(want, want) > 1.0f) want = glm::normalize(want);
    want = frame_ * (glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * want) * (input.run ? kRunSpeed : kWalkSpeed);

    float vu = glm::dot(velocity_, u);
    glm::vec3 vh = velocity_ - u * vu;
    const float max_change = (grounded_ ? 42.0f : 12.0f) * dt;  // menos controle no ar
    glm::vec3 dv = want - vh;
    const float dl = glm::length(dv);
    if (dl > max_change) dv *= max_change / dl;
    vh += dv;

    // Gravidade: fora do modo Queda e -u * kGravity; numa troca do modo Queda,
    // vai do vetor velho ao novo em linha reta.
    if (gravity_t_ < 1.0f) gravity_t_ = std::min(1.0f, gravity_t_ + dt / std::max(gravity_time_, 1e-4f));
    const glm::vec3 g = gravity();

    // No chao, a velocidade vertical recomeca do zero a cada passo (nao acumula queda).
    if (grounded_ && vu < 0.0f) vu = 0.0f;
    velocity_ = vh + u * vu + g * dt;
    if (input.jump && !jump_latch_ && grounded_) {
        velocity_ += u * (kJumpSpeed - glm::dot(velocity_, u));
        jump_latch_ = true;
    }
    if (!input.jump) jump_latch_ = false;
    if (glm::length(velocity_) > 30.0f) velocity_ = glm::normalize(velocity_) * 30.0f;
    const float falling_speed = -glm::dot(velocity_, u);  // para o impacto do pouso

    s.character->SetLinearVelocity(to_jolt(velocity_));
    s.character->ExtendedUpdate(dt, to_jolt(g), s.update_settings,
                                s.physics.GetDefaultBroadPhaseLayerFilter(kLayerMoving),
                                s.physics.GetDefaultLayerFilter(kLayerMoving), {}, {}, s.temp);
    const JPH::RVec3 pos = s.character->GetPosition();
    feet_ = glm::vec3(static_cast<float>(pos.GetX()), static_cast<float>(pos.GetY()), static_cast<float>(pos.GetZ()));
    velocity_ = from_jolt(s.character->GetLinearVelocity());
    grounded_ = s.character->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround;
    if (grounded_ && glm::dot(velocity_, u) < 0.0f) velocity_ -= u * glm::dot(velocity_, u);
    if (grounded_ && awaiting_landing_) {
        awaiting_landing_ = false;
        landing_ = std::max(0.0f, falling_speed);
    }

    // Lugar seguro para voltar se cair para fora da sala.
    safe_timer_ += dt;
    if (grounded_ && safe_timer_ > 1.0f) {
        safe_timer_ = 0.0f;
        safe_ = SpawnPoint{feet_, surface_, yaw, frame_};
    }
    const glm::vec3 middle = (room_.bounds.min + room_.bounds.max) * 0.5f;
    const float reach = glm::length(room_.bounds.max - room_.bounds.min) * 0.5f + 120.0f;
    if (glm::length(feet_ - middle) > reach) {
        respawn_safe();
        return std::nullopt;
    }

    // Zonas de troca de gravidade: passou da metade da escada, troca (ou avisa).
    int on_stair = -1;
    for (std::size_t i = 0; i < room_.stairs.size(); ++i) {
        const Stair& st = room_.stairs[i];
        if (surface_ != st.p && surface_ != st.q) continue;
        const float t = stair_progress(st, feet_);
        if (t < 0.0f) continue;
        on_stair = static_cast<int>(i);
        std::optional<SurfaceId> to;
        if (surface_ == st.p && t > 0.55f) to = st.q;
        if (surface_ == st.q && t < 0.45f) to = st.p;
        if (!to) {
            if (crossed_stair_ == on_stair) crossed_stair_ = -1;  // voltou para tras do meio
            continue;
        }
        if (stair_mode == StairMode::Instant) return switch_gravity(*to);
        if (stair_mode == StairMode::Report && crossed_stair_ != on_stair) {
            crossed_stair_ = on_stair;
            crossing_ = to;
        }
    }
    if (on_stair < 0) crossed_stair_ = -1;

    // Volumes de gravidade: dentro de um, o "cima" e o dele.
    const int vol = volume_at(room_, center());
    if (vol >= 0 && room_.volumes[static_cast<std::size_t>(vol)].up != surface_) {
        const SurfaceId to = room_.volumes[static_cast<std::size_t>(vol)].up;
        if (stair_mode == StairMode::Instant) return switch_gravity(to);
        if (stair_mode == StairMode::Report && crossed_volume_ != vol) {
            crossed_volume_ = vol;
            crossing_ = to;
        }
    } else if (vol < 0) {
        crossed_volume_ = -1;
    }
    return std::nullopt;
}

}  // namespace rel::game
