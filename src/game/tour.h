// Passeio automatico (tecla P): o personagem segue uma rota pelas quatro
// superficies e passa pelas quatro escadas. Serve para assistir aos giros sem
// jogar e para os testes conferirem a fisica e a troca de gravidade.
#pragma once

#include "game/player.h"

namespace rel::game {

class Tour {
public:
    void reset() {
        index_ = 0;
        best_ = 1e9f;
        stuck_ = 0.0f;
    }

    // Decide a entrada do passo e ajusta o olhar do personagem.
    // `first_person` muda so a inclinacao da cabeca.
    PlayerInput input(Player& player, float dt, bool first_person);

    int waypoint() const { return index_; }
    int laps() const { return laps_; }

private:
    int index_ = 0;
    int laps_ = 0;
    float best_ = 1e9f;
    float stuck_ = 0.0f;
};

}  // namespace rel::game
