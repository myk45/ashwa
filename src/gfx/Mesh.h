#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "gfx/GL.h"

namespace ashwa {

/// Vertex layout shared by every mesh. Static props leave joints/weights at zero.
///   color.rgb = albedo (linear), color.a = emissive strength
///   uv.x      = material id (see Material below), uv.y = material parameter
///               (hair: 0 root .. 1 tip; foliage: sway weight)
struct Vertex {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec4 color{1.0f, 1.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};
    glm::vec4 joints{0.0f};
    glm::vec4 weights{0.0f};
};

/// Material ids carried in Vertex::uv.x (mirrored in assets/shaders/lighting.glsl and the
/// Blender scripts).
namespace material {
inline constexpr int kCoat = 0, kHair = 1, kHoof = 2, kEye = 3, kSkin = 4, kHorn = 5, kCloth = 6, kWool = 7,
                     kLeaf = 8, kBark = 9, kStone = 10, kWood = 11, kGlow = 12, kMetal = 13, kPetal = 14,
                     kRough = 15, kFeather = 16;
}

/// Attribute locations, mirrored in the shaders.
namespace attrib {
inline constexpr GLuint kPosition = 0;
inline constexpr GLuint kNormal = 1;
inline constexpr GLuint kColor = 2;
inline constexpr GLuint kUv = 3;
inline constexpr GLuint kJoints = 4;
inline constexpr GLuint kWeights = 5;
inline constexpr GLuint kInstanceModel = 6;  // occupies 6..9 (mat4)
inline constexpr GLuint kInstanceTint = 10;
inline constexpr GLuint kInstanceExtra = 11;
}  // namespace attrib

struct Bounds {
    glm::vec3 min{0.0f};
    glm::vec3 max{0.0f};
    glm::vec3 center() const { return (min + max) * 0.5f; }
    float radius() const { return glm::length(max - min) * 0.5f; }
};

/// GPU vertex/index buffers plus a VAO. Instance attributes are bound by the Renderer.
class Mesh {
public:
    Mesh() = default;
    Mesh(std::span<const Vertex> vertices, std::span<const std::uint32_t> indices);
    ~Mesh();
    Mesh(Mesh&& other) noexcept;
    Mesh& operator=(Mesh&& other) noexcept;
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    void bind() const { glBindVertexArray(vao_); }
    GLsizei indexCount() const { return indexCount_; }
    const Bounds& bounds() const { return bounds_; }
    bool valid() const { return vao_ != 0; }

private:
    void release();

    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLuint ebo_ = 0;
    GLsizei indexCount_ = 0;
    Bounds bounds_;
};

/// CPU-side geometry for procedural meshes (terrain patches, grass tufts).
struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    Mesh upload() const { return Mesh(vertices, indices); }
};

}  // namespace ashwa
