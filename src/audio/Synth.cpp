#include "audio/Synth.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "core/MathUtil.h"
#include "core/Random.h"

namespace ashwa::synth {
namespace {

constexpr float kDt = 1.0f / static_cast<float>(kSampleRate);

std::vector<float> buffer(float seconds) {
    return std::vector<float>(static_cast<std::size_t>(seconds * static_cast<float>(kSampleRate)), 0.0f);
}

float sawWave(float phase) { return 2.0f * (phase - std::floor(phase + 0.5f)); }
float triWave(float phase) { return 4.0f * std::abs(phase - std::floor(phase + 0.5f)) - 1.0f; }

/// One-pole low-pass filter.
struct LowPass {
    float y = 0.0f;
    float process(float x, float cutoffHz) {
        const float a = 1.0f - std::exp(-kTau * cutoffHz * kDt);
        y += a * (x - y);
        return y;
    }
};

/// Band-limited-ish voice shaping: low-pass then subtract a lower low-pass.
struct BandPass {
    LowPass hi, lo;
    float process(float x, float lowHz, float highHz) { return hi.process(x, highHz) - lo.process(x, lowHz); }
};

float attackDecay(float t, float attack, float decayTau) {
    return t < attack ? t / attack : std::exp(-(t - attack) / decayTau);
}

/// Attack / sustain / release envelope over a known duration.
float asr(float t, float duration, float attack, float release) {
    if (t < attack) return t / attack;
    if (t > duration - release) return std::max(0.0f, (duration - t) / release);
    return 1.0f;
}

void normalize(std::vector<float>& s, float peak = 0.9f) {
    float m = 0.0f;
    for (float v : s) m = std::max(m, std::abs(v));
    if (m > 0.0f) {
        for (float& v : s) v *= peak / m;
    }
}

/// Mixes `src` into `dst` starting at time `at` seconds.
void mixAt(std::vector<float>& dst, const std::vector<float>& src, float at, float gain = 1.0f) {
    const auto offset = static_cast<std::size_t>(at * static_cast<float>(kSampleRate));
    for (std::size_t i = 0; i < src.size() && offset + i < dst.size(); ++i) dst[offset + i] += src[i] * gain;
}

/// Crossfades the tail into the head so the buffer loops seamlessly.
std::vector<float> makeLoop(std::vector<float> s, float fadeSeconds) {
    const auto fade = static_cast<std::size_t>(fadeSeconds * static_cast<float>(kSampleRate));
    if (s.size() <= fade * 2) return s;
    const std::size_t n = s.size() - fade;
    for (std::size_t i = 0; i < fade; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(fade);
        s[i] = s[i] * t + s[n + i] * (1.0f - t);
    }
    s.resize(n);
    return s;
}

std::vector<float> bark() {
    Random rng(11);
    auto out = buffer(0.42f);
    for (float start : {0.0f, 0.2f}) {
        auto woof = buffer(0.2f);
        BandPass bp;
        float phase = 0.0f;
        for (std::size_t i = 0; i < woof.size(); ++i) {
            const float t = static_cast<float>(i) * kDt;
            const float f = 230.0f + 420.0f * std::exp(-t * 18.0f) + 90.0f * std::sin(kPi * std::min(t / 0.05f, 1.0f));
            phase += f * kDt;
            const float growl = 0.75f + 0.25f * std::sin(kTau * 68.0f * t);
            const float x = (0.7f * sawWave(phase) + 0.5f * rng.range(-1.0f, 1.0f)) * growl;
            woof[i] = bp.process(x, 260.0f, 2200.0f) * attackDecay(t, 0.006f, 0.055f);
        }
        mixAt(out, woof, start, start > 0.0f ? 0.8f : 1.0f);
    }
    normalize(out);
    return out;
}

std::vector<float> baa() {
    auto out = buffer(0.75f);
    BandPass bp;
    float phase = 0.0f;
    const float dur = 0.75f;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kDt;
        const float f = 310.0f - 40.0f * t + 22.0f * std::sin(kTau * 7.0f * t);
        phase += f * kDt;
        const float bleat = 0.6f + 0.4f * std::sin(kTau * 7.0f * t);
        out[i] = bp.process(sawWave(phase), 380.0f, 1700.0f) * bleat * asr(t, dur, 0.05f, 0.25f);
    }
    normalize(out, 0.8f);
    return out;
}

std::vector<float> moo() {
    const float dur = 1.4f;
    auto out = buffer(dur);
    LowPass lp, lp2;
    float phase = 0.0f;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kDt;
        const float u = t / dur;
        const float f = 118.0f + 22.0f * std::sin(kPi * std::min(u * 1.6f, 1.0f)) - 25.0f * u * u;
        phase += f * kDt;
        const float cutoff = 350.0f + 800.0f * std::sin(kPi * std::min(u * 1.3f, 1.0f));
        out[i] = lp2.process(lp.process(sawWave(phase), cutoff), cutoff * 1.4f) * asr(t, dur, 0.18f, 0.35f);
    }
    normalize(out, 0.85f);
    return out;
}




