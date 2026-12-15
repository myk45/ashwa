#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "gfx/Camera.h"
#include "gfx/Mesh.h"
#include "gfx/Model.h"
#include "gfx/RenderTarget.h"
#include "gfx/Shader.h"

namespace ashwa {

class PostProcess;
class World;

/// Per-instance GPU data (attrib::kInstanceModel / kInstanceTint / kInstanceExtra).
struct InstanceData {
    glm::mat4 model{1.0f};
    glm::vec4 tint{1.0f};
    glm::vec4 extra{0.0f};  // x: joint row (skinned), y: wind sway, z: seed
};

namespace draw {
inline constexpr std::uint32_t kDefault = 0;
inline constexpr std::uint32_t kNoShadow = 1u << 0;
inline constexpr std::uint32_t kSkinned = 1u << 1;
inline constexpr std::uint32_t kTwoSided = 1u << 2;
}  // namespace draw

/// Quality knobs. `rayTracing` enables the screen-space ray-marched effects (ambient
/// occlusion, volumetric light, water reflections).
struct GraphicsSettings {
    bool rayTracing = true;
    bool bloom = true;
    bool fxaa = true;
    int shadowMapSize = 4096;   // the cascade atlas (2x2 tiles)
    float renderScale = 1.0f;
    int maxPointLights = 8;
    float grassDensity = 1.0f;  // scales blade spacing
    float grassDistance = 1.0f; // scales the grass rings
    float drawDistance = 900.0f;
    int skySteps = 12;
    bool mobile = false;

    static GraphicsSettings high();
    static GraphicsSettings low();
    static GraphicsSettings phone();
};

struct PointLight {
    glm::vec3 position{0.0f};
    float radius = 8.0f;
    glm::vec3 color{1.0f};
};

/// Sky and light for one frame (linear colours).
struct Environment {
    glm::vec3 sunDirection{0.4f, 0.8f, 0.3f};  // key light: the sun, or the moon at night
    glm::vec3 sunColor{3.0f};
    glm::vec3 trueSunDirection{0.4f, 0.8f, 0.3f};
    glm::vec3 moonDirection{-0.4f, 0.6f, -0.3f};
    float sunIntensity = 20.0f;
    glm::vec3 skyAmbient{0.35f, 0.42f, 0.55f};
    glm::vec3 groundAmbient{0.2f, 0.18f, 0.12f};
    glm::vec3 fogColor{0.7f, 0.8f, 0.9f};
    glm::vec3 fogSunColor{0.9f, 0.8f, 0.7f};
    float fogDensity = 0.0012f;
    float cloudCover = 0.35f;
    glm::vec2 wind{0.6f, 0.2f};
    float time = 0.0f;
    float night = 0.0f;
    float emissive = 0.0f;
    float exposure = 1.0f;
    float skyExposure = 1.0f;
    float volumetric = 0.015f;
};

struct RenderStats {
    int drawCalls = 0;
    int instances = 0;
    int grassBlocks = 0;
    int terrainPatches = 0;
    int skinned = 0;
    int lights = 0;
};

/// A grass/obstacle pusher (hoof, body) in world XZ.
struct GrassInteractor {
    glm::vec2 position;
    float radius;
    float strength;
};

/// HDR forward renderer for the open world: cascaded sun shadows, heightmap terrain with
/// LOD, GPU grass rings, instanced props, GPU-skinned characters, physical sky, SSR water,
/// then post-processing (AO, volumetric light, bloom, tone mapping, FXAA).
class Renderer {
public:
    explicit Renderer(const GraphicsSettings& settings);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void applySettings(const GraphicsSettings& settings);
    const GraphicsSettings& settings() const { return settings_; }

    /// Uploads the terrain, biome and grass maps and the lakes.
    void setWorld(const World& world);
    /// Re-uploads part of the edible grass map (texel rect x0, z0, x1, z1 inclusive).
    void updateGrass(const World& world, const glm::ivec4& rect);

    void beginFrame(const Camera& camera, const Environment& env, glm::ivec2 viewport);
    void addLight(const PointLight& light);
    void setInteractors(std::span<const GrassInteractor> interactors);

