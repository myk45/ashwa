#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <glm/glm.hpp>

#include "anim/Skeleton.h"
#include "gfx/Mesh.h"

namespace ashwa {

/// One node of an asset: a mesh in its own space plus the node's model-space transform.
struct ModelPart {
    std::string name;
    Mesh mesh;
    glm::mat4 bind{1.0f};
};

/// An asset loaded from a binary glTF exported by the Blender scripts in assets/blender.
/// Static models keep one part per node (so e.g. windmill sails can turn); a skinned model
/// has a single part and a skeleton.
class Model {
public:
    static std::unique_ptr<Model> loadGlb(const std::vector<std::uint8_t>& bytes, const std::string& label);

    const std::vector<ModelPart>& parts() const { return parts_; }
    int findPart(std::string_view name) const;
    const Bounds& bounds() const { return bounds_; }
    bool skinned() const { return skeleton_.has_value(); }
    const Skeleton& skeleton() const { return *skeleton_; }
    std::size_t vertexCount() const { return vertexCount_; }

private:
    std::vector<ModelPart> parts_;
    Bounds bounds_;
    std::optional<Skeleton> skeleton_;
    std::size_t vertexCount_ = 0;
};

/// Loads each model once and hands out stable references.
class ModelLibrary {
public:
    const Model& get(const std::string& name);
    /// Like get() but returns nullptr (once logged) when the asset is missing or broken.
    const Model* tryGet(const std::string& name);
    bool has(const std::string& name) const { return models_.count(name) != 0; }

private:
    std::unordered_map<std::string, std::unique_ptr<Model>> models_;
    std::unordered_set<std::string> missing_;
};

}  // namespace ashwa
