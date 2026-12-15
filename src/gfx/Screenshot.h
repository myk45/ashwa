#pragma once

#include <filesystem>

#include <glm/vec2.hpp>

namespace ashwa {

/// Reads the default framebuffer and writes it as a PNG. Returns true on success.
bool saveScreenshot(const std::filesystem::path& path, glm::ivec2 size);

}  // namespace ashwa
