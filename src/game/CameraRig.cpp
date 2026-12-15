#include "game/CameraRig.h"

#include <algorithm>
#include <cmath>

#include "core/Input.h"
#include "core/MathUtil.h"
#include "gfx/Camera.h"
#include "world/World.h"

namespace ashwa {
namespace {
constexpr float kMouseSensitivity = 0.0032f;
constexpr float kKeyTurnRate = 2.0f;
constexpr float kMinPitch = -0.05f;
constexpr float kMaxPitch = 1.3f;
constexpr float kMinDistance = 3.0f;
constexpr float kMaxDistance = 26.0f;

glm::vec3 eyeFor(const glm::vec3& target, float yaw, float pitch, float distance) {
    const glm::vec2 f = forwardOf(yaw);
    const float horizontal = std::cos(pitch) * distance;
    return target + glm::vec3(-f.x * horizontal, std::sin(pitch) * distance, -f.y * horizontal);
}
}  // namespace

void CameraRig::reset(const glm::vec3& target, float yaw) {
    target_ = target;
    yaw_ = yaw;
    eye_ = eyeFor(target_, yaw_, pitch_, distance_);
}

void CameraRig::follow(float dt, const glm::vec3& target, float heading, float speed, const Input* input,
                       bool acceptMouse, const World& world) {
    bool userTurned = false;
    if (input) {
        if (acceptMouse) {
            const glm::vec2 mouse = input->lookDelta();
            yaw_ -= mouse.x * kMouseSensitivity;
            pitch_ += mouse.y * kMouseSensitivity;
            userTurned = glm::length(mouse) > 0.5f;
            targetDistance_ = std::clamp(targetDistance_ * std::pow(0.88f, input->wheelDelta()), kMinDistance, kMaxDistance);
        }
        const glm::vec2 rate = input->lookRate();
        yaw_ -= rate.x * kKeyTurnRate * dt;
        pitch_ += rate.y * kKeyTurnRate * 0.6f * dt;
        userTurned = userTurned || glm::length(rate) > 0.1f;
    }
    idleLook_ = userTurned ? 0.0f : idleLook_ + dt;
    // drift behind the horse while it moves and the player isn't steering the camera
    if (speed > 1.0f && idleLook_ > 0.8f) {
        const float k = damp(0.35f + 0.12f * speed, dt) * std::min(1.0f, (idleLook_ - 0.8f) * 0.8f);
        yaw_ += wrapAngle(heading - yaw_) * k;
    }
    pitch_ = std::clamp(pitch_, kMinPitch, kMaxPitch);
    const float speedK = std::clamp(speed / 12.0f, 0.0f, 1.0f);
    const float wantDistance = targetDistance_ * (1.0f + 0.25f * speedK) * (overview_ ? 3.0f : 1.0f);
    distance_ += (wantDistance - distance_) * damp(4.0f, dt);
    fov_ += (55.0f + 12.0f * speedK - fov_) * damp(3.0f, dt);
    target_ += (target - target_) * damp(12.0f, dt);
    glm::vec3 eye = eyeFor(target_, yaw_, pitch_, distance_);
    // keep the camera above the ground (and the lake surface) along the way
    float lift = 0.0f;
    for (int i = 1; i <= 4; ++i) {
        const float t = static_cast<float>(i) / 4.0f;
        const glm::vec3 p = glm::mix(target_, eye, t);
        const float ground = std::max(world.height({p.x, p.z}), world.waterLevel()) + 0.6f;
        lift = std::max(lift, (ground - p.y) / t);
    }
    eye.y += lift;
    eye_ = eye;
}

void CameraRig::orbit(float dt, const glm::vec3& center, float radius, float height, float angularSpeed, const World* world) {
    yaw_ += angularSpeed * dt;
    target_ = center;
    const glm::vec2 f = forwardOf(yaw_);
    eye_ = center + glm::vec3(-f.x * radius, height, -f.y * radius);
    if (world) eye_.y = std::max(eye_.y, world->height({eye_.x, eye_.z}) + 0.8f);
}

void CameraRig::apply(Camera& camera, float aspect) const {
    camera.setPerspective(glm::radians(fov_), aspect, 0.1f, 2600.0f);
    camera.lookAt(eye_, target_);
}

glm::vec2 CameraRig::planarForward() const { return forwardOf(yaw_); }

}  // namespace ashwa
