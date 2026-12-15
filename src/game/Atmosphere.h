#pragma once

#include <glm/glm.hpp>

#include "gfx/Renderer.h"

namespace ashwa {

/// Single-scattering sky radiance; the same model as assets/shaders/atmosphere.glsl.
glm::vec3 skyRadiance(const glm::vec3& dir, const glm::vec3& sunDir, float sunIntensity, int steps = 10);
/// Sunlight reaching the ground through the atmosphere (relative, 1 = above the atmosphere).
glm::vec3 sunTransmittance(const glm::vec3& sunDir);

/// Sun and moon directions for an hour of the day (0..24).
glm::vec3 sunDirectionAt(float hours);
glm::vec3 moonDirectionAt(float hours);

/// Builds the frame's lighting from the time of day and the weather.
Environment computeEnvironment(float hours, float time, float cloudCover, glm::vec2 wind);

}  // namespace ashwa