std::vector<float> foxYip() {
    const float dur = 0.3f;
    auto out = buffer(dur);
    BandPass bp;
    float phase = 0.0f;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kDt;
        const float u = t / dur;
        phase += (650.0f + 900.0f * std::sin(kPi * u)) * kDt;
        out[i] = bp.process(sawWave(phase), 500.0f, 3200.0f) * asr(t, dur, 0.01f, 0.12f);
    }
    normalize(out, 0.75f);
    return out;
}


std::vector<float> arpeggio(std::initializer_list<float> freqs, float step, float noteTau, float total,
                            bool triangle) {
    auto out = buffer(total);
    float at = 0.0f;
    for (float f : freqs) {
        auto note = buffer(total - at);
        for (std::size_t i = 0; i < note.size(); ++i) {
            const float t = static_cast<float>(i) * kDt;
            const float p = f * t;
            const float tone = triangle ? triWave(p) : std::sin(kTau * p) + 0.3f * std::sin(kTau * 2.0f * p);
            note[i] = tone * attackDecay(t, 0.005f, noteTau);
        }
        mixAt(out, note, at);
        at += step;
    }
    normalize(out, 0.6f);
    return out;
}

std::vector<float> noiseLoop(float seconds, float lowHz, float highHz, bool brownian, float modRate, std::uint64_t seed) {
    Random rng(seed);
    auto out = buffer(seconds + 0.5f);
    BandPass bp;
    float brown = 0.0f;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kDt;
        float x = rng.range(-1.0f, 1.0f);
        if (brownian) {
            brown = std::clamp(brown + x * 0.04f, -1.0f, 1.0f) * 0.998f;
            x = brown;
        }
        const float swell = modRate > 0.0f ? 0.6f + 0.4f * std::sin(kTau * modRate * t) : 1.0f;
        out[i] = bp.process(x, lowHz, highHz) * swell;
    }
    normalize(out, 0.7f);
    return makeLoop(std::move(out), 0.5f);
}



float midiHz(int note) { return 440.0f * std::pow(2.0f, static_cast<float>(note - 69) / 12.0f); }

/// Plucked string (Karplus-Strong flavoured additive) with optional pitch slide (meend).
void pluck(std::vector<float>& out, float at, float freq, float gain, float decay, float bendSemis = 0.0f,
           float brightness = 0.35f, float buzz = 0.0f) {
    auto note = buffer(decay * 4.0f);
    float phase = 0.0f;
    for (std::size_t i = 0; i < note.size(); ++i) {
        const float t = static_cast<float>(i) * kDt;
        const float bend = bendSemis * (1.0f - std::exp(-t * 18.0f));
        phase += freq * std::pow(2.0f, bend / 12.0f) * kDt;
        float tone = std::sin(kTau * phase) + brightness * std::sin(kTau * 2.0f * phase) +
                     brightness * 0.5f * std::sin(kTau * 3.0f * phase);
        if (buzz > 0.0f) tone += buzz * sawWave(phase * 2.0f) * std::exp(-t * 6.0f);  // sitar jawari buzz
        note[i] = tone * attackDecay(t, 0.003f, decay) * gain;
    }
    mixAt(out, note, at);
}

