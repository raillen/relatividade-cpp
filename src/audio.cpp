#include "audio.h"

#include <miniaudio.h>

#include <cmath>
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

}  // namespace

struct Audio::Impl {
    ma_engine engine{};
    bool engine_ok = false;
    unsigned sample_rate = 48000;
    std::list<Emitter> emitters;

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
