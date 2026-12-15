#pragma once

#include <glm/glm.hpp>

namespace ashwa {

class Camera;
class Input;
class World;

/// Third-person camera that trails the horse: mouse/stick orbit, wheel zoom, auto-follow
/// behind the horse when it runs, a wider field of view at a gallop, terrain avoidance,
/// and slow cinematic orbits for menus.
class CameraRig {
public:
    void reset(const glm::vec3& target, float yaw);
    /// `heading` and `speed` let the camera drift behind a running horse.
    void follow(float dt, const glm::vec3& target, float heading, float speed, const Input* input, bool acceptMouse,
                const World& world);
    void orbit(float dt, const glm::vec3& center, float radius, float height, float angularSpeed, const World* world);
    void setOverview(bool on) { overview_ = on; }
    void apply(Camera& camera, float aspect) const;

    glm::vec2 planarForward() const;
    float yaw() const { return yaw_; }
    float pitch() const { return pitch_; }
    float distance() const { return distance_; }
    void setDistance(float d) { distance_ = targetDistance_ = d; }
    void setPitch(float p) { pitch_ = p; }
    const glm::vec3& eye() const { return eye_; }

private:
    glm::vec3 target_{0.0f};
    glm::vec3 eye_{0.0f, 10.0f, 10.0f};
    float yaw_ = 0.0f;
    float pitch_ = 0.32f;
    float distance_ = 6.5f;
    float targetDistance_ = 6.5f;
    float fov_ = 55.0f;
    float idleLook_ = 0.0f;
    bool overview_ = false;
};

}  // namespace ashwa
