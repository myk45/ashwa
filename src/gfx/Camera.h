#pragma once

#include <glm/glm.hpp>

namespace ashwa {

/// Perspective camera holding view/projection matrices.
class Camera {
public:
    void setPerspective(float fovYRadians, float aspect, float nearPlane, float farPlane);
    void lookAt(const glm::vec3& eye, const glm::vec3& target);

    const glm::mat4& view() const { return view_; }
    const glm::mat4& projection() const { return projection_; }
    glm::mat4 viewProjection() const { return projection_ * view_; }
    const glm::vec3& position() const { return position_; }
    glm::vec3 forward() const { return -glm::vec3(view_[0][2], view_[1][2], view_[2][2]); }
    glm::vec3 right() const { return glm::vec3(view_[0][0], view_[1][0], view_[2][0]); }
    glm::vec3 up() const { return glm::vec3(view_[0][1], view_[1][1], view_[2][1]); }

private:
    glm::mat4 view_{1.0f};
    glm::mat4 projection_{1.0f};
    glm::vec3 position_{0.0f};
};

}  // namespace ashwa
