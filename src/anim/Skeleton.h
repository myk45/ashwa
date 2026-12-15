#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace ashwa {

struct Joint {
    std::string name;
    int parent = -1;
    glm::vec3 restTranslation{0.0f};
    glm::quat restRotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 restScale{1.0f};
    glm::mat4 inverseBind{1.0f};
    glm::mat4 restGlobal{1.0f};  // model space, computed from the rest locals
};

/// Local rotation deltas (one per joint, applied after the rest rotation) plus a root
/// translation in model space. Animation code writes these procedurally.
struct Pose {
    std::vector<glm::quat> rotation;
    glm::vec3 rootOffset{0.0f};
    void reset(std::size_t joints) {
        rotation.assign(joints, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        rootOffset = glm::vec3(0.0f);
    }
};

/// A joint hierarchy in parent-before-child order (as loaded from a glTF skin).
class Skeleton {
public:
    Skeleton() = default;
    Skeleton(std::vector<Joint> joints, const glm::mat4& rootTransform);

    std::size_t size() const { return joints_.size(); }
    const Joint& joint(std::size_t i) const { return joints_[i]; }
    std::span<const Joint> joints() const { return joints_; }
    /// Index of the joint with this exact name, or -1.
    int find(std::string_view name) const;
    const glm::mat4& rootTransform() const { return rootTransform_; }

    /// Rotates joint `j` by `angle` about an axis given in the model's rest space (e.g.
    /// the creature's lateral axis), accumulated onto the pose's existing delta.
    void rotateModelAxis(Pose& pose, int j, float angle, const glm::vec3& axisModel) const;

    /// Model-space joint transforms for a pose.
    void globals(const Pose& pose, std::vector<glm::mat4>& out) const;
    /// Skinning matrices (global * inverse bind), optionally pre-multiplied by `world`.
    void skinMatrices(const Pose& pose, const glm::mat4& world, std::vector<glm::mat4>& out,
                      std::vector<glm::mat4>& scratchGlobals) const;
    /// Rest-pose model-space position of a joint's origin.
    glm::vec3 restPosition(int j) const { return glm::vec3(joints_[static_cast<std::size_t>(j)].restGlobal[3]); }

private:
    std::vector<Joint> joints_;
    glm::mat4 rootTransform_{1.0f};
    std::vector<glm::quat> restGlobalRotation_;
};

}  // namespace ashwa
