// O personagem: um CharacterVirtual do Jolt com o "cima" trocavel.
//
// A gravidade sempre aponta para uma das quatro superficies da sala. Quando o
// personagem passa da metade de uma escada (gravidade_escada do mapa) ou entra num
// gravidade_volume, a gravidade troca para a outra superficie: o centro do corpo fica no mesmo lugar, o corpo gira 90 graus e
// os pes passam a apontar para a nova superficie (switch_gravity).
//
// O passo da fisica e fixo (120 por segundo, como no prototipo); o laco do jogo
// chama step() quantas vezes precisar por quadro.
//
// Modo Queda (fall_switch), inspirado no Prey de 2006: o corpo gira na hora, mas a
// gravidade vai do vetor velho ao novo em linha reta durante `gravity_time`
// segundos. No meio da troca ela fica mais fraca e na diagonal: o personagem
// flutua um instante e depois cai ate a nova superficie.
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
    // Para o modo Queda: olho, referencial e olhar antes e depois da troca.
    glm::vec3 eye_before{0.0f}, eye_after{0.0f};
    glm::quat frame_before{1, 0, 0, 0}, frame_after{1, 0, 0, 0};
    float yaw_before = 0.0f, pitch_before = 0.0f;
    float yaw_after = 0.0f, pitch_after = 0.0f;
    bool fall = false;  // troca do modo Queda
};

// Ajustes da troca do modo Queda que mexem no corpo (os da camera ficam em view.h).
struct FallSettings {
    float gravity_time = 1.0f;  // segundos para a gravidade ir do vetor velho ao novo (interpTime do Prey)
    // zeroGravOnChange do Prey: a troca comeca sem peso. A gravidade parte de zero (em
    // vez do vetor velho) e a velocidade na direcao da gravidade velha e zerada; assim
    // o corpo flutua e cai so para o lado novo, sem voltar para o chao antigo.
    bool zero_velocity = true;
    bool pivot_eye = true;      // o olho fica parado e o corpo se ajeita em volta dele
    bool keep_look = true;      // continua olhando para o mesmo ponto (DetermineIdealRotation)
};

// O que fazer quando o personagem passa do meio de uma escada.
enum class StairMode {
    Instant,  // troca na hora (switch_gravity), como sempre foi
    Report,   // nao troca: avisa por take_stair_crossing() e quem chamou decide
    Off,      // nada (troca so por tecla)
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

    // Volta ao info_inicio do mapa.
    void respawn();
    void respawn(const SpawnPoint& at);
    // Volta ao ultimo lugar seguro (chao firme ha pelo menos 1 s).
    void respawn_safe();

    // Um passo fixo de fisica. Devolve a troca de gravidade, se houve.
    std::optional<GravitySwitch> step(float dt, const PlayerInput& input);

    // Troca a gravidade na hora (usado pelas escadas e pelos testes).
    GravitySwitch switch_gravity(SurfaceId to);

    // Troca do modo Queda: o corpo gira na hora e a gravidade muda aos poucos.
    GravitySwitch fall_switch(SurfaceId to, const FallSettings& settings);

    // Quantos corpos estaticos (pedacos do mapa) a fisica tem.
    int static_body_count() const;

    // Escada sob os pes: a superficie do outro lado, se o personagem estiver na
    // parte do meio dela (de 20% a 80% do caminho). Serve para a troca por tecla.
    std::optional<SurfaceId> stair_other_side() const;

    // Com StairMode::Report: a superficie para onde a escada mandaria trocar (uma vez por passagem).
    std::optional<SurfaceId> take_stair_crossing();

    // Depois de uma troca do modo Queda: a velocidade do impacto quando o corpo toca o chao (uma vez).
    std::optional<float> take_landing();

    StairMode stair_mode = StairMode::Instant;

    glm::vec3 feet() const { return feet_; }
    glm::vec3 center() const { return feet_ + up() * kCenterHeight; }
    glm::vec3 up() const { return surface(surface_).up; }
    SurfaceId surface_id() const { return surface_; }
    // Rotacao que leva o referencial de pe (+Y cima, -Z frente) para o mundo.
    glm::quat frame() const { return frame_; }
    glm::vec3 velocity() const { return velocity_; }
    glm::vec3 eye() const { return feet_ + up() * kEyeHeight; }
    // Gravidade agora (m/s2). Fora de uma troca do modo Queda, e -up() * kGravity.
    glm::vec3 gravity() const;
    bool gravity_changing() const { return gravity_t_ < 1.0f; }
    float horizontal_speed() const;
    bool grounded() const { return grounded_; }

    // Olhar: yaw gira sobre o "cima" do personagem, pitch inclina a cabeca.
    float yaw = glm::half_pi<float>();
    float pitch = 0.0f;

    // Quantas vezes o personagem caiu para fora e voltou.
    int respawn_count() const { return respawns_; }

private:
    void sync_character();
    void push_out_of_walls();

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
    // Gravidade interpolada do modo Queda.
    glm::vec3 gravity_from_{0.0f, -kGravity, 0.0f};
    float gravity_t_ = 1.0f;
    float gravity_time_ = 1.0f;
    bool awaiting_landing_ = false;
    std::optional<float> landing_;
    int crossed_stair_ = -1;  // escada ja avisada (StairMode::Report)
    int crossed_volume_ = -1; // volume de gravidade ja avisado (StairMode::Report)
    std::optional<SurfaceId> crossing_;
};

}  // namespace rel::game
