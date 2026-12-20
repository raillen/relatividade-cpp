// Quem decide quando a gravidade troca.
//
// Dois gatilhos:
//   - a escada: no meio dela a gravidade troca sozinha (Trigger::Auto);
//   - a tecla G (Trigger::Key, e tambem em qualquer modo): troca para o outro lado
//     da escada, se voce estiver no meio de uma, ou para a superficie que voce
//     esta olhando, como nas chaves de gravidade do Prey e no Manifold Garden.
//
// No modo Queda a troca tem um aviso antes (som que cresce e a cor da nova
// gravidade na borda da tela) e usa Player::fall_switch. Nos outros modos a troca
// e na hora, com Player::switch_gravity.
#pragma once

#include <glm/glm.hpp>

#include <optional>

#include "game/player.h"
#include "game/view.h"
#include "game/world.h"

namespace rel::game {

// A superficie (diferente de `current`) para onde o olhar `forward` aponta, se o
// angulo entre o olhar e a superficie for de no maximo 60 graus.
std::optional<SurfaceId> surface_in_view(SurfaceId current, const glm::vec3& forward);

class GravityDirector {
public:
    void reset() { pending_.reset(); }

    // Tecla G. `forward` e para onde a camera olha. Devolve true se uma troca comecou.
    bool request_key(const Player& player, const glm::vec3& forward, const ViewSettings& settings);

    // A escada avisou que o personagem passou do meio (Player com StairMode::Report).
    bool request_stair(SurfaceId to, const ViewSettings& settings);

    // Chame a cada passo fixo, depois de Player::step. Quando o aviso termina, troca.
    std::optional<GravitySwitch> update(float dt, Player& player, const ViewSettings& settings);

    // Como o Player deve tratar as escadas com estes ajustes.
    static StairMode stair_mode(const ViewSettings& settings, bool tour);

    bool pending() const { return pending_.has_value(); }
    SurfaceId target() const { return pending_ ? pending_->to : SurfaceId::Floor; }
    // 0 ao pedir a troca, 1 na hora da troca (para a cor na borda da tela).
    float cue_progress() const;
    // Segundos de aviso da troca que acabou de comecar (para o som), uma vez.
    std::optional<float> take_cue_started();

private:
    bool start(SurfaceId to, const ViewSettings& settings);

    struct Pending {
        SurfaceId to;
        float remaining;
        float total;
    };
    std::optional<Pending> pending_;
    std::optional<float> cue_started_;
};

}  // namespace rel::game
