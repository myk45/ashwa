#pragma once

#include <cstdint>

#include <glm/vec2.hpp>

namespace ashwa {

/// Small, fast, deterministic PRNG (xorshift64*). Not for cryptography.
class Random {
public:
    explicit Random(std::uint64_t seed = 0x9E3779B97F4A7C15ull) : state_(seed ? seed : 1) {}

    std::uint64_t nextU64() {
        state_ ^= state_ >> 12;
        state_ ^= state_ << 25;
        state_ ^= state_ >> 27;
        return state_ * 0x2545F4914F6CDD1Dull;
    }

    /// Uniform float in [0, 1).
    float next01() { return static_cast<float>(nextU64() >> 40) * (1.0f / 16777216.0f); }
    float range(float lo, float hi) { return lo + (hi - lo) * next01(); }
    int rangeInt(int lo, int hiInclusive) {
        return lo + static_cast<int>(nextU64() % static_cast<std::uint64_t>(hiInclusive - lo + 1));
    }
    bool chance(float probability) { return next01() < probability; }

    /// Uniformly distributed point inside the unit disc.
    glm::vec2 inDisc() {
        for (;;) {
            glm::vec2 p{range(-1.0f, 1.0f), range(-1.0f, 1.0f)};
            if (p.x * p.x + p.y * p.y <= 1.0f) return p;
        }
    }

private:
    std::uint64_t state_;
};

}  // namespace ashwa
