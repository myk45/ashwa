#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

namespace ashwa {

/// A square heightfield centred on the origin. Heights are metres; water level is 0.
/// Sampling outside the field clamps to the border.
class Heightfield {
public:
    Heightfield() = default;
    Heightfield(int resolution, float size);

    int resolution() const { return res_; }  // samples per side
    float size() const { return size_; }     // metres per side
    float spacing() const { return size_ / static_cast<float>(res_ - 1); }
    float halfSize() const { return size_ * 0.5f; }

    float& at(int x, int z) { return h_[static_cast<std::size_t>(z) * static_cast<std::size_t>(res_) + static_cast<std::size_t>(x)]; }
    float at(int x, int z) const;
    const std::vector<float>& data() const { return h_; }
    std::vector<float>& data() { return h_; }

    /// Bilinear height at world (x, z).
    float height(float x, float z) const;
    float height(glm::vec2 p) const { return height(p.x, p.y); }
    glm::vec3 normal(float x, float z) const;
    /// Steepness: 0 flat .. 1 vertical.
    float slope(float x, float z) const { return 1.0f - normal(x, z).y; }
    glm::vec2 toGrid(float x, float z) const;
    bool inside(glm::vec2 p, float margin = 0.0f) const;

private:
    int res_ = 0;
    float size_ = 0.0f;
    std::vector<float> h_;
};

/// A single-channel map stored as bytes over the same square as the heightfield.
class ByteMap {
public:
    ByteMap() = default;
    ByteMap(int resolution, float size, std::uint8_t fill);
    int resolution() const { return res_; }
    float size() const { return size_; }
    std::uint8_t& at(int x, int z) { return v_[static_cast<std::size_t>(z) * static_cast<std::size_t>(res_) + static_cast<std::size_t>(x)]; }
    std::uint8_t at(int x, int z) const { return v_[static_cast<std::size_t>(z) * static_cast<std::size_t>(res_) + static_cast<std::size_t>(x)]; }
    /// Bilinear value in [0,1] at world (x, z).
    float sample(float x, float z) const;
    glm::ivec2 cell(float x, float z) const;
    glm::vec2 cellCenter(int x, int z) const;
    const std::vector<std::uint8_t>& data() const { return v_; }
    std::vector<std::uint8_t>& data() { return v_; }

private:
    int res_ = 0;
    float size_ = 0.0f;
    std::vector<std::uint8_t> v_;
};

}  // namespace ashwa
