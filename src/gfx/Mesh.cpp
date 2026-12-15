#include "gfx/Mesh.h"

#include <cstddef>
#include <utility>

namespace ashwa {

Mesh::Mesh(std::span<const Vertex> vertices, std::span<const std::uint32_t> indices)
    : indexCount_(static_cast<GLsizei>(indices.size())) {
    if (!vertices.empty()) {
        bounds_.min = bounds_.max = vertices.front().position;
        for (const Vertex& v : vertices) {
            bounds_.min = glm::min(bounds_.min, v.position);
            bounds_.max = glm::max(bounds_.max, v.position);
        }
    }

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glGenBuffers(1, &ebo_);
    glBindVertexArray(vao_);

    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size_bytes()), vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size_bytes()), indices.data(),
                 GL_STATIC_DRAW);

    const auto stride = static_cast<GLsizei>(sizeof(Vertex));
    const auto attribute = [&](GLuint loc, GLint size, std::size_t offset) {
        glEnableVertexAttribArray(loc);
        glVertexAttribPointer(loc, size, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offset));
    };
    attribute(attrib::kPosition, 3, offsetof(Vertex, position));
    attribute(attrib::kNormal, 3, offsetof(Vertex, normal));
    attribute(attrib::kColor, 4, offsetof(Vertex, color));
    attribute(attrib::kUv, 2, offsetof(Vertex, uv));
    attribute(attrib::kJoints, 4, offsetof(Vertex, joints));
    attribute(attrib::kWeights, 4, offsetof(Vertex, weights));

    // Instance attributes: enabled here, pointed at an instance buffer per draw by the Renderer.
    for (GLuint i = 0; i < 6; ++i) {
        glEnableVertexAttribArray(attrib::kInstanceModel + i);
        glVertexAttribDivisor(attrib::kInstanceModel + i, 1);
    }
    glBindVertexArray(0);
}

Mesh::~Mesh() { release(); }

Mesh::Mesh(Mesh&& o) noexcept
    : vao_(std::exchange(o.vao_, 0)),
      vbo_(std::exchange(o.vbo_, 0)),
      ebo_(std::exchange(o.ebo_, 0)),
      indexCount_(o.indexCount_),
      bounds_(o.bounds_) {}

Mesh& Mesh::operator=(Mesh&& o) noexcept {
    if (this != &o) {
        release();
        vao_ = std::exchange(o.vao_, 0);
        vbo_ = std::exchange(o.vbo_, 0);
        ebo_ = std::exchange(o.ebo_, 0);
        indexCount_ = o.indexCount_;
        bounds_ = o.bounds_;
    }
    return *this;
}

void Mesh::release() {
    if (ebo_) glDeleteBuffers(1, &ebo_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    vao_ = vbo_ = ebo_ = 0;
}

}  // namespace ashwa
