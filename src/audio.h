// Audio espacial com miniaudio.
//
// O ouvinte acompanha a camera: posicao, para onde olha e qual e o "cima".
// O "cima" e o ponto importante neste jogo: quando a gravidade gira, esquerda
// e direita do som tem que girar junto. Por isso set_listener recebe o vetor up.
#pragma once

#include <glm/glm.hpp>

#include <cstddef>
#include <memory>
#include <string>

namespace rel {

class Audio {
public:
    struct Options {
        // Sem dispositivo: o som so e misturado quando alguem chama read_frames().
        // Usado nos testes e em maquinas sem placa de som.
        bool no_device = false;
        unsigned sample_rate = 48000;
    };

    Audio();
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    bool init(const Options& options);
    void shutdown();
    bool active() const;

    // Nome do backend de audio em uso (ex.: "PulseAudio", "Null").
    std::string backend_name() const;

    // Uma fonte que toca um sino curto a cada `period_seconds`, num ponto do mundo.
    // Serve de exemplo ate o jogo ter arquivos de som de verdade.
    bool add_chime_emitter(const glm::vec3& position, float frequency_hz, float period_seconds, float volume);

    // Sons do modo Queda, sem posicao no mundo (tocam "dentro da cabeca"):
    // aviso de troca, um tom que sobe e termina exatamente depois de `seconds` segundos,
    // e o baque do pouso, mais forte quanto maior a velocidade do impacto (m/s).
    void play_switch_cue(float seconds);
    void play_landing(float impact_speed);

    // Atualiza o ouvinte. `forward` e `up` nao precisam estar normalizados.
    void set_listener(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up);

    // So com no_device: mistura e devolve `frames` quadros estereo intercalados (L, R, L, R...).
    std::size_t read_frames(float* interleaved_stereo, std::size_t frames);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace rel
