#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "audio/Sounds.h"
#include "core/Random.h"

namespace ashwa {

/// Software mixer on an SDL audio device: pooled one-shot voices with stereo panning
/// and distance attenuation, plus volume-controlled loops. Degrades to silence if no
/// audio device is available.
class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool available() const { return device_ != 0; }

    void setListener(const glm::vec3& position, const glm::vec3& right);
    void play(Sfx sfx, float volume = 1.0f, float pitch = 1.0f);
    /// Positional one-shot with a little random pitch variation.
    void playAt(Sfx sfx, const glm::vec3& position, float volume = 1.0f, float pitchJitter = 0.08f);
    void setLoopVolume(Loop loop, float volume);
    void setMasterVolume(float volume) { master_.store(volume); }
    /// Swaps the music loop to a regional style (synthesized on first use, then cached).
    void setMusicStyle(MusicStyle style);
    /// Stops/starts the device (Android backgrounding).
    void setPaused(bool paused);

private:
    struct Voice {
        const std::vector<float>* samples = nullptr;
        double cursor = 0.0;
        float rate = 1.0f;
        float gainL = 0.0f;
        float gainR = 0.0f;
    };
    struct LoopState {
        std::vector<float> samples;
        std::size_t cursor = 0;
        std::atomic<float> target{0.0f};
        float current = 0.0f;
    };

    static void callback(void* userdata, std::uint8_t* stream, int len);
    void mix(float* out, int frames);
    void startVoice(Sfx sfx, float gainL, float gainR, float rate);

    std::uint32_t device_ = 0;
    std::array<std::vector<float>, 4> musicCache_;
    int musicStyle_ = -1;
    std::array<std::vector<float>, static_cast<std::size_t>(Sfx::Count)> sfx_;
    std::array<LoopState, static_cast<std::size_t>(Loop::Count)> loops_;
    std::array<Voice, 32> voices_;
    std::atomic<float> master_{0.8f};
    glm::vec3 listenerPos_{0.0f};
    glm::vec3 listenerRight_{1.0f, 0.0f, 0.0f};
    Random rng_{4242};
};

}  // namespace ashwa
