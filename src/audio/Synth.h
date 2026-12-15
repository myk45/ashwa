#pragma once

#include <vector>

#include "audio/Sounds.h"

namespace ashwa::synth {

inline constexpr int kSampleRate = 44100;

/// Procedurally generates a mono sample buffer in [-1, 1] for each sound.
std::vector<float> generate(Sfx sfx);
/// Loops; Loop::Music uses the Classic style (see generateMusic).
std::vector<float> generate(Loop loop);
std::vector<float> generateMusic(MusicStyle style);

}  // namespace ashwa::synth
