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
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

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
    s.physics.Init(16, 0, 64, 64, s.broad_layers, *s.object_vs_broad, s.layer_pairs);

    // A sala inteira vira um corpo estatico so: um composto de caixas.
    JPH::StaticCompoundShapeSettings compound;
    for (const Box& b : room.boxes) {
        if (!b.collide) continue;
        const glm::vec3 half = (b.max - b.min) * 0.5f;
        const float radius = std::min(0.02f, std::min({half.x, half.y, half.z}) * 0.5f);
        compound.AddShape(to_jolt((b.min + b.max) * 0.5f), JPH::Quat::sIdentity(),
                          new JPH::BoxShapeSettings(to_jolt(half), radius));
    }
    compound.SetEmbedded();  // vive na pilha: o Jolt nao deve tentar apaga-lo
    const JPH::ShapeRefC room_shape = compound.Create().Get();
    JPH::BodyCreationSettings body(room_shape, JPH::RVec3::sZero(), JPH::Quat::sIdentity(),
                                   JPH::EMotionType::Static, kLayerStatic);
    s.physics.GetBodyInterface().CreateAndAddBody(body, JPH::EActivation::DontActivate);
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
    sync_character();
    impl_->character->RefreshContacts(impl_->physics.GetDefaultBroadPhaseLayerFilter(kLayerMoving),
                                      impl_->physics.GetDefaultLayerFilter(kLayerMoving), {}, {}, impl_->temp);
}

void Player::respawn_safe() {
    ++respawns_;
    respawn(safe_.value_or(SpawnPoint{}));
}

float Player::horizontal_speed() const {
    const glm::vec3 u = up();
    return glm::length(velocity_ - u * glm::dot(velocity_, u));
}

GravitySwitch Player::switch_gravity(SurfaceId to) {
    const SurfaceId from = surface_;
    const glm::vec3 old_up = up(), new_up = surface(to).up;
    const glm::vec3 c0 = center();
    const glm::quat r = rotation_between(old_up, new_up);
    frame_ = glm::normalize(r * frame_);
    velocity_ = r * velocity_;
    surface_ = to;
    // O centro do corpo fica parado; os pes passam para o lado da nova superficie.
    feet_ = c0 - new_up * kCenterHeight;
    // Se a caixa do corpo ficou dentro de um degrau, empurra para "cima" aos poucos.
    const auto body_box = [&](glm::vec3& mn, glm::vec3& mx) {
        const Surface& g = surface(surface_);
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
        feet_ += new_up * 0.05f;
    }
    velocity_ -= new_up * glm::dot(velocity_, new_up);
    grounded_ = false;
    sync_character();
    return {from, to, c0, center()};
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

    // No chao, a velocidade vertical recomeca do zero a cada passo (nao acumula queda).
    if (grounded_ && vu < 0.0f) vu = 0.0f;
    vu -= kGravity * dt;
    if (input.jump && !jump_latch_ && grounded_) {
        vu = kJumpSpeed;
        jump_latch_ = true;
    }
    if (!input.jump) jump_latch_ = false;
    velocity_ = vh + u * vu;
    if (glm::length(velocity_) > 30.0f) velocity_ = glm::normalize(velocity_) * 30.0f;

    s.character->SetLinearVelocity(to_jolt(velocity_));
    s.character->ExtendedUpdate(dt, to_jolt(-u * kGravity), s.update_settings,
                                s.physics.GetDefaultBroadPhaseLayerFilter(kLayerMoving),
                                s.physics.GetDefaultLayerFilter(kLayerMoving), {}, {}, s.temp);
    const JPH::RVec3 pos = s.character->GetPosition();
    feet_ = glm::vec3(static_cast<float>(pos.GetX()), static_cast<float>(pos.GetY()), static_cast<float>(pos.GetZ()));
    velocity_ = from_jolt(s.character->GetLinearVelocity());
    grounded_ = s.character->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround;
    if (grounded_ && glm::dot(velocity_, u) < 0.0f) velocity_ -= u * glm::dot(velocity_, u);

    // Lugar seguro para voltar se cair para fora da sala.
    safe_timer_ += dt;
    if (grounded_ && safe_timer_ > 1.0f) {
        safe_timer_ = 0.0f;
        safe_ = SpawnPoint{feet_, surface_, yaw, frame_};
    }
    if (glm::length(feet_ - glm::vec3(0, 12, 0)) > 150.0f) {
        respawn_safe();
        return std::nullopt;
    }

    // Zonas de troca de gravidade: passou da metade da escada, troca.
    for (const Stair& st : room_.stairs) {
        if (surface_ != st.p && surface_ != st.q) continue;
        const float t = stair_progress(st, feet_);
        if (t < 0.0f) continue;
        if (surface_ == st.p && t > 0.55f) return switch_gravity(st.q);
        if (surface_ == st.q && t < 0.45f) return switch_gravity(st.p);
    }
    return std::nullopt;
}

}  // namespace rel::game
