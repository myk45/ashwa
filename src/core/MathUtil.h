#pragma once

#include <cmath>

#include <glm/glm.hpp>

namespace ashwa {

inline constexpr float kPi = 3.14159265358979f;
inline constexpr float kTau = 2.0f * kPi;

/// Ground-plane (XZ) helpers: gameplay runs in 2D, rendering lifts it to 3D.
inline glm::vec3 toWorld(glm::vec2 p, float y = 0.0f) { return {p.x, y, p.y}; }
inline glm::vec2 toPlane(const glm::vec3& p) { return {p.x, p.z}; }

/// Heading angle (radians about +Y) whose forward vector is (sin, cos) on XZ.
inline float headingOf(glm::vec2 dir) { return std::atan2(dir.x, dir.y); }
inline glm::vec2 forwardOf(float heading) { return {std::sin(heading), std::cos(heading)}; }

inline float wrapAngle(float a) {
    a = std::fmod(a + kPi, kTau);
    if (a < 0.0f) a += kTau;
    return a - kPi;
}

/// Rotates angle `from` toward `to` by at most `maxStep` radians.
inline float approachAngle(float from, float to, float maxStep) {
    const float delta = wrapAngle(to - from);
    if (std::abs(delta) <= maxStep) return to;
    return from + (delta > 0.0f ? maxStep : -maxStep);
}

/// Frame-rate independent exponential smoothing factor.
inline float damp(float sharpness, float dt) { return 1.0f - std::exp(-sharpness * dt); }

inline glm::vec2 clampLength(glm::vec2 v, float maxLen) {
    const float len2 = glm::dot(v, v);
    if (len2 > maxLen * maxLen && len2 > 0.0f) return v * (maxLen / std::sqrt(len2));
    return v;
}

inline glm::vec2 safeNormalize(glm::vec2 v, glm::vec2 fallback = {0.0f, 1.0f}) {
    const float len2 = glm::dot(v, v);
    return len2 > 1e-8f ? v / std::sqrt(len2) : fallback;
}

inline float smoothstep01(float t) {
    t = glm::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace ashwa