/// Long breathy tone (shakuhachi / bansuri) with vibrato.
void breathy(std::vector<float>& out, float at, float freq, float length, float gain, std::uint64_t seed) {
    Random rng(seed);
    auto note = buffer(length);
    LowPass air;
    float phase = 0.0f;
    for (std::size_t i = 0; i < note.size(); ++i) {
        const float t = static_cast<float>(i) * kDt;
        const float vib = 1.0f + 0.006f * std::sin(kTau * 5.0f * t) * std::min(1.0f, t * 2.0f);
        phase += freq * vib * kDt;
        const float tone = std::sin(kTau * phase) + 0.15f * std::sin(kTau * 2.0f * phase);
        const float noise = air.process(rng.range(-1.0f, 1.0f), freq * 2.0f) * 0.6f;
        note[i] = (tone + noise) * asr(t, length, 0.12f, length * 0.4f) * gain;
    }
    mixAt(out, note, at);
}

/// Indian village: tanpura drone (Sa-Pa), sitar-like plucks in raag Bhupali, tabla-ish taal.
std::vector<float> musicIndian() {
    constexpr float kBeat = 60.0f / 92.0f;
    constexpr int kBeats = 32;
    const float total = kBeat * kBeats;
    auto out = buffer(total + 2.0f);
    const int sa = 50;  // D3
    // Tanpura: cycle Pa Sa Sa Sa' with long buzzy decays.
    const int tanpura[4] = {sa + 7, sa + 12, sa + 12, sa};
    for (int i = 0; i < kBeats; ++i) {
        pluck(out, static_cast<float>(i) * kBeat, midiHz(tanpura[i % 4] - 12), 0.12f, 1.4f, 0.0f, 0.6f, 0.25f);
    }
    // Melody in Bhupali (S R G P D), with meend slides into notes.
    const int scale[] = {0, 2, 4, 7, 9, 12, 14, 16};
    Random rng(91);
    int idx = 2;
    for (int i = 0; i < kBeats * 2; ++i) {
        if (rng.chance(0.35f) && i % 4 != 0) continue;
        idx = std::clamp(idx + rng.rangeInt(-2, 2), 0, 7);
        const float bend = rng.chance(0.3f) ? -2.0f : 0.0f;
        pluck(out, static_cast<float>(i) * kBeat * 0.5f, midiHz(sa + 12 + scale[idx]) * (bend < 0 ? 1.12246f : 1.0f),
              0.18f, 0.5f, bend, 0.5f, 0.35f);
    }
    // Tabla: "dha" (bass with pitch bend) and "na" (bright ring) in keherwa-ish pattern.
    const char* pattern = "DdNnNdDn";
    for (int i = 0; i < kBeats * 2; ++i) {
        const char c = pattern[i % 8];
        const float at = static_cast<float>(i) * kBeat * 0.5f;
        if (c == 'D' || c == 'd') pluck(out, at, 90.0f, c == 'D' ? 0.35f : 0.2f, 0.18f, 3.0f, 0.1f);
        if (c == 'N' || c == 'n' || c == 'D') pluck(out, at, 520.0f, c == 'N' ? 0.12f : 0.07f, 0.09f, 0.0f, 0.8f);
    }
    const auto n = static_cast<std::size_t>(total * static_cast<float>(kSampleRate));
    for (std::size_t i = n; i < out.size(); ++i) out[i - n] += out[i];
    out.resize(n);
    normalize(out, 0.55f);
    return out;
}



std::vector<float> crickets() {
    Random rng(33);
    const float seconds = 6.0f;
    auto out = buffer(seconds + 0.5f);
    for (int c = 0; c < 9; ++c) {
        const float freq = rng.range(4200.0f, 5600.0f);
        const float rate = rng.range(2.5f, 4.5f);   // chirps per second
        const float pan = rng.range(0.3f, 1.0f);
        const float offset = rng.range(0.0f, 1.0f);
        for (std::size_t i = 0; i < out.size(); ++i) {
            const float t = static_cast<float>(i) * kDt;
            const float cycle = std::fmod(t * rate + offset, 1.0f);
            const float chirp = cycle < 0.18f ? std::sin(kPi * cycle / 0.18f) : 0.0f;
            const float pulses = 0.5f + 0.5f * std::sin(kTau * 45.0f * t);  // the wing "trill"
            out[i] += std::sin(kTau * freq * t) * chirp * pulses * 0.12f * pan;
        }
    }
    normalize(out, 0.5f);
    return makeLoop(std::move(out), 0.5f);
}