    void submit(const Mesh& mesh, const glm::mat4& model, const glm::vec4& tint = glm::vec4(1.0f),
                std::uint32_t flags = draw::kDefault, const glm::vec4& extra = glm::vec4(0.0f));
    void submitModel(const Model& model, const glm::mat4& world, const glm::vec4& tint = glm::vec4(1.0f),
                     std::uint32_t flags = draw::kDefault, const glm::vec4& extra = glm::vec4(0.0f),
                     const glm::mat4* partOverride = nullptr, int overridePart = -1);
    /// `skin` are the joint matrices with the world transform already applied.
    void submitSkinned(const Model& model, std::span<const glm::mat4> skin, const glm::vec4& tint = glm::vec4(1.0f),
                       std::uint32_t flags = draw::kDefault);

    void renderScene();
    void present();

    const RenderStats& stats() const { return stats_; }
    const Camera& camera() const { return camera_; }
    float grassFarDistance() const;

private:
    struct Batch {
        const Mesh* mesh = nullptr;
        std::uint32_t flags = 0;
        std::vector<InstanceData> instances;
        std::vector<glm::vec4> spheres;
        std::array<std::size_t, 4> first{};
        std::array<GLsizei, 4> count{};
    };
    struct BatchKey {
        const Mesh* mesh;
        std::uint32_t flags;
        bool operator==(const BatchKey&) const = default;
    };
    struct BatchKeyHash {
        std::size_t operator()(const BatchKey& k) const {
            return std::hash<const void*>()(k.mesh) ^ (static_cast<std::size_t>(k.flags) * 0x9E3779B97F4A7C15ull);
        }
    };
    struct Frustum {
        std::array<glm::vec4, 6> planes;
        bool sphere(const glm::vec4& s) const;
        static Frustum fromMatrix(const glm::mat4& m);
    };
    struct TerrainPatch {
        glm::vec2 origin;
        float minH, maxH;
    };

    void createShadowMap();
    void ensureTargets();
    void computeCascades();
    void uploadDynamic();
    void uploadJoints();
    void renderShadows();
    void renderSky();
    void renderTerrain(Shader& shader, const Frustum& frustum, bool shadow);
    void renderBatches(int pass, bool shadow);
    void renderGrass();
    void renderWater();
    void drawInstanced(const Mesh& mesh, GLuint buffer, std::size_t firstInstance, GLsizei count);
    void setFrameUniforms(Shader& shader, const glm::mat4& viewProj);
    void bindWorldTextures(Shader& shader);
    void buildTerrainMeshes();
    void buildGrassMeshes();

    GraphicsSettings settings_;
    Shader litShader_, skinnedShader_, shadowShader_, shadowSkinnedShader_;
    Shader terrainShader_, terrainShadowShader_, grassShader_, skyShader_, waterShader_;
    std::unique_ptr<PostProcess> post_;

    std::vector<Batch> batches_;
    std::unordered_map<BatchKey, std::size_t, BatchKeyHash> batchLookup_;
    std::vector<InstanceData> uploadScratch_;
    GLuint dynamicBuffer_ = 0;
    std::size_t dynamicCapacity_ = 0;
    GLuint emptyVao_ = 0;

    // skinning
    static constexpr int kMaxJoints = 64;
    static constexpr int kMaxSkinned = 128;
    GLuint jointTexture_ = 0;
    std::vector<glm::mat4> jointData_;
    int skinnedRows_ = 0;

    // shadows
    GLuint shadowFbo_ = 0;
    GLuint shadowTexture_ = 0;
    std::array<glm::mat4, 3> cascadeViewProj_{};
    glm::vec3 cascadeSplits_{12.0f, 40.0f, 130.0f};

    // world
    const World* world_ = nullptr;
    GLuint heightTex_ = 0, normalTex_ = 0, biomeTex_ = 0, grassTex_ = 0;
    int heightRes_ = 0;
    float worldSize_ = 1.0f;
    std::array<Mesh, 4> terrainLod_;
    std::vector<TerrainPatch> patches_;
    float patchSize_ = 64.0f;
    std::array<Mesh, 3> grassTuft_;
    Mesh waterQuad_;
    std::vector<glm::vec4> lakes_;  // center xz, half size, level
    GLuint terrainBuffer_ = 0;
    std::vector<InstanceData> terrainScratch_;

    std::vector<GrassInteractor> interactors_;

    RenderTarget scene_;
    RenderTarget sceneCopy_;

    std::vector<PointLight> lights_;
    std::vector<glm::vec4> lightPosRadius_;
    std::vector<glm::vec3> lightColors_;

    Camera camera_;
    Frustum frustum_{};
    Environment env_;
    glm::ivec2 viewport_{1, 1};
    RenderStats stats_;
};

}  // namespace ashwa
