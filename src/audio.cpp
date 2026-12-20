#include "audio.h"

#include <miniaudio.h>

#include <cmath>
#include <cstdint>
#include <list>
#include <vector>

namespace rel {

namespace {

// Uma fonte sonora: o PCM do sino, o buffer que o miniaudio le, e o som 3D.
// Fica num std::list para os enderecos nao mudarem (o miniaudio guarda ponteiros).
struct Emitter {
    std::vector<float> pcm;
    ma_audio_buffer buffer{};
    ma_sound sound{};
    bool buffer_ok = false;
    bool sound_ok = false;
};

std::vector<float> make_chime(unsigned sample_rate, float frequency, float period_seconds) {
    const auto frames = static_cast<std::size_t>(sample_rate * period_seconds);
    std::vector<float> pcm(frames, 0.0f);
    const float two_pi = 6.2831853f;
    for (std::size_t i = 0; i < frames; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sample_rate);
        const float envelope = std::exp(-t * 6.0f) * std::fmin(1.0f, t * 200.0f);  // ataque rapido, cai suave
        // Fundamental + uma harmonica inarmonica: soa como um sino pequeno.
        pcm[i] = envelope * (0.7f * std::sin(two_pi * frequency * t) + 0.3f * std::sin(two_pi * frequency * 2.76f * t));
    }
    return pcm;
}

constexpr float kCueLength = 0.6f;  // o aviso mais longo do painel

// Aviso de troca: um tom que sobe de 280 para 840 Hz e cresce ate cortar de repente.
std::vector<float> make_cue(unsigned sample_rate) {
    const auto frames = static_cast<std::size_t>(sample_rate * kCueLength);
    std::vector<float> pcm(frames, 0.0f);
    const float two_pi = 6.2831853f;
    float phase = 0.0f;
    for (std::size_t i = 0; i < frames; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sample_rate);
        const float x = t / kCueLength;
        const float freq = 280.0f * std::pow(3.0f, x);
        phase += two_pi * freq / static_cast<float>(sample_rate);
        const float envelope = 0.15f + 0.85f * x * x;
        const float tail = std::fmin(1.0f, (kCueLength - t) * 300.0f);  // corte sem estalo
        pcm[i] = 0.45f * envelope * tail * (0.8f * std::sin(phase) + 0.2f * std::sin(2.0f * phase));
    }
    return pcm;
}

// Baque do pouso: um grave curto (55 Hz caindo) com um pouco de ruido no ataque.
std::vector<float> make_thump(unsigned sample_rate) {
    const auto frames = static_cast<std::size_t>(sample_rate * 0.35f);
    std::vector<float> pcm(frames, 0.0f);
    const float two_pi = 6.2831853f;
    uint32_t noise = 12345u;
    float phase = 0.0f;
    for (std::size_t i = 0; i < frames; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sample_rate);
        phase += two_pi * (40.0f + 50.0f * std::exp(-t * 20.0f)) / static_cast<float>(sample_rate);
        noise = noise * 1664525u + 1013904223u;
        const float n = static_cast<float>(noise >> 8) / 8388608.0f - 1.0f;
        const float attack = std::fmin(1.0f, t * 800.0f);
        pcm[i] = attack * (0.9f * std::exp(-t * 14.0f) * std::sin(phase) + 0.35f * std::exp(-t * 60.0f) * n);
    }
    return pcm;
}

}  // namespace

struct Audio::Impl {
    ma_engine engine{};
    bool engine_ok = false;
    unsigned sample_rate = 48000;
    std::list<Emitter> emitters;
    Emitter* cue = nullptr;
    Emitter* thump = nullptr;

    // Um som de uma vez so, sem posicao (fica parado ate alguem chamar play).
    Emitter* add_one_shot(std::vector<float> pcm) {
        Emitter& e = emitters.emplace_back();
        e.pcm = std::move(pcm);
        ma_audio_buffer_config config = ma_audio_buffer_config_init(ma_format_f32, 1, e.pcm.size(), e.pcm.data(), nullptr);
        if (ma_audio_buffer_init(&config, &e.buffer) != MA_SUCCESS) return nullptr;
        e.buffer_ok = true;
        if (ma_sound_init_from_data_source(&engine, &e.buffer, 0, nullptr, &e.sound) != MA_SUCCESS) return nullptr;
        e.sound_ok = true;
        ma_sound_set_spatialization_enabled(&e.sound, MA_FALSE);
        return &e;
    }

