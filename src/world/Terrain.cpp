#include "world/Terrain.h"

#include <algorithm>
#include <cmath>

namespace ashwa {

Heightfield::Heightfield(int resolution, float size)
    : res_(resolution), size_(size), h_(static_cast<std::size_t>(resolution) * static_cast<std::size_t>(resolution), 0.0f) {}

float Heightfield::at(int x, int z) const {
    x = std::clamp(x, 0, res_ - 1);
    z = std::clamp(z, 0, res_ - 1);
    return h_[static_cast<std::size_t>(z) * static_cast<std::size_t>(res_) + static_cast<std::size_t>(x)];
}

glm::vec2 Heightfield::toGrid(float x, float z) const {
    const float inv = 1.0f / spacing();
    return {(x + halfSize()) * inv, (z + halfSize()) * inv};
}

bool Heightfield::inside(glm::vec2 p, float margin) const {
    return std::abs(p.x) < halfSize() - margin && std::abs(p.y) < halfSize() - margin;
}

float Heightfield::height(float x, float z) const {
    if (res_ < 2) return 0.0f;
    glm::vec2 g = glm::clamp(toGrid(x, z), glm::vec2(0.0f), glm::vec2(static_cast<float>(res_ - 1) - 1e-3f));
    const int ix = static_cast<int>(g.x), iz = static_cast<int>(g.y);
    const float fx = g.x - static_cast<float>(ix), fz = g.y - static_cast<float>(iz);
    const float a = at(ix, iz), b = at(ix + 1, iz), c = at(ix, iz + 1), d = at(ix + 1, iz + 1);
    return (a + (b - a) * fx) * (1.0f - fz) + (c + (d - c) * fx) * fz;
}

glm::vec3 Heightfield::normal(float x, float z) const {
    const float e = spacing();
    const float hx = height(x + e, z) - height(x - e, z);
    const float hz = height(x, z + e) - height(x, z - e);
    return glm::normalize(glm::vec3(-hx, 2.0f * e, -hz));
}

ByteMap::ByteMap(int resolution, float size, std::uint8_t fill)
    : res_(resolution), size_(size), v_(static_cast<std::size_t>(resolution) * static_cast<std::size_t>(resolution), fill) {}

glm::ivec2 ByteMap::cell(float x, float z) const {
    const float s = static_cast<float>(res_) / size_;
    return {std::clamp(static_cast<int>((x + size_ * 0.5f) * s), 0, res_ - 1),
            std::clamp(static_cast<int>((z + size_ * 0.5f) * s), 0, res_ - 1)};
}

glm::vec2 ByteMap::cellCenter(int x, int z) const {
    const float s = size_ / static_cast<float>(res_);
    return {(static_cast<float>(x) + 0.5f) * s - size_ * 0.5f, (static_cast<float>(z) + 0.5f) * s - size_ * 0.5f};
}

float ByteMap::sample(float x, float z) const {
    if (res_ < 2) return 0.0f;
    const float s = static_cast<float>(res_) / size_;
    const float gx = std::clamp((x + size_ * 0.5f) * s - 0.5f, 0.0f, static_cast<float>(res_ - 1) - 1e-3f);
    const float gz = std::clamp((z + size_ * 0.5f) * s - 0.5f, 0.0f, static_cast<float>(res_ - 1) - 1e-3f);
    const int ix = static_cast<int>(gx), iz = static_cast<int>(gz);
    const float fx = gx - static_cast<float>(ix), fz = gz - static_cast<float>(iz);
    const float a = at(ix, iz), b = at(ix + 1, iz), c = at(ix, iz + 1), d = at(ix + 1, iz + 1);
    return ((a + (b - a) * fx) * (1.0f - fz) + (c + (d - c) * fx) * fz) / 255.0f;
}

}  // namespace ashwa
