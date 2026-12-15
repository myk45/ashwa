#include "gfx/Model.h"

#include <algorithm>
#include <limits>
#include <stdexcept>

#include <cgltf/cgltf.h>
#include <glm/gtc/type_ptr.hpp>

#include "core/Log.h"
#include "core/Paths.h"

namespace ashwa {
namespace {

struct CgltfDeleter {
    void operator()(cgltf_data* d) const { cgltf_free(d); }
};

const cgltf_accessor* findAttribute(const cgltf_primitive& prim, cgltf_attribute_type type) {
    for (cgltf_size i = 0; i < prim.attributes_count; ++i) {
        if (prim.attributes[i].type == type && prim.attributes[i].index == 0) return prim.attributes[i].data;
    }
    return nullptr;
}

void appendPrimitive(const cgltf_primitive& prim, std::vector<Vertex>& vertices, std::vector<std::uint32_t>& indices) {
    if (prim.type != cgltf_primitive_type_triangles) return;
    const cgltf_accessor* pos = findAttribute(prim, cgltf_attribute_type_position);
    if (!pos) return;
    const cgltf_accessor* nrm = findAttribute(prim, cgltf_attribute_type_normal);
    const cgltf_accessor* col = findAttribute(prim, cgltf_attribute_type_color);
    const cgltf_accessor* uv = findAttribute(prim, cgltf_attribute_type_texcoord);
    const cgltf_accessor* joints = findAttribute(prim, cgltf_attribute_type_joints);
    const cgltf_accessor* weights = findAttribute(prim, cgltf_attribute_type_weights);

    const auto first = static_cast<std::uint32_t>(vertices.size());
    for (cgltf_size i = 0; i < pos->count; ++i) {
        Vertex v;
        cgltf_accessor_read_float(pos, i, glm::value_ptr(v.position), 3);
        if (nrm) cgltf_accessor_read_float(nrm, i, glm::value_ptr(v.normal), 3);
        if (col) {
            glm::vec4 c{1.0f};
            cgltf_accessor_read_float(col, i, glm::value_ptr(c), cgltf_num_components(col->type));
            v.color = glm::vec4(glm::vec3(c), 0.0f);
        }
        if (uv) {
            glm::vec2 t{0.0f};
            cgltf_accessor_read_float(uv, i, glm::value_ptr(t), 2);
            // Blender writes v flipped (1 - v): undo it so uv.y is the authored parameter.
            v.uv = {t.x, 1.0f - t.y};
            if (static_cast<int>(v.uv.x + 0.5f) == material::kGlow) v.color.a = v.uv.y * 8.0f;
        }
        if (joints && weights) {
            cgltf_accessor_read_float(joints, i, glm::value_ptr(v.joints), 4);
            cgltf_accessor_read_float(weights, i, glm::value_ptr(v.weights), 4);
            const float sum = v.weights.x + v.weights.y + v.weights.z + v.weights.w;
            if (sum > 0.0f) v.weights /= sum;
        }
        vertices.push_back(v);
    }
    if (prim.indices) {
        for (cgltf_size i = 0; i < prim.indices->count; ++i) {
            indices.push_back(first + static_cast<std::uint32_t>(cgltf_accessor_read_index(prim.indices, i)));
        }
    } else {
        for (cgltf_size i = 0; i < pos->count; ++i) indices.push_back(first + static_cast<std::uint32_t>(i));
    }
}

glm::mat4 nodeWorld(const cgltf_node* node) {
    glm::mat4 m(1.0f);
    if (node) cgltf_node_transform_world(node, glm::value_ptr(m));
    return m;
}

Skeleton loadSkeleton(const cgltf_skin& skin) {
    std::vector<Joint> joints(skin.joints_count);
    const auto indexOf = [&](const cgltf_node* n) -> int {
        for (cgltf_size i = 0; i < skin.joints_count; ++i) {
            if (skin.joints[i] == n) return static_cast<int>(i);
        }
        return -1;
    };
    // glTF does not promise parent-first order: sort topologically.
    std::vector<int> order;
    std::vector<bool> placed(skin.joints_count, false);
    while (order.size() < skin.joints_count) {
        const std::size_t before = order.size();
        for (cgltf_size i = 0; i < skin.joints_count; ++i) {
            if (placed[i]) continue;
            const int p = indexOf(skin.joints[i]->parent);
            if (p < 0 || placed[static_cast<std::size_t>(p)]) {
                placed[i] = true;
                order.push_back(static_cast<int>(i));
            }
        }
        if (order.size() == before) throw std::runtime_error("cyclic skeleton");
    }
    std::vector<int> remap(skin.joints_count);
    for (std::size_t k = 0; k < order.size(); ++k) remap[static_cast<std::size_t>(order[k])] = static_cast<int>(k);

    const cgltf_node* rootParent = nullptr;
    for (std::size_t k = 0; k < order.size(); ++k) {
        const cgltf_node* n = skin.joints[order[k]];
        Joint& j = joints[k];
        j.name = n->name ? n->name : "";
        const int p = indexOf(n->parent);
        j.parent = p >= 0 ? remap[static_cast<std::size_t>(p)] : -1;
        if (p < 0 && !rootParent) rootParent = n->parent;
        if (n->has_translation) j.restTranslation = glm::make_vec3(n->translation);
        if (n->has_rotation) j.restRotation = glm::quat(n->rotation[3], n->rotation[0], n->rotation[1], n->rotation[2]);
        if (n->has_scale) j.restScale = glm::make_vec3(n->scale);
        if (skin.inverse_bind_matrices) {
            cgltf_accessor_read_float(skin.inverse_bind_matrices, static_cast<cgltf_size>(order[k]),
                                      glm::value_ptr(j.inverseBind), 16);
        }
    }
    return Skeleton(std::move(joints), nodeWorld(rootParent));
}

}  // namespace

std::unique_ptr<Model> Model::loadGlb(const std::vector<std::uint8_t>& bytes, const std::string& file) {
    cgltf_options options{};
    cgltf_data* raw = nullptr;
    if (cgltf_parse(&options, bytes.data(), bytes.size(), &raw) != cgltf_result_success) {
        throw std::runtime_error("cannot parse glTF " + file);
    }
    std::unique_ptr<cgltf_data, CgltfDeleter> data(raw);
    if (cgltf_load_buffers(&options, data.get(), nullptr) != cgltf_result_success) {
        throw std::runtime_error("cannot load glTF buffers " + file);
    }

    auto model = std::make_unique<Model>();
    std::size_t skinnedPart = 0;
    glm::vec3 bmin(std::numeric_limits<float>::max());
    glm::vec3 bmax(-std::numeric_limits<float>::max());

    for (cgltf_size n = 0; n < data->nodes_count; ++n) {
        const cgltf_node& node = data->nodes[n];
        if (!node.mesh) continue;
        std::vector<Vertex> vertices;
        std::vector<std::uint32_t> indices;
        for (cgltf_size p = 0; p < node.mesh->primitives_count; ++p) {
            appendPrimitive(node.mesh->primitives[p], vertices, indices);
        }
        if (indices.empty()) continue;
        glm::mat4 bind = nodeWorld(&node);
        if (node.skin) {
            if (model->skeleton_) continue;  // one skinned mesh per asset
            model->skeleton_ = loadSkeleton(*node.skin);
            skinnedPart = model->parts_.size();
            bind = glm::mat4(1.0f);  // skinned vertices are placed by the joints
            // remap joint indices from skin order to our sorted order
            const Skeleton& sk = *model->skeleton_;
            std::vector<int> remap(node.skin->joints_count, 0);
            for (cgltf_size i = 0; i < node.skin->joints_count; ++i) {
                const char* nm = node.skin->joints[i]->name;
                remap[i] = std::max(0, sk.find(nm ? nm : ""));
            }
            for (Vertex& v : vertices) {
                for (int k = 0; k < 4; ++k) {
                    const auto src = static_cast<std::size_t>(v.joints[k] + 0.5f);
                    v.joints[k] = static_cast<float>(src < remap.size() ? remap[src] : 0);
                }
            }
        }
        model->vertexCount_ += vertices.size();
        Mesh mesh(vertices, indices);
        const Bounds& b = mesh.bounds();
        for (int corner = 0; corner < 8; ++corner) {
            const glm::vec3 local{(corner & 1) ? b.max.x : b.min.x, (corner & 2) ? b.max.y : b.min.y,
                                  (corner & 4) ? b.max.z : b.min.z};
            const glm::vec3 world = glm::vec3(bind * glm::vec4(local, 1.0f));
            bmin = glm::min(bmin, world);
            bmax = glm::max(bmax, world);
        }
        model->parts_.push_back({node.name ? node.name : "", std::move(mesh), bind});
    }
    if (model->parts_.empty()) throw std::runtime_error("glTF has no meshes: " + file);
    if (model->skeleton_) {
        // keep only the skinned part
        if (skinnedPart != 0) std::swap(model->parts_[0], model->parts_[skinnedPart]);
        model->parts_.resize(1);
    }
    model->bounds_ = {bmin, bmax};
    return model;
}

int Model::findPart(std::string_view name) const {
    for (std::size_t i = 0; i < parts_.size(); ++i) {
        if (parts_[i].name == name) return static_cast<int>(i);
    }
    return -1;
}

const Model& ModelLibrary::get(const std::string& name) {
    auto it = models_.find(name);
    if (it != models_.end()) return *it->second;
    const std::string path = "models/" + name + ".glb";
    auto model = Model::loadGlb(Assets::readBytes(path), path);
    log::info("model '{}': {} parts, {} vertices{}", name, model->parts().size(), model->vertexCount(),
              model->skinned() ? std::format(", {} joints", model->skeleton().size()) : "");
    return *models_.emplace(name, std::move(model)).first->second;
}

const Model* ModelLibrary::tryGet(const std::string& name) {
    if (missing_.count(name)) return nullptr;
    try {
        return &get(name);
    } catch (const std::exception& e) {
        log::warn("model '{}' unavailable: {}", name, e.what());
        missing_.insert(name);
        return nullptr;
    }
}

}  // namespace ashwa
