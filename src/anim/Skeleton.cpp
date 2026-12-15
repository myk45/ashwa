#include "anim/Skeleton.h"

#include <stdexcept>

#include <glm/gtc/matrix_transform.hpp>

namespace ashwa {
namespace {
glm::mat4 compose(const glm::vec3& t, const glm::quat& r, const glm::vec3& s) {
    glm::mat4 m = glm::mat4_cast(r);
    m[0] *= s.x;
    m[1] *= s.y;
    m[2] *= s.z;
    m[3] = glm::vec4(t, 1.0f);
    return m;
}
}  // namespace

Skeleton::Skeleton(std::vector<Joint> joints, const glm::mat4& rootTransform)
    : joints_(std::move(joints)), rootTransform_(rootTransform) {
    restGlobalRotation_.resize(joints_.size());
    const glm::quat rootRot = glm::quat_cast(glm::mat3(rootTransform_));
    for (std::size_t i = 0; i < joints_.size(); ++i) {
        Joint& j = joints_[i];
        if (j.parent >= static_cast<int>(i)) throw std::runtime_error("skeleton joints must be parent-first");
        const glm::mat4 local = compose(j.restTranslation, j.restRotation, j.restScale);
        const glm::mat4 parent = j.parent >= 0 ? joints_[static_cast<std::size_t>(j.parent)].restGlobal : rootTransform_;
        j.restGlobal = parent * local;
        const glm::quat parentRot = j.parent >= 0 ? restGlobalRotation_[static_cast<std::size_t>(j.parent)] : rootRot;
        restGlobalRotation_[i] = glm::normalize(parentRot * j.restRotation);
    }
}

int Skeleton::find(std::string_view name) const {
    for (std::size_t i = 0; i < joints_.size(); ++i) {
        if (joints_[i].name == name) return static_cast<int>(i);
    }
    return -1;
}

void Skeleton::rotateModelAxis(Pose& pose, int j, float angle, const glm::vec3& axisModel) const {
    if (j < 0 || angle == 0.0f) return;
    const auto idx = static_cast<std::size_t>(j);
    const glm::vec3 local = glm::inverse(restGlobalRotation_[idx]) * axisModel;
    pose.rotation[idx] = pose.rotation[idx] * glm::angleAxis(angle, glm::normalize(local));
}

void Skeleton::globals(const Pose& pose, std::vector<glm::mat4>& out) const {
    out.resize(joints_.size());
    for (std::size_t i = 0; i < joints_.size(); ++i) {
        const Joint& j = joints_[i];
        const glm::quat r = i < pose.rotation.size() ? j.restRotation * pose.rotation[i] : j.restRotation;
        const glm::mat4 local = compose(j.restTranslation, r, j.restScale);
        if (j.parent >= 0) {
            out[i] = out[static_cast<std::size_t>(j.parent)] * local;
        } else {
            out[i] = glm::translate(glm::mat4(1.0f), pose.rootOffset) * rootTransform_ * local;
        }
    }
}

void Skeleton::skinMatrices(const Pose& pose, const glm::mat4& world, std::vector<glm::mat4>& out,
                            std::vector<glm::mat4>& scratch) const {
    globals(pose, scratch);
    out.resize(joints_.size());
    for (std::size_t i = 0; i < joints_.size(); ++i) out[i] = world * scratch[i] * joints_[i].inverseBind;
}

}  // namespace ashwa
