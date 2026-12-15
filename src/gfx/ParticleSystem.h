#pragma once

#include <vector>

#include <glm/glm.hpp>

#include "gfx/Camera.h"
#include "gfx/GL.h"
#include "gfx/Shader.h"

namespace ashwa {

struct Particle {
    glm::vec3 position{0.0f};
    glm::vec3 velocity{0.0f};
    glm::vec4 color{1.0f};  // sRGB + alpha
    float size = 0.1f;      // half-size in metres
    float life = 1.0f;      // seconds remaining
    float maxLife = 1.0f;
    float gravity = 0.0f;   // m/s^2 downward
    float drag = 0.0f;      // velocity damping per second
    float stretch = 0.0f;   // >0: quad stretched along velocity (rain streaks)
    float groundY = -1e9f;  // dies when it falls below this height
    bool fade = true;       // alpha fades with remaining life
    bool shrink = false;    // size shrinks with remaining life
    float grow = 0.0f;      // extra size (as a multiple) gained by the end of its life: billowing dust
    bool soft = false;      // gaussian puff instead of a crisp disc
    float glow = 0.0f;      // >0: emissive (ignores scene light), blooms
    float flicker = 0.0f;   // >0: brightness pulses at this rate (fireflies)
};

/// CPU-simulated particles drawn as one instanced draw call.
class ParticleSystem {
public:
    explicit ParticleSystem(std::size_t capacity = 6000);
    ~ParticleSystem();
    ParticleSystem(const ParticleSystem&) = delete;
    ParticleSystem& operator=(const ParticleSystem&) = delete;

    void emit(const Particle& p);
    void update(float dt);
    void render(const Camera& camera, const glm::vec3& light);  // light: sun + sky radiance falling on the particles
    void clear() { particles_.clear(); }
    std::size_t count() const { return particles_.size(); }

private:
    struct GpuParticle {
        glm::vec4 posSize;
        glm::vec4 color;
        glm::vec4 stretch;
        glm::vec4 extra;
    };

    std::size_t capacity_;
    std::vector<Particle> particles_;
    std::vector<GpuParticle> gpu_;
    Shader shader_;
    GLuint vao_ = 0;
    GLuint quadVbo_ = 0;
    GLuint instanceVbo_ = 0;
};

}  // namespace ashwa