    void play(Emitter* e, float start_seconds, float volume) {
        if (!e) return;
        ma_sound_stop(&e->sound);
        ma_sound_seek_to_pcm_frame(&e->sound, static_cast<ma_uint64>(start_seconds * static_cast<float>(sample_rate)));
        ma_sound_set_volume(&e->sound, volume);
        ma_sound_start(&e->sound);
    }

    ~Impl() {
        for (Emitter& e : emitters) {
            if (e.sound_ok) ma_sound_uninit(&e.sound);
            if (e.buffer_ok) ma_audio_buffer_uninit(&e.buffer);
        }
        emitters.clear();
        if (engine_ok) ma_engine_uninit(&engine);
    }
};

Audio::Audio() = default;
Audio::~Audio() { shutdown(); }

bool Audio::init(const Options& options) {
    impl_ = std::make_unique<Impl>();
    ma_engine_config config = ma_engine_config_init();
    config.noDevice = options.no_device ? MA_TRUE : MA_FALSE;
    config.channels = 2;
    config.sampleRate = options.sample_rate;
    config.listenerCount = 1;
    if (ma_engine_init(&config, &impl_->engine) != MA_SUCCESS) {
        impl_.reset();
        return false;
    }
    impl_->engine_ok = true;
    impl_->sample_rate = ma_engine_get_sample_rate(&impl_->engine);
    impl_->cue = impl_->add_one_shot(make_cue(impl_->sample_rate));
    impl_->thump = impl_->add_one_shot(make_thump(impl_->sample_rate));
    return true;
}

void Audio::shutdown() { impl_.reset(); }

bool Audio::active() const { return impl_ != nullptr; }

std::string Audio::backend_name() const {
    if (!impl_) return "desligado";
    ma_device* device = ma_engine_get_device(&impl_->engine);
    if (!device) return "sem dispositivo";
    return ma_get_backend_name(device->pContext->backend);
}

bool Audio::add_chime_emitter(const glm::vec3& position, float frequency_hz, float period_seconds, float volume) {
    if (!impl_) return false;
    Emitter& e = impl_->emitters.emplace_back();
    e.pcm = make_chime(impl_->sample_rate, frequency_hz, period_seconds);

    ma_audio_buffer_config buffer_config =
        ma_audio_buffer_config_init(ma_format_f32, 1, e.pcm.size(), e.pcm.data(), nullptr);
    if (ma_audio_buffer_init(&buffer_config, &e.buffer) != MA_SUCCESS) return false;
    e.buffer_ok = true;

    if (ma_sound_init_from_data_source(&impl_->engine, &e.buffer, 0, nullptr, &e.sound) != MA_SUCCESS) return false;
    e.sound_ok = true;

    ma_sound_set_looping(&e.sound, MA_TRUE);
    ma_sound_set_spatialization_enabled(&e.sound, MA_TRUE);
    ma_sound_set_positioning(&e.sound, ma_positioning_absolute);
    ma_sound_set_position(&e.sound, position.x, position.y, position.z);
    ma_sound_set_attenuation_model(&e.sound, ma_attenuation_model_inverse);
    ma_sound_set_min_distance(&e.sound, 4.0f);
    ma_sound_set_max_distance(&e.sound, 200.0f);
    ma_sound_set_doppler_factor(&e.sound, 0.0f);  // camera gira rapido; doppler aqui so atrapalha
    ma_sound_set_volume(&e.sound, volume);
    return ma_sound_start(&e.sound) == MA_SUCCESS;
}

void Audio::play_switch_cue(float seconds) {
    if (!impl_ || seconds <= 0.0f) return;
    // Comeca no meio do som para ele acabar na hora da troca.
    impl_->play(impl_->cue, std::fmax(0.0f, kCueLength - seconds), 0.8f);
}

void Audio::play_landing(float impact_speed) {
    if (!impl_ || impact_speed < 1.0f) return;
    impl_->play(impl_->thump, 0.0f, std::fmin(1.0f, 0.25f + impact_speed / 16.0f));
}

void Audio::set_listener(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up) {
    if (!impl_) return;
    const glm::vec3 f = glm::normalize(forward);
    const glm::vec3 u = glm::normalize(up);
    ma_engine_listener_set_position(&impl_->engine, 0, position.x, position.y, position.z);
    ma_engine_listener_set_direction(&impl_->engine, 0, f.x, f.y, f.z);
    ma_engine_listener_set_world_up(&impl_->engine, 0, u.x, u.y, u.z);
}

std::size_t Audio::read_frames(float* interleaved_stereo, std::size_t frames) {
    if (!impl_) return 0;
    ma_uint64 read = 0;
    ma_engine_read_pcm_frames(&impl_->engine, interleaved_stereo, frames, &read);
    return static_cast<std::size_t>(read);
}

}  // namespace rel