std::vector<float> birds() {
    Random rng(55);
    const float seconds = 9.0f;
    auto out = buffer(seconds + 0.5f);
    for (int b = 0; b < 14; ++b) {
        const float at = rng.range(0.0f, seconds);
        const float base = rng.range(2200.0f, 4200.0f);
        const int notes = rng.rangeInt(2, 5);
        for (int k = 0; k < notes; ++k) {
            auto tweet = buffer(0.09f);
            float phase = 0.0f;
            const float sweep = rng.range(-1600.0f, 1600.0f);
            for (std::size_t i = 0; i < tweet.size(); ++i) {
                const float t = static_cast<float>(i) * kDt;
                phase += (base + sweep * t / 0.09f) * kDt;
                tweet[i] = std::sin(kTau * phase) * std::sin(kPi * t / 0.09f) * 0.3f;
            }
            mixAt(out, tweet, at + static_cast<float>(k) * 0.12f);
        }
    }
    normalize(out, 0.45f);
    return makeLoop(std::move(out), 0.5f);
}




std::vector<float> landSound() {
    Random rng(3);
    const float dur = 0.16f;
    auto out = buffer(dur);
    LowPass lp;
    float phase = 0.0f;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kDt;
        phase += (120.0f - 300.0f * t) * kDt;
        out[i] = (std::sin(kTau * phase) * 0.7f + lp.process(rng.range(-1.0f, 1.0f), 900.0f) * 0.8f) *
                 attackDecay(t, 0.002f, 0.04f);
    }
    normalize(out, 0.6f);
    return out;
}


/// Hoof strike: a low thud with a surface-dependent noise layer.
std::vector<float> hoof(float thudHz, float noiseHz, float noiseGain, float crack, std::uint64_t seed) {
    Random rng(seed);
    const float dur = 0.22f;
    auto out = buffer(dur);
    LowPass body, grit, click;
    float phase = 0.0f;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kDt;
        phase += (thudHz * (1.0f + 1.5f * std::exp(-t * 60.0f))) * kDt;
        const float thud = std::sin(kTau * phase) * attackDecay(t, 0.002f, 0.035f);
        const float n = rng.range(-1.0f, 1.0f);
        const float soil = grit.process(n, noiseHz) * attackDecay(t, 0.003f, 0.06f) * noiseGain;
        const float k = (n - click.process(n, 2500.0f)) * attackDecay(t, 0.0005f, 0.008f) * crack;
        out[i] = body.process(thud, 600.0f) * 1.4f + soil * 2.0f + k;
    }
    normalize(out, 0.8f);
    return out;
}

/// Horse neigh: a high, vibrating whinny that starts strong and falls in pitch, with breath.
std::vector<float> neigh(float dur, float pitch, std::uint64_t seed) {
    Random rng(seed);
    auto out = buffer(dur);
    BandPass formant, formant2;
    LowPass breath;
    float phase = 0.0f;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kDt;
        const float u = t / dur;
        // rising onset, a long warbling middle, a falling nickering tail
        float f = pitch * (0.75f + 0.5f * std::sin(kPi * std::min(u * 3.0f, 1.0f)) * (1.0f - 0.55f * u));
        const float trillRate = 9.0f + 12.0f * u;
        f *= 1.0f + 0.07f * std::sin(kTau * trillRate * t) * std::min(1.0f, u * 4.0f);
        phase += f * kDt;
        const float amp = asr(t, dur, 0.04f, dur * 0.45f) * (0.7f + 0.3f * std::sin(kTau * trillRate * t));
        const float voice = sawWave(phase) * 0.8f + std::sin(kTau * phase * 2.0f) * 0.3f;
        const float shaped = formant.process(voice, 500.0f, 2400.0f) + 0.5f * formant2.process(voice, 1800.0f, 3800.0f);
        const float air = breath.process(rng.range(-1.0f, 1.0f), 3000.0f) * 0.25f * asr(t, dur, 0.02f, 0.3f);
        out[i] = (shaped + air) * amp;
    }
    normalize(out, 0.8f);
    return out;
}

