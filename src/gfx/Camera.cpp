#include "gfx/Camera.h"

#include <glm/gtc/matrix_transform.hpp>

namespace ashwa {

void Camera::setPerspective(float fovYRadians, float aspect, float nearPlane, float farPlane) {
    projection_ = glm::perspective(fovYRadians, aspect, nearPlane, farPlane);
}

void Camera::lookAt(const glm::vec3& eye, const glm::vec3& target) {
    position_ = eye;
    view_ = glm::lookAt(eye, target, glm::vec3(0.0f, 1.0f, 0.0f));
}

}  // namespace ashwa
