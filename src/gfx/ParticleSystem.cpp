#include "gfx/ParticleSystem.h"

#include <algorithm>
#include <cmath>

namespace ashwa {

ParticleSystem::ParticleSystem(std::size_t capacity) : capacity_(capacity), shader_(Shader::load("particle")) {
    particles_.reserve(capacity_);
    gpu_.reserve(capacity_);

    const float quad[] = {-1, -1, 1, -1, 1, 1, -1, -1, 1, 1, -1, 1};
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &quadVbo_);
    glGenBuffers(1, &instanceVbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);

    glBindBuffer(GL_ARRAY_BUFFER, instanceVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(capacity_ * sizeof(GpuParticle)), nullptr, GL_STREAM_DRAW);
    const auto stride = static_cast<GLsizei>(sizeof(GpuParticle));
    for (GLuint i = 0; i < 4; ++i) {
        glEnableVertexAttribArray(1 + i);
        glVertexAttribPointer(1 + i, 4, GL_FLOAT, GL_FALSE, stride,
                              reinterpret_cast<const void*>(static_cast<std::size_t>(i) * sizeof(glm::vec4)));
        glVertexAttribDivisor(1 + i, 1);
    }
    glBindVertexArray(0);
}

ParticleSystem::~ParticleSystem() {
    glDeleteBuffers(1, &quadVbo_);
    glDeleteBuffers(1, &instanceVbo_);
    glDeleteVertexArrays(1, &vao_);
}

void ParticleSystem::emit(const Particle& p) {
    if (particles_.size() < capacity_) particles_.push_back(p);
}

void ParticleSystem::update(float dt) {
    for (Particle& p : particles_) {
        p.life -= dt;
        p.velocity.y -= p.gravity * dt;
        p.velocity *= std::max(0.0f, 1.0f - p.drag * dt);
        p.position += p.velocity * dt;
        if (p.position.y < p.groundY) p.life = 0.0f;
    }
    std::erase_if(particles_, [](const Particle& p) { return p.life <= 0.0f; });
}

void ParticleSystem::render(const Camera& camera, const glm::vec3& light) {
    if (particles_.empty()) return;
    gpu_.clear();
    for (const Particle& p : particles_) {
        const float t = std::clamp(p.life / p.maxLife, 0.0f, 1.0f);
        glm::vec4 color = p.color;
        if (p.fade) color.a *= std::min(1.0f, t * 2.5f);
        float size = p.shrink ? p.size * (0.3f + 0.7f * t) : p.size;
        size *= 1.0f + p.grow * (1.0f - t) * (2.0f - (1.0f - t));  // fast at first, then easing out
        const float speed = glm::length(p.velocity);
        const glm::vec3 dir = speed > 1e-4f ? p.velocity / speed : glm::vec3(0, 1, 0);
        float glow = p.glow;
        if (p.flicker > 0.0f) glow *= 0.5f + 0.5f * std::sin(p.life * p.flicker + p.position.x * 3.0f);
        gpu_.push_back({glm::vec4(p.position, size), color, glm::vec4(dir, p.stretch), glm::vec4(glow, p.soft ? 1.0f : 0.0f, 0.0f, 0.0f)});
    }

    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, instanceVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(capacity_ * sizeof(GpuParticle)), nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(gpu_.size() * sizeof(GpuParticle)), gpu_.data());

    shader_.use();
    shader_.set("u_viewProj", camera.viewProjection());
    shader_.set("u_camRight", camera.right());
    shader_.set("u_camUp", camera.up());
    shader_.set("u_camForward", camera.forward());
    shader_.set("u_light", light);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, static_cast<GLsizei>(gpu_.size()));
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glBindVertexArray(0);
}

}  // namespace ashwa