/// Snort / blow: a short noisy burst through the nostrils.
std::vector<float> snort() {
    Random rng(29);
    const float dur = 0.5f;
    auto out = buffer(dur);
    BandPass bp;
    LowPass flutter;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kDt;
        const float lips = 0.6f + 0.4f * std::sin(kTau * 38.0f * t);
        const float n = rng.range(-1.0f, 1.0f);
        out[i] = (bp.process(n, 250.0f, 1800.0f) * lips + flutter.process(n, 120.0f) * 1.5f) * attackDecay(t, 0.02f, 0.13f);
    }
    normalize(out, 0.7f);
    return out;
}

/// Grass being torn and chewed: crunchy noise bursts.
std::vector<float> chew() {
    Random rng(41);
    const float dur = 0.9f;
    auto out = buffer(dur);
    for (int k = 0; k < 4; ++k) {
        auto bite = buffer(0.12f);
        BandPass bp;
        for (std::size_t i = 0; i < bite.size(); ++i) {
            const float t = static_cast<float>(i) * kDt;
            const float crackle = rng.chance(0.08f) ? rng.range(-1.0f, 1.0f) * 3.0f : rng.range(-0.4f, 0.4f);
            bite[i] = bp.process(crackle, 900.0f, 5000.0f) * attackDecay(t, 0.005f, 0.04f);
        }
        mixAt(out, bite, static_cast<float>(k) * 0.21f + rng.range(0.0f, 0.03f), k == 0 ? 1.0f : 0.7f);
    }
    normalize(out, 0.55f);
    return out;
}

std::vector<float> splash() {
    Random rng(51);
    const float dur = 0.6f;
    auto out = buffer(dur);
    BandPass bp;
    LowPass drops;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kDt;
        const float n = rng.range(-1.0f, 1.0f);
        const float bubble = rng.chance(0.002f) ? 1.0f : 0.0f;
        out[i] = bp.process(n, 400.0f, 4500.0f) * attackDecay(t, 0.01f, 0.12f) + drops.process(bubble, 1500.0f) * 6.0f * std::exp(-t * 3.0f);
    }
    normalize(out, 0.6f);
    return out;
}

std::vector<float> wingFlaps() {
    Random rng(61);
    const float dur = 0.8f;
    auto out = buffer(dur);
    BandPass bp;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kDt;
        const float beat = std::pow(std::max(0.0f, std::sin(kTau * 11.0f * t)), 4.0f);
        out[i] = bp.process(rng.range(-1.0f, 1.0f), 300.0f, 2500.0f) * beat * asr(t, dur, 0.01f, 0.4f);
    }
    normalize(out, 0.5f);
    return out;
}

std::vector<float> chirp() {
    Random rng(71);
    auto out = buffer(0.35f);
    for (int k = 0; k < 3; ++k) {
        auto tweet = buffer(0.07f);
        float phase = 0.0f;
        const float base = rng.range(3000.0f, 4200.0f);
        for (std::size_t i = 0; i < tweet.size(); ++i) {
            const float t = static_cast<float>(i) * kDt;
            phase += (base + 1400.0f * std::sin(kPi * t / 0.07f)) * kDt;
            tweet[i] = std::sin(kTau * phase) * std::sin(kPi * t / 0.07f);
        }
        mixAt(out, tweet, static_cast<float>(k) * 0.1f);
    }
    normalize(out, 0.45f);
    return out;
}

