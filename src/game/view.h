// Camera do personagem: primeira ou terceira pessoa, e os tres jeitos de girar
// a camera quando a gravidade troca (os mesmos do prototipo web):
//   Giro      a camera gira ate o novo "baixo" no tempo e na curva escolhidos.
//   Continuo  a camera inclina aos poucos enquanto o personagem sobe a escada.
//   Corte     a tela escurece por um instante e volta ja no novo "baixo".
//   Queda     como no Prey de 2006: a gravidade muda aos poucos, o corpo cai ate
//             a nova superficie e a camera gira separada durante a queda, com um
//             pequeno atraso, guardando o ponto para onde voce olha.
// Tambem calcula a vinheta (escurece as bordas durante o giro), o balanco da
// cabeca e quando perguntar "quanto esse giro te deixou tonto?".
#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <optional>
#include <string>

#include "game/player.h"
#include "game/world.h"

namespace rel::game {

enum class TurnMode : int { Smooth = 0, Continuous = 1, Cut = 2, Fall = 3 };
// Prey: sin(0 -> 60 -> 90 graus), a curva do hhCameraInterpolator do Prey (87% na metade do tempo).
enum class Ease : int { InOut = 0, Out = 1, Linear = 2, Prey = 3 };
enum class Trigger : int { Auto = 0, Key = 1 };

const char* turn_mode_name(TurnMode mode);  // "Giro", "Contínuo", "Corte", "Queda"
const char* ease_name(Ease ease);           // "acelera e freia", "começa rápido", "constante", "Prey"
float apply_ease(Ease ease, float t);

// Ajustes que o jogador mexe no painel. Valores padrao iguais aos do prototipo.
struct ViewSettings {
    int person = 1;           // 1 ou 3
    float fov = 75.0f;        // graus, vertical
    float distance = 4.5f;    // distancia da camera na 3a pessoa
    float sensitivity = 1.0f;
    bool invert_y = false;
    bool head_bob = false;
    bool center_dot = true;
    bool nose = false;        // nariz virtual (so 1a pessoa)
    int mode = 0;             // TurnMode
    float duration = 0.6f;    // segundos do giro (modo Giro)
    int ease = 0;             // Ease
    float horizon = 0.1f;     // suavizacao do horizonte (s); 0 desliga
    float vignette = 0.5f;    // forca da vinheta no giro
    bool color_by_gravity = true;
    int trigger = 0;          // Trigger: troca automatica no meio da escada ou so pela tecla G

    // Modo Queda (valores iniciais da tabela "Parametros para testar" do estudo).
    float fall_gravity = 1.0f;   // s para a gravidade ir do vetor velho ao novo
    float fall_delay = 0.1f;     // s de atraso antes de a camera comecar a girar
    float fall_duration = 0.77f; // s do giro da camera
    int fall_ease = 3;           // Ease da camera (padrao: Prey)
    bool fall_pivot_eye = true;  // pivo no olho (o olho nao anda em arco)
    bool fall_keep_look = true;  // continua olhando para o mesmo ponto
    bool fall_zero_velocity = true;
    float fall_cue = 0.4f;       // s de aviso (som e cor) antes da troca

    TurnMode turn_mode() const { return static_cast<TurnMode>(mode); }
    Ease ease_curve() const { return static_cast<Ease>(ease); }
    Trigger trigger_mode() const { return static_cast<Trigger>(trigger); }
    FallSettings fall_settings() const {
        return {fall_gravity, fall_zero_velocity, fall_pivot_eye, fall_keep_look};
    }
};

// Le e grava os ajustes como texto "chave=valor", um por linha.
std::string settings_to_text(const ViewSettings& s);
ViewSettings settings_from_text(const std::string& text);

struct ViewResult {
    glm::vec3 eye{0.0f};
    glm::vec3 forward{0.0f, 0.0f, -1.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    float fov = 75.0f;
    float vignette = 0.0f;   // 0..1, opacidade da vinheta
    float fade = 0.0f;       // 0..1, tela preta do modo Corte
    bool show_hero = false;  // 3a pessoa: desenha o personagem
    glm::mat4 hero{1.0f};    // transformacao do personagem (pes na origem)
    float limb_swing = 0.0f;
};

struct RatingRequest {
    SurfaceId from, to;
};

class CameraRig {
public:
    // Encaixa a camera no referencial do personagem, sem giro.
    void reset(const Player& player);

    // Avisa que a gravidade trocou (chame logo depois de Player::step).
    void on_gravity_switch(const GravitySwitch& sw, const ViewSettings& settings);

    // Depois de uma troca do modo Queda, o corpo tocou o chao: a camera desce uns centimetros e volta.
    void on_landing(float impact_speed);

    // Avanca a camera `dt` segundos. `time` e o relogio do jogo (balanco das pernas).
    ViewResult update(float dt, float time, const Player& player, const Room& room, const ViewSettings& settings);

    // Quando um giro termina e a camera para, pede a nota de tontura uma vez.
    std::optional<RatingRequest> take_rating_request();

    // Para os testes e o painel.
    glm::quat visual_frame() const { return visual_; }
    glm::quat camera_frame() const { return camera_; }
    bool turning() const { return active_ || cut_ > 0.0f; }
    float angular_speed() const { return angular_speed_; }

private:
    glm::quat target_frame(const Player& player, const Room& room, const ViewSettings& settings) const;
    void start_fall_turn(const GravitySwitch& sw);

    glm::quat visual_{1, 0, 0, 0};  // referencial do corpo na tela (gira suave)
    glm::quat camera_{1, 0, 0, 0};  // o mesmo, com o horizonte suavizado
    glm::quat from_{1, 0, 0, 0};
    glm::quat previous_{1, 0, 0, 0};
    float t_ = 1.0f;
    bool active_ = false;
    float cut_ = 0.0f;
    // Correcao de posicao: se o corpo foi empurrado na troca, a camera desliza ate ele.
    glm::vec3 correction_{0.0f}, correction0_{0.0f};
    float correction_t_ = 1.0f, correction_duration_ = 0.3f;
    float angular_speed_ = 0.0f;
    float vignette_ = 0.0f;
    float bob_phase_ = 0.0f;
    std::optional<RatingRequest> pending_;
    float since_switch_ = 0.0f;
    std::optional<RatingRequest> ready_;

    // Modo Queda.
    bool fall_turn_ = false;      // o giro em andamento e do modo Queda
    float fall_elapsed_ = 0.0f;
    glm::vec3 head_up_{0, 1, 0};  // "cima" da cabeca (posicao do olho), gira junto com a camera
    glm::vec3 head_from_{0, 1, 0};
    glm::vec3 fall_hint_{0, 0, -1};  // direcao do olhar na troca (eixo do giro de 180 graus)
    glm::quat hero_{1, 0, 0, 0};  // orientacao desenhada do personagem
    glm::quat hero_from_{1, 0, 0, 0};
    glm::vec3 eye_correction_{0.0f}, eye_correction0_{0.0f};
    float dip_t_ = 1.0f, dip_amount_ = 0.0f;
};

}  // namespace rel::game
