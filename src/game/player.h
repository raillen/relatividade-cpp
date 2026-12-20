// O personagem: um CharacterVirtual do Jolt com o "cima" trocavel.
//
// A gravidade sempre aponta para uma das quatro superficies da sala. Quando o
// personagem passa da metade de uma escada, a gravidade troca para a outra
// superficie: o centro do corpo fica no mesmo lugar, o corpo gira 90 graus e
// os pes passam a apontar para a nova superficie (switch_gravity).
//
// O passo da fisica e fixo (120 por segundo, como no prototipo); o laco do jogo
// chama step() quantas vezes precisar por quadro.
#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <memory>
#include <optional>

#include "game/world.h"

namespace rel::game {

inline constexpr float kPhysicsStep = 1.0f / 120.0f;

struct PlayerInput {
    float x = 0.0f;  // -1 esquerda .. 1 direita
    float z = 0.0f;  // -1 para tras .. 1 para frente
    bool run = false;
    bool jump = false;
};

// Aviso de troca de gravidade, para a camera e a interface.
struct GravitySwitch {
    SurfaceId from, to;
    glm::vec3 center_before;  // centro do corpo antes da troca
    glm::vec3 center_after;   // e depois (quase igual; difere se precisou desencostar)
};

struct SpawnPoint {
    glm::vec3 feet{3.0f, 0.0f, 3.5f};
    SurfaceId surface = SurfaceId::Floor;
    float yaw = glm::half_pi<float>();
    glm::quat frame{1.0f, 0.0f, 0.0f, 0.0f};
};

class Player {
public:
    explicit Player(const Room& room);
    ~Player();
    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;

    void respawn(const SpawnPoint& at = SpawnPoint{});
    // Volta ao ultimo lugar seguro (chao firme ha pelo menos 1 s).
    void respawn_safe();

    // Um passo fixo de fisica. Devolve a troca de gravidade, se houve.
    std::optional<GravitySwitch> step(float dt, const PlayerInput& input);

    // Troca a gravidade na hora (usado pelas escadas e pelos testes).
    GravitySwitch switch_gravity(SurfaceId to);

    glm::vec3 feet() const { return feet_; }
    glm::vec3 center() const { return feet_ + up() * kCenterHeight; }
    glm::vec3 up() const { return surface(surface_).up; }
    SurfaceId surface_id() const { return surface_; }
    // Rotacao que leva o referencial de pe (+Y cima, -Z frente) para o mundo.
    glm::quat frame() const { return frame_; }
    glm::vec3 velocity() const { return velocity_; }
    float horizontal_speed() const;
    bool grounded() const { return grounded_; }

    // Olhar: yaw gira sobre o "cima" do personagem, pitch inclina a cabeca.
    float yaw = glm::half_pi<float>();
    float pitch = 0.0f;

    // Quantas vezes o personagem caiu para fora e voltou.
    int respawn_count() const { return respawns_; }

private:
    void sync_character();

    struct Impl;
    std::unique_ptr<Impl> impl_;
    const Room& room_;
    glm::vec3 feet_{0.0f};
    glm::vec3 velocity_{0.0f};
    SurfaceId surface_ = SurfaceId::Floor;
    glm::quat frame_{1.0f, 0.0f, 0.0f, 0.0f};
    bool grounded_ = false;
    bool jump_latch_ = false;
    float safe_timer_ = 0.0f;
    std::optional<SpawnPoint> safe_;
    int respawns_ = 0;
};

}  // namespace rel::game