/// Night music: bansuri over a soft tanpura drone in raag Yaman-ish phrases.
std::vector<float> musicNight() {
    constexpr float kBeat = 60.0f / 60.0f;
    constexpr int kBeats = 32;
    const float total = kBeat * kBeats;
    auto out = buffer(total + 4.0f);
    const int sa = 50;
    const int tanpura[4] = {sa + 7, sa + 12, sa + 12, sa};
    for (int i = 0; i < kBeats; ++i) pluck(out, static_cast<float>(i) * kBeat, midiHz(tanpura[i % 4] - 12), 0.10f, 2.0f, 0.0f, 0.6f, 0.2f);
    const int phrase[] = {12, 11, 9, 7, 9, 11, 12, 14, 12, 9, 7, 6, 4, 2, 4, 0};
    float at = 1.0f;
    Random rng(17);
    for (int i = 0; i < 16 && at < total - 2.0f; ++i) {
        const float len = (i % 4 == 3) ? 2.6f : rng.range(0.7f, 1.4f);
        breathy(out, at, midiHz(sa + 12 + phrase[i]), len, 0.16f, static_cast<std::uint64_t>(i + 5));
        at += len * 0.9f + ((i % 4 == 3) ? 1.0f : 0.0f);
    }
    const auto n = static_cast<std::size_t>(total * static_cast<float>(kSampleRate));
    for (std::size_t i = n; i < out.size(); ++i) out[i - n] += out[i];
    out.resize(n);
    normalize(out, 0.5f);
    return out;
}

std::vector<float> waterLap() {
    Random rng(81);
    const float seconds = 6.0f;
    auto out = buffer(seconds + 0.5f);
    BandPass bp;
    LowPass lp;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kDt;
        const float swell = 0.5f + 0.5f * std::sin(kTau * 0.45f * t) * std::sin(kTau * 0.13f * t + 1.0f);
        const float bubble = rng.chance(0.0008f) ? 1.0f : 0.0f;
        out[i] = bp.process(rng.range(-1.0f, 1.0f), 150.0f, 1200.0f) * swell + lp.process(bubble, 900.0f) * 4.0f;
    }
    normalize(out, 0.5f);
    return makeLoop(std::move(out), 0.5f);
}

}  // namespace

std::vector<float> generate(Sfx sfx) {
    switch (sfx) {
        case Sfx::HoofGrass: return hoof(95.0f, 700.0f, 0.5f, 0.05f, 1);
        case Sfx::HoofDirt: return hoof(110.0f, 1500.0f, 0.7f, 0.2f, 2);
        case Sfx::HoofStone: return hoof(160.0f, 3000.0f, 0.3f, 1.2f, 3);
        case Sfx::Neigh: return neigh(1.5f, 620.0f, 7);
        case Sfx::Whinny: return neigh(0.9f, 760.0f, 8);
        case Sfx::Snort: return snort();
        case Sfx::Chew: return chew();
        case Sfx::Splash: return splash();
        case Sfx::Bark: return bark();
        case Sfx::Baa: return baa();
        case Sfx::Moo: return moo();
        case Sfx::FoxYip: return foxYip();
        case Sfx::BirdFlap: return wingFlaps();
        case Sfx::Chirp: return chirp();
        case Sfx::Chime: return arpeggio({523.25f, 659.25f, 783.99f}, 0.07f, 0.25f, 0.8f, false);
        case Sfx::Discover: return arpeggio({392.0f, 523.25f, 659.25f, 783.99f, 1046.5f}, 0.11f, 0.5f, 1.6f, true);
        case Sfx::Treat: return arpeggio({659.25f, 783.99f, 987.77f, 1318.5f}, 0.06f, 0.3f, 0.9f, false);
        case Sfx::Land: return landSound();
        case Sfx::Click: return arpeggio({880.0f}, 0.0f, 0.04f, 0.1f, false);
        case Sfx::Count: break;
    }
    return {};
}

std::vector<float> generateMusic(MusicStyle style) {
    return style == MusicStyle::Night ? musicNight() : musicIndian();
}

std::vector<float> generate(Loop loop) {
    switch (loop) {
        case Loop::Music: return musicIndian();
        case Loop::Crickets: return crickets();
        case Loop::Birds: return birds();
        case Loop::Wind: return noiseLoop(8.0f, 60.0f, 500.0f, true, 0.25f, 3);
        case Loop::Water: return waterLap();
        case Loop::Count: break;
    }
    return {};
}

}  // namespace ashwa::synth
