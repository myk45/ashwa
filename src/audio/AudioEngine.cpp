#include "audio/AudioEngine.h"

#include <algorithm>
#include <cmath>

#include <SDL.h>

#include "audio/Synth.h"
#include "core/Log.h"

namespace ashwa {

AudioEngine::AudioEngine() {
    for (std::size_t i = 0; i < sfx_.size(); ++i) sfx_[i] = synth::generate(static_cast<Sfx>(i));
    for (std::size_t i = 0; i < loops_.size(); ++i) loops_[i].samples = synth::generate(static_cast<Loop>(i));

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        log::warn("audio disabled: {}", SDL_GetError());
        return;
    }
    SDL_AudioSpec want{};
    want.freq = synth::kSampleRate;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = &AudioEngine::callback;
    want.userdata = this;
    SDL_AudioSpec have{};
    device_ = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (device_ == 0) {
        log::warn("audio disabled: {}", SDL_GetError());
        return;
    }
    SDL_PauseAudioDevice(device_, 0);
    log::info("audio: {} Hz, {} channels", have.freq, static_cast<int>(have.channels));
}

AudioEngine::~AudioEngine() {
    if (device_ != 0) SDL_CloseAudioDevice(device_);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void AudioEngine::setListener(const glm::vec3& position, const glm::vec3& right) {
    listenerPos_ = position;
    listenerRight_ = right;
}

void AudioEngine::startVoice(Sfx sfx, float gainL, float gainR, float rate) {
    if (device_ == 0) return;
    SDL_LockAudioDevice(device_);
    // Reuse a free voice, else steal the one closest to finishing.
    Voice* slot = nullptr;
    double bestProgress = -1.0;
    for (Voice& v : voices_) {
        if (!v.samples) {
            slot = &v;
            break;
        }
        const double progress = v.cursor / static_cast<double>(v.samples->size());
        if (progress > bestProgress) {
            bestProgress = progress;
            slot = &v;
        }
    }
    *slot = {&sfx_[static_cast<std::size_t>(sfx)], 0.0, rate, gainL, gainR};
    SDL_UnlockAudioDevice(device_);
}

void AudioEngine::play(Sfx sfx, float volume, float pitch) { startVoice(sfx, volume, volume, pitch); }

void AudioEngine::playAt(Sfx sfx, const glm::vec3& position, float volume, float pitchJitter) {
    const glm::vec3 toSource = position - listenerPos_;
    const float dist = glm::length(toSource);
    const float attenuation = 1.0f / (1.0f + 0.06f * dist + 0.004f * dist * dist);
    if (attenuation * volume < 0.02f) return;
    const float pan = dist > 0.01f ? glm::dot(toSource / dist, listenerRight_) : 0.0f;  // -1 left .. 1 right
    const float angle = (pan + 1.0f) * 0.25f * 3.14159265f;
    const float pitch = 1.0f + rng_.range(-pitchJitter, pitchJitter);
    startVoice(sfx, std::cos(angle) * 1.41f * attenuation * volume, std::sin(angle) * 1.41f * attenuation * volume,
               pitch);
}

void AudioEngine::setMusicStyle(MusicStyle style) {
    const int index = static_cast<int>(style);
    if (index == musicStyle_) return;
    auto& cached = musicCache_[static_cast<std::size_t>(index)];
    if (cached.empty()) cached = synth::generateMusic(style);
    if (device_ != 0) SDL_LockAudioDevice(device_);
    LoopState& music = loops_[static_cast<std::size_t>(Loop::Music)];
    music.samples = cached;
    music.cursor = 0;
    if (device_ != 0) SDL_UnlockAudioDevice(device_);
    musicStyle_ = index;
}

void AudioEngine::setPaused(bool paused) {
    if (device_ != 0) SDL_PauseAudioDevice(device_, paused ? 1 : 0);
}

void AudioEngine::setLoopVolume(Loop loop, float volume) { loops_[static_cast<std::size_t>(loop)].target.store(volume); }

void AudioEngine::callback(void* userdata, std::uint8_t* stream, int len) {
    auto* self = static_cast<AudioEngine*>(userdata);
    self->mix(reinterpret_cast<float*>(stream), len / static_cast<int>(2 * sizeof(float)));
}

void AudioEngine::mix(float* out, int frames) {
    std::fill(out, out + frames * 2, 0.0f);

    for (Voice& v : voices_) {
        if (!v.samples) continue;
        const std::vector<float>& s = *v.samples;
        for (int f = 0; f < frames; ++f) {
            const auto i = static_cast<std::size_t>(v.cursor);
            if (i + 1 >= s.size()) {
                v.samples = nullptr;
                break;
            }
            const float frac = static_cast<float>(v.cursor - static_cast<double>(i));
            const float sample = s[i] + (s[i + 1] - s[i]) * frac;
            out[f * 2] += sample * v.gainL;
            out[f * 2 + 1] += sample * v.gainR;
            v.cursor += v.rate;
        }
    }

    const float smoothing = 1.0f - std::exp(-1.0f / (0.25f * static_cast<float>(synth::kSampleRate)));
    for (LoopState& loop : loops_) {
        if (loop.samples.empty()) continue;
        const float target = loop.target.load();
        if (target <= 0.0f && loop.current < 1e-4f) continue;
        for (int f = 0; f < frames; ++f) {
            loop.current += (target - loop.current) * smoothing;
            const float sample = loop.samples[loop.cursor] * loop.current;
            out[f * 2] += sample;
            out[f * 2 + 1] += sample;
            if (++loop.cursor >= loop.samples.size()) loop.cursor = 0;
        }
    }

    const float master = master_.load();
    for (int i = 0; i < frames * 2; ++i) out[i] = std::tanh(out[i] * master);  // soft clip
}

}  // namespace ashwa
