// O teste que importa para o Relatividade: quando a gravidade vira de cabeca
// para baixo, um som que estava a direita tem que passar a soar a esquerda.

#include <doctest/doctest.h>

#include <cmath>
#include <vector>

#include "audio.h"

namespace {

struct Balance {
    double left = 0.0;
    double right = 0.0;
};

// Mistura um trecho (descartando o comeco, para a suavizacao de ganho assentar)
// e mede a energia de cada canal.
Balance measure(rel::Audio& audio) {
    std::vector<float> warmup(4800 * 2), block(4800 * 2);
    audio.read_frames(warmup.data(), 4800);
    audio.read_frames(block.data(), 4800);
    Balance b;
    for (std::size_t i = 0; i < 4800; ++i) {
        b.left += block[i * 2] * block[i * 2];
        b.right += block[i * 2 + 1] * block[i * 2 + 1];
    }
    return b;
}

}  // namespace

TEST_CASE("som a direita troca de lado quando a gravidade vira de cabeca para baixo") {
    rel::Audio audio;
    REQUIRE(audio.init({/*no_device=*/true, 48000}));
    // Periodo longo: so o primeiro toque do sino entra nas medidas.
    REQUIRE(audio.add_chime_emitter({6.0f, 0.0f, 0.0f}, 440.0f, 10.0f, 1.0f));

    SUBCASE("gravidade normal: ouvinte olha para -Z, cima +Y, som em +X fica a direita") {
        audio.set_listener({0, 0, 0}, {0, 0, -1}, {0, 1, 0});
        const Balance b = measure(audio);
        CHECK(b.right > b.left * 2.0);
    }
    SUBCASE("teto: mesmo olhar, cima -Y, o mesmo som fica a esquerda") {
        audio.set_listener({0, 0, 0}, {0, 0, -1}, {0, -1, 0});
        const Balance b = measure(audio);
        CHECK(b.left > b.right * 2.0);
    }
}

TEST_CASE("audio sem dispositivo informa o estado") {
    rel::Audio audio;
    REQUIRE(audio.init({true, 48000}));
    CHECK(audio.active());
    CHECK(audio.backend_name() == "sem dispositivo");
}

TEST_CASE("modo Queda: aviso de troca e baque do pouso fazem som; sem impacto, silencio") {
    rel::Audio audio;
    REQUIRE(audio.init({true, 48000}));
    std::vector<float> block(4800 * 2);
    const auto energy = [&] {
        audio.read_frames(block.data(), 4800);
        double e = 0.0;
        for (float v : block) e += static_cast<double>(v) * v;
        return e;
    };
    CHECK(energy() < 1e-9);
    audio.play_landing(0.2f);  // pouso quase parado: nao toca
    CHECK(energy() < 1e-9);
    audio.play_switch_cue(0.4f);
    CHECK(energy() > 1.0);
    audio.read_frames(block.data(), 4800);
    audio.read_frames(block.data(), 4800);
    audio.read_frames(block.data(), 4800);  // 0,4 s depois o aviso acabou
    CHECK(energy() < 1e-6);
    audio.play_landing(9.0f);
    CHECK(energy() > 1.0);
}
