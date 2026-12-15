#include "gfx/Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "core/Log.h"
#include "gfx/PostProcess.h"
#include "world/World.h"

namespace ashwa {
namespace {

void bindInstanceAttributes(GLuint buffer, std::size_t firstInstance) {
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    const auto stride = static_cast<GLsizei>(sizeof(InstanceData));
    const std::size_t base = firstInstance * sizeof(InstanceData);
    for (GLuint col = 0; col < 4; ++col) {
        glVertexAttribPointer(attrib::kInstanceModel + col, 4, GL_FLOAT, GL_FALSE, stride,
                              reinterpret_cast<const void*>(base + col * sizeof(glm::vec4)));
    }
    glVertexAttribPointer(attrib::kInstanceTint, 4, GL_FLOAT, GL_FALSE, stride,
                          reinterpret_cast<const void*>(base + offsetof(InstanceData, tint)));
    glVertexAttribPointer(attrib::kInstanceExtra, 4, GL_FLOAT, GL_FALSE, stride,
                          reinterpret_cast<const void*>(base + offsetof(InstanceData, extra)));
}

GLuint makeTexture(GLenum internalFormat, GLenum format, GLenum type, int w, int h, const void* data, bool linear,
                   bool mipmaps) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(internalFormat), w, h, 0, format, type, data);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (mipmaps) glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    linear ? (mipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR) : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return tex;
}

/// Grid patch over [0,1]^2 with a skirt (y = -1) around its border.
MeshData terrainPatchMesh(int n) {
    MeshData m;
    const auto idx = [n](int x, int z) { return static_cast<std::uint32_t>(z * (n + 1) + x); };
    for (int z = 0; z <= n; ++z) {
        for (int x = 0; x <= n; ++x) {
            Vertex v;
            v.position = {static_cast<float>(x) / static_cast<float>(n), 0.0f, static_cast<float>(z) / static_cast<float>(n)};
            m.vertices.push_back(v);
        }
    }
    for (int z = 0; z < n; ++z) {
        for (int x = 0; x < n; ++x) {
            const std::uint32_t a = idx(x, z), b = idx(x + 1, z), c = idx(x, z + 1), d = idx(x + 1, z + 1);
            m.indices.insert(m.indices.end(), {a, c, b, b, c, d});
        }
    }
    // skirts: duplicate the border one level down
    const auto skirt = [&](std::uint32_t top) {
        Vertex v = m.vertices[top];
        v.position.y = -1.0f;
        m.vertices.push_back(v);
        return static_cast<std::uint32_t>(m.vertices.size() - 1);
    };
    const auto edge = [&](auto&& at, bool flip) {
        for (int i = 0; i < n; ++i) {
            const std::uint32_t a = at(i), b = at(i + 1);
            const std::uint32_t sa = skirt(a), sb = skirt(b);
            if (flip) m.indices.insert(m.indices.end(), {a, b, sa, b, sb, sa});
            else m.indices.insert(m.indices.end(), {a, sa, b, b, sa, sb});
        }
    };
    edge([&](int i) { return idx(i, 0); }, false);
    edge([&](int i) { return idx(i, n); }, true);
    edge([&](int i) { return idx(0, i); }, true);
    edge([&](int i) { return idx(n, i); }, false);
    return m;
}

/// A tuft of `blades` grass blades with `segments` segments each.
MeshData grassTuftMesh(int blades, int segments, std::uint32_t seed) {
    MeshData m;
    std::uint32_t s = seed;
    const auto rnd = [&s]() {
        s = s * 1664525u + 1013904223u;
        return static_cast<float>((s >> 8) & 0xFFFFu) / 65535.0f;
    };
    for (int b = 0; b < blades; ++b) {
        const glm::vec4 c{rnd(), rnd(), rnd(), rnd()};
        const float width = 0.8f + 0.5f * rnd();
        const auto first = static_cast<std::uint32_t>(m.vertices.size());
        for (int i = 0; i <= segments; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(segments);
            for (int side = 0; side < 2; ++side) {
                Vertex v;
                v.position = {side == 0 ? -0.5f : 0.5f, t, 0.0f};
                v.color = c;
                v.uv = {width, t};
                m.vertices.push_back(v);
            }
        }
        Vertex tip;
        tip.position = {0.0f, 1.0f, 0.0f};
        tip.color = c;
        tip.uv = {width, 1.0f};
        // the top row collapses to a point
        m.vertices[m.vertices.size() - 2].position.x = -0.05f;
        m.vertices[m.vertices.size() - 1].position.x = 0.05f;
        for (int i = 0; i < segments; ++i) {
            const std::uint32_t a = first + static_cast<std::uint32_t>(i * 2);
            m.indices.insert(m.indices.end(), {a, a + 1, a + 2, a + 1, a + 3, a + 2});
        }
    }
    return m;
}

}  // namespace

GraphicsSettings GraphicsSettings::high() { return {}; }

GraphicsSettings GraphicsSettings::low() {
    GraphicsSettings s;
    s.rayTracing = false;
    s.shadowMapSize = 2048;
    s.renderScale = 0.85f;
    s.grassDensity = 0.7f;
    s.grassDistance = 0.75f;
    s.drawDistance = 650.0f;
    s.skySteps = 8;
    return s;
}

GraphicsSettings GraphicsSettings::phone() {
    GraphicsSettings s;
    s.rayTracing = false;
    s.bloom = true;
    s.shadowMapSize = 2048;
    s.renderScale = 0.7f;
    s.maxPointLights = 4;
    s.grassDensity = 0.55f;
    s.grassDistance = 0.6f;
    s.drawDistance = 520.0f;
    s.skySteps = 6;
    s.mobile = true;
    return s;
}

bool Renderer::Frustum::sphere(const glm::vec4& s) const {
    for (const glm::vec4& p : planes) {
        if (glm::dot(glm::vec3(p), glm::vec3(s)) + p.w < -s.w) return false;
    }
    return true;
}

Renderer::Frustum Renderer::Frustum::fromMatrix(const glm::mat4& m) {
    Frustum f;
    const glm::vec4 r0{m[0][0], m[1][0], m[2][0], m[3][0]};
    const glm::vec4 r1{m[0][1], m[1][1], m[2][1], m[3][1]};
    const glm::vec4 r2{m[0][2], m[1][2], m[2][2], m[3][2]};
    const glm::vec4 r3{m[0][3], m[1][3], m[2][3], m[3][3]};
    f.planes = {r3 + r0, r3 - r0, r3 + r1, r3 - r1, r3 + r2, r3 - r2};
    for (glm::vec4& p : f.planes) p /= glm::length(glm::vec3(p));
    return f;
}

Renderer::Renderer(const GraphicsSettings& settings)
    : settings_(settings),
      litShader_(Shader::load("lit")),
      skinnedShader_(Shader::load("lit", "#define SKINNED 1\n")),
      shadowShader_(Shader::load("lit", "#define SHADOW_PASS 1\n")),
      shadowSkinnedShader_(Shader::load("lit", "#define SKINNED 1\n#define SHADOW_PASS 1\n")),
      terrainShader_(Shader::load("terrain")),
      terrainShadowShader_(Shader::load("terrain", "#define SHADOW_PASS 1\n")),
      grassShader_(Shader::load("grass")),
      skyShader_(Shader::loadPair("fullscreen", "sky")),
      waterShader_(Shader::load("water")),
      post_(std::make_unique<PostProcess>()) {
    glGenBuffers(1, &dynamicBuffer_);
    glGenBuffers(1, &terrainBuffer_);
    glGenVertexArrays(1, &emptyVao_);
    jointTexture_ = makeTexture(GL_RGBA32F, GL_RGBA, GL_FLOAT, kMaxJoints * 4, kMaxSkinned, nullptr, false, false);
    jointData_.reserve(static_cast<std::size_t>(kMaxJoints * kMaxSkinned));
    createShadowMap();
    buildTerrainMeshes();
    buildGrassMeshes();
}

Renderer::~Renderer() {
    glDeleteBuffers(1, &dynamicBuffer_);
    glDeleteBuffers(1, &terrainBuffer_);
    glDeleteVertexArrays(1, &emptyVao_);
    glDeleteFramebuffers(1, &shadowFbo_);
    const GLuint textures[] = {shadowTexture_, jointTexture_, heightTex_, normalTex_, biomeTex_, grassTex_};
    for (GLuint t : textures) {
        if (t) glDeleteTextures(1, &t);
    }
}

void Renderer::createShadowMap() {
    if (shadowFbo_) glDeleteFramebuffers(1, &shadowFbo_);
    if (shadowTexture_) glDeleteTextures(1, &shadowTexture_);
    shadowTexture_ = createTexture(glm::ivec2(settings_.shadowMapSize), TexFormat::Depth24, false);
    glBindTexture(GL_TEXTURE_2D, shadowTexture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glGenFramebuffers(1, &shadowFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTexture_, 0);
    const GLenum none = GL_NONE;
    glDrawBuffers(1, &none);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        throw std::runtime_error("shadow framebuffer incomplete");
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::applySettings(const GraphicsSettings& settings) {
    const bool shadowChanged = settings.shadowMapSize != settings_.shadowMapSize;
    const bool grassChanged = settings.grassDensity != settings_.grassDensity;
    settings_ = settings;
    if (shadowChanged) createShadowMap();
    if (grassChanged) buildGrassMeshes();
    scene_ = RenderTarget{};
}

void Renderer::buildTerrainMeshes() {
    const int cells[] = {32, 16, 8, 4};
    for (std::size_t i = 0; i < terrainLod_.size(); ++i) terrainLod_[i] = terrainPatchMesh(cells[i]).upload();
    waterQuad_ = terrainPatchMesh(8).upload();
}

void Renderer::buildGrassMeshes() {
    const float d = settings_.grassDensity;
    grassTuft_[0] = grassTuftMesh(d < 0.8f ? 6 : 10, 5, 17u).upload();
    grassTuft_[1] = grassTuftMesh(6, 3, 31u).upload();
    grassTuft_[2] = grassTuftMesh(3, 2, 47u).upload();
}

float Renderer::grassFarDistance() const { return 125.0f * settings_.grassDistance; }

void Renderer::setWorld(const World& world) {
    world_ = &world;
    const Heightfield& hf = world.terrain();
    heightRes_ = hf.resolution();
    worldSize_ = hf.size();
    const GLuint old[] = {heightTex_, normalTex_, biomeTex_, grassTex_};
    for (GLuint t : old) {
        if (t) glDeleteTextures(1, &t);
    }
    heightTex_ = makeTexture(GL_R32F, GL_RED, GL_FLOAT, heightRes_, heightRes_, hf.data().data(), false, false);

    std::vector<std::uint8_t> normals(static_cast<std::size_t>(heightRes_) * static_cast<std::size_t>(heightRes_) * 4);
    for (int z = 0; z < heightRes_; ++z) {
        for (int x = 0; x < heightRes_; ++x) {
            const float e = hf.spacing();
            const glm::vec3 n = glm::normalize(glm::vec3(-(hf.at(x + 1, z) - hf.at(x - 1, z)), 2.0f * e,
                                                         -(hf.at(x, z + 1) - hf.at(x, z - 1))));
            const std::size_t i = (static_cast<std::size_t>(z) * static_cast<std::size_t>(heightRes_) + static_cast<std::size_t>(x)) * 4;
            normals[i + 0] = static_cast<std::uint8_t>((n.x * 0.5f + 0.5f) * 255.0f);
            normals[i + 1] = static_cast<std::uint8_t>((n.y * 0.5f + 0.5f) * 255.0f);
            normals[i + 2] = static_cast<std::uint8_t>((n.z * 0.5f + 0.5f) * 255.0f);
            normals[i + 3] = 255;
        }
    }
    normalTex_ = makeTexture(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, heightRes_, heightRes_, normals.data(), true, true);

    const int br = world.grassDensity().resolution();
    std::vector<std::uint8_t> biome(static_cast<std::size_t>(br) * static_cast<std::size_t>(br) * 4);
    for (std::size_t i = 0; i < static_cast<std::size_t>(br) * static_cast<std::size_t>(br); ++i) {
        biome[i * 4 + 0] = world.grassDensity().data()[i];
        biome[i * 4 + 1] = world.flowers().data()[i];
        biome[i * 4 + 2] = world.dryness().data()[i];
        biome[i * 4 + 3] = world.pathMask().data()[i];
    }
    biomeTex_ = makeTexture(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, br, br, biome.data(), true, true);
    const int gr = world.grassMap().resolution();
    grassTex_ = makeTexture(GL_R8, GL_RED, GL_UNSIGNED_BYTE, gr, gr, world.grassMap().data().data(), true, false);

    // terrain patches with height bounds for culling
    patches_.clear();
    const int count = static_cast<int>(std::ceil(worldSize_ / patchSize_));
    for (int pz = 0; pz < count; ++pz) {
        for (int px = 0; px < count; ++px) {
            const glm::vec2 origin{static_cast<float>(px) * patchSize_ - worldSize_ * 0.5f,
                                   static_cast<float>(pz) * patchSize_ - worldSize_ * 0.5f};
            float lo = 1e9f, hi = -1e9f;
            for (float z = 0.0f; z <= patchSize_; z += patchSize_ / 8.0f) {
                for (float x = 0.0f; x <= patchSize_; x += patchSize_ / 8.0f) {
                    const float h = hf.height(origin.x + x, origin.y + z);
                    lo = std::min(lo, h);
                    hi = std::max(hi, h);
                }
            }
            patches_.push_back({origin, lo - 4.0f, hi + 2.0f});
        }
    }
    lakes_.clear();
    for (const Lake& lake : world.lakes()) lakes_.emplace_back(lake.center, lake.radius * 1.9f, world.waterLevel());
    log::info("world uploaded: height {0}x{0}, biome {1}x{1}, grass {2}x{2}, {3} terrain patches", heightRes_, br, gr, patches_.size());
}

void Renderer::updateGrass(const World& world, const glm::ivec4& rect) {
    if (!grassTex_) return;
    const int res = world.grassMap().resolution();
    const int x0 = std::clamp(rect.x, 0, res - 1), z0 = std::clamp(rect.y, 0, res - 1);
    const int x1 = std::clamp(rect.z, 0, res - 1), z1 = std::clamp(rect.w, 0, res - 1);
    glBindTexture(GL_TEXTURE_2D, grassTex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, res);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, x0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, z0);
    glTexSubImage2D(GL_TEXTURE_2D, 0, x0, z0, x1 - x0 + 1, z1 - z0 + 1, GL_RED, GL_UNSIGNED_BYTE, world.grassMap().data().data());
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
}

void Renderer::ensureTargets() {
    const glm::ivec2 size = glm::max(glm::ivec2(glm::vec2(viewport_) * settings_.renderScale), glm::ivec2(1));
    if (scene_.valid() && scene_.size() == size) return;
    scene_ = RenderTarget(size, TexFormat::RGBA16F, true);
    sceneCopy_ = RenderTarget(size, TexFormat::RGBA16F, true);
}

void Renderer::beginFrame(const Camera& camera, const Environment& env, glm::ivec2 viewport) {
    camera_ = camera;
    env_ = env;
    viewport_ = glm::max(viewport, glm::ivec2(1));
    frustum_ = Frustum::fromMatrix(camera.viewProjection());
    for (Batch& b : batches_) {
        b.instances.clear();
        b.spheres.clear();
    }
    lights_.clear();
    jointData_.clear();
    skinnedRows_ = 0;
    stats_ = {};
    if (settings_.mobile) cascadeSplits_ = {10.0f, 32.0f, 95.0f};
    else cascadeSplits_ = {12.0f, 42.0f, 140.0f};
}

void Renderer::addLight(const PointLight& light) { lights_.push_back(light); }

void Renderer::setInteractors(std::span<const GrassInteractor> interactors) {
    interactors_.assign(interactors.begin(), interactors.end());
}

void Renderer::submit(const Mesh& mesh, const glm::mat4& model, const glm::vec4& tint, std::uint32_t flags,
                      const glm::vec4& extra) {
    const BatchKey key{&mesh, flags};
    auto it = batchLookup_.find(key);
    if (it == batchLookup_.end()) {
        it = batchLookup_.emplace(key, batches_.size()).first;
        Batch b;
        b.mesh = &mesh;
        b.flags = flags;
        batches_.push_back(std::move(b));
    }
    Batch& b = batches_[it->second];
    b.instances.push_back({model, tint, extra});
    const Bounds& bounds = mesh.bounds();
    const glm::vec3 c = glm::vec3(model * glm::vec4(bounds.center(), 1.0f));
    const float scale = std::max({glm::length(glm::vec3(model[0])), glm::length(glm::vec3(model[1])), glm::length(glm::vec3(model[2]))});
    b.spheres.emplace_back(c, bounds.radius() * scale + 0.5f);
}

void Renderer::submitModel(const Model& model, const glm::mat4& world, const glm::vec4& tint, std::uint32_t flags,
                           const glm::vec4& extra, const glm::mat4* partOverride, int overridePart) {
    const auto& parts = model.parts();
    for (std::size_t i = 0; i < parts.size(); ++i) {
        glm::mat4 m = world * parts[i].bind;
        if (partOverride && static_cast<int>(i) == overridePart) m = m * *partOverride;
        submit(parts[i].mesh, m, tint, flags, extra);
    }
}

void Renderer::submitSkinned(const Model& model, std::span<const glm::mat4> skin, const glm::vec4& tint,
                             std::uint32_t flags) {
    if (!model.skinned() || skinnedRows_ >= kMaxSkinned) return;
    const int row = skinnedRows_++;
    const std::size_t joints = std::min<std::size_t>(skin.size(), kMaxJoints);
    jointData_.resize(static_cast<std::size_t>(row + 1) * kMaxJoints, glm::mat4(1.0f));
    std::copy_n(skin.begin(), joints, jointData_.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(row) * kMaxJoints));
    // bounds: the root joint's position, radius from the bind-pose model bounds
    glm::mat4 placement(1.0f);
    placement[3] = skin.empty() ? glm::vec4(0, 0, 0, 1) : glm::vec4(glm::vec3(skin[0] * glm::vec4(model.skeleton().restPosition(0), 1.0f)), 1.0f);
    const BatchKey key{&model.parts()[0].mesh, flags | draw::kSkinned};
    auto it = batchLookup_.find(key);
    if (it == batchLookup_.end()) {
        it = batchLookup_.emplace(key, batches_.size()).first;
        Batch b;
        b.mesh = key.mesh;
        b.flags = key.flags;
        batches_.push_back(std::move(b));
    }
    Batch& b = batches_[it->second];
    b.instances.push_back({glm::mat4(1.0f), tint, glm::vec4(static_cast<float>(row), 0.0f, 0.0f, 0.0f)});
    b.spheres.emplace_back(glm::vec3(placement[3]), model.bounds().radius() * 1.3f + 0.5f);
    stats_.skinned++;
}

void Renderer::computeCascades() {
    const glm::mat4& proj = camera_.projection();
    const float tanY = 1.0f / proj[1][1];
    const float aspect = proj[1][1] / proj[0][0];
    const glm::vec3 pos = camera_.position();
    const glm::vec3 fwd = camera_.forward(), right = camera_.right(), up = camera_.up();
    const glm::vec3 sun = glm::normalize(env_.sunDirection);
    const glm::vec3 lightUp = std::abs(sun.y) > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
    const glm::mat4 lightView = glm::lookAt(glm::vec3(0.0f), -sun, lightUp);
    const int tile = settings_.shadowMapSize / 2;
    float nearD = 0.1f;
    for (int c = 0; c < 3; ++c) {
        const float farD = cascadeSplits_[c];
        glm::vec3 corners[8];
        int k = 0;
        for (float d : {nearD, farD}) {
            const float h = d * tanY, w = h * aspect;
            const glm::vec3 center = pos + fwd * d;
            for (float sy : {-1.0f, 1.0f}) {
                for (float sx : {-1.0f, 1.0f}) corners[k++] = center + right * (w * sx) + up * (h * sy);
            }
        }
        glm::vec3 center(0.0f);
        for (const glm::vec3& p : corners) center += p;
        center /= 8.0f;
        float radius = 0.0f;
        for (const glm::vec3& p : corners) radius = std::max(radius, glm::length(p - center));
        radius = std::ceil(radius * 1.05f);
        glm::vec4 ls = lightView * glm::vec4(center, 1.0f);
        const float texel = 2.0f * radius / static_cast<float>(tile);
        ls.x = std::floor(ls.x / texel) * texel;
        ls.y = std::floor(ls.y / texel) * texel;
        const glm::mat4 lightProj = glm::ortho(ls.x - radius, ls.x + radius, ls.y - radius, ls.y + radius, -ls.z - 500.0f,
                                               -ls.z + radius + 60.0f);
        cascadeViewProj_[static_cast<std::size_t>(c)] = lightProj * lightView;
        nearD = farD * 0.9f;
    }
}

void Renderer::uploadDynamic() {
    uploadScratch_.clear();
    std::array<Frustum, 4> frusta;
    frusta[0] = frustum_;
    for (int c = 0; c < 3; ++c) frusta[static_cast<std::size_t>(c + 1)] = Frustum::fromMatrix(cascadeViewProj_[static_cast<std::size_t>(c)]);
    for (Batch& b : batches_) {
        for (int pass = 0; pass < 4; ++pass) {
            const auto p = static_cast<std::size_t>(pass);
            b.first[p] = uploadScratch_.size();
            b.count[p] = 0;
            if (pass > 0 && (b.flags & draw::kNoShadow)) continue;
            for (std::size_t i = 0; i < b.instances.size(); ++i) {
                if (!frusta[p].sphere(b.spheres[i])) continue;
                uploadScratch_.push_back(b.instances[i]);
                ++b.count[p];
            }
        }
    }
    glBindBuffer(GL_ARRAY_BUFFER, dynamicBuffer_);
    const std::size_t bytes = uploadScratch_.size() * sizeof(InstanceData);
    if (bytes > dynamicCapacity_) dynamicCapacity_ = bytes * 2;
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(std::max<std::size_t>(dynamicCapacity_, 256)), nullptr, GL_STREAM_DRAW);
    if (bytes > 0) glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(bytes), uploadScratch_.data());
}

void Renderer::uploadJoints() {
    if (skinnedRows_ == 0) return;
    glBindTexture(GL_TEXTURE_2D, jointTexture_);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kMaxJoints * 4, skinnedRows_, GL_RGBA, GL_FLOAT, jointData_.data());
}

void Renderer::drawInstanced(const Mesh& mesh, GLuint buffer, std::size_t firstInstance, GLsizei count) {
    if (count <= 0) return;
    mesh.bind();
    bindInstanceAttributes(buffer, firstInstance);
    glDrawElementsInstanced(GL_TRIANGLES, mesh.indexCount(), GL_UNSIGNED_INT, nullptr, count);
    stats_.drawCalls++;
    stats_.instances += count;
}

void Renderer::setFrameUniforms(Shader& s, const glm::mat4& viewProj) {
    s.use();
    s.set("u_viewProj", viewProj);
    s.set("u_view", camera_.view());
    s.set("u_cameraPos", camera_.position());
    s.set("u_time", env_.time);
    s.set("u_sunDir", glm::normalize(env_.sunDirection));
    s.set("u_sunColor", env_.sunColor);
    s.set("u_skyAmbient", env_.skyAmbient);
    s.set("u_groundAmbient", env_.groundAmbient);
    s.set("u_fogColor", env_.fogColor);
    s.set("u_fogSunColor", env_.fogSunColor);
    s.set("u_fogDensity", env_.fogDensity);
    s.set("u_night", env_.night);
    s.set("u_wind", env_.wind);
    s.set("u_shadowMap", 0);
    s.setArray("u_cascadeViewProj", std::span<const glm::mat4>(cascadeViewProj_));
    s.set("u_cascadeSplits", cascadeSplits_);
    s.set("u_shadowTexel", 1.0f / static_cast<float>(settings_.shadowMapSize));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, shadowTexture_);
}

void Renderer::bindWorldTextures(Shader& s) {
    s.set("u_height", 1);
    s.set("u_normalMap", 2);
    s.set("u_biome", 3);
    s.set("u_grass", 4);
    s.set("u_worldSize", worldSize_);
    s.set("u_heightRes", heightRes_);
    const GLuint tex[] = {heightTex_, normalTex_, biomeTex_, grassTex_};
    for (int i = 0; i < 4; ++i) {
        glActiveTexture(static_cast<GLenum>(GL_TEXTURE1 + i));
        glBindTexture(GL_TEXTURE_2D, tex[i]);
    }
    glActiveTexture(GL_TEXTURE0);
}

void Renderer::renderTerrain(Shader& shader, const Frustum& frustum, bool shadow) {
    if (!world_) return;
    const glm::vec3 eye = camera_.position();
    std::array<std::vector<InstanceData>, 4> lists;
    for (const TerrainPatch& p : patches_) {
        const glm::vec3 center{p.origin.x + patchSize_ * 0.5f, (p.minH + p.maxH) * 0.5f, p.origin.y + patchSize_ * 0.5f};
        const float radius = glm::length(glm::vec3(patchSize_ * 0.5f, (p.maxH - p.minH) * 0.5f, patchSize_ * 0.5f));
        if (!frustum.sphere(glm::vec4(center, radius))) continue;
        const float dist = glm::length(glm::vec2(center.x - eye.x, center.z - eye.z));
        std::size_t lod = dist < 160.0f ? 0 : dist < 420.0f ? 1 : dist < 900.0f ? 2 : 3;
        if (shadow) lod = std::max<std::size_t>(lod, 1);
        InstanceData inst;
        inst.extra = {p.origin.x, p.origin.y, patchSize_, 0.0f};
        lists[lod].push_back(inst);
    }
    terrainScratch_.clear();
    std::array<std::size_t, 4> first{};
    for (std::size_t l = 0; l < 4; ++l) {
        first[l] = terrainScratch_.size();
        terrainScratch_.insert(terrainScratch_.end(), lists[l].begin(), lists[l].end());
    }
    glBindBuffer(GL_ARRAY_BUFFER, terrainBuffer_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(std::max<std::size_t>(terrainScratch_.size(), 1) * sizeof(InstanceData)),
                 terrainScratch_.data(), GL_STREAM_DRAW);
    shader.use();
    bindWorldTextures(shader);
    shader.set("u_grassFar", grassFarDistance());
    for (std::size_t l = 0; l < 4; ++l) {
        drawInstanced(terrainLod_[l], terrainBuffer_, first[l], static_cast<GLsizei>(lists[l].size()));
        if (!shadow) stats_.terrainPatches += static_cast<int>(lists[l].size());
    }
}

void Renderer::renderBatches(int pass, bool shadow) {
    const auto p = static_cast<std::size_t>(pass);
    for (int skinned = 0; skinned < 2; ++skinned) {
        Shader& s = shadow ? (skinned ? shadowSkinnedShader_ : shadowShader_) : (skinned ? skinnedShader_ : litShader_);
        bool bound = false;
        for (const Batch& b : batches_) {
            if (((b.flags & draw::kSkinned) != 0) != (skinned == 1) || b.count[p] == 0) continue;
            if (!bound) {
                s.use();
                if (skinned) {
                    s.set("u_joints", 5);
                    glActiveTexture(GL_TEXTURE5);
                    glBindTexture(GL_TEXTURE_2D, jointTexture_);
                    glActiveTexture(GL_TEXTURE0);
                }
                bound = true;
            }
            if (!shadow) {
                if (skinned || (b.flags & draw::kTwoSided)) glDisable(GL_CULL_FACE);
                else glEnable(GL_CULL_FACE);
            }
            drawInstanced(*b.mesh, dynamicBuffer_, b.first[p], b.count[p]);
        }
    }
    glDisable(GL_CULL_FACE);
}

void Renderer::renderShadows() {
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
    glViewport(0, 0, settings_.shadowMapSize, settings_.shadowMapSize);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.6f, 3.0f);
    const int tile = settings_.shadowMapSize / 2;
    if (env_.sunDirection.y > 0.02f) {
        for (int c = 0; c < 3; ++c) {
            glViewport((c % 2) * tile, (c / 2) * tile, tile, tile);
            const glm::mat4& vp = cascadeViewProj_[static_cast<std::size_t>(c)];
            setFrameUniforms(shadowShader_, vp);
            setFrameUniforms(shadowSkinnedShader_, vp);
            renderBatches(c + 1, true);
            if (c > 0) {
                setFrameUniforms(terrainShadowShader_, vp);
                renderTerrain(terrainShadowShader_, Frustum::fromMatrix(vp), true);
            }
        }
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::renderSky() {
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    skyShader_.use();
    setFrameUniforms(skyShader_, camera_.viewProjection());
    skyShader_.set("u_invViewProj", glm::inverse(camera_.viewProjection()));
    skyShader_.set("u_trueSunDir", glm::normalize(env_.trueSunDirection));
    skyShader_.set("u_moonDir", glm::normalize(env_.moonDirection));
    skyShader_.set("u_sunIntensity", env_.sunIntensity);
    skyShader_.set("u_cloudCover", env_.cloudCover);
    skyShader_.set("u_skyExposure", env_.skyExposure);
    skyShader_.set("u_skySteps", settings_.skySteps);
    glBindVertexArray(emptyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    stats_.drawCalls++;
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}

void Renderer::renderGrass() {
    if (!world_) return;
    glDisable(GL_CULL_FACE);
    Shader& s = grassShader_;
    setFrameUniforms(s, camera_.viewProjection());
    bindWorldTextures(s);
    std::vector<glm::vec4> inter;
    for (const GrassInteractor& g : interactors_) {
        if (inter.size() >= 12) break;
        inter.emplace_back(g.position, g.radius, g.strength);
    }
    s.set("u_interactorCount", static_cast<int>(inter.size()));
    s.setArray("u_interactors", std::span<const glm::vec4>(inter));
    const glm::vec3 eye = camera_.position();
    const glm::vec2 center{eye.x, eye.z};
    s.set("u_ringCenter", center);
    const float dens = std::max(0.3f, settings_.grassDensity);
    const float dist = settings_.grassDistance;
    const float spacing[3] = {0.30f / std::sqrt(dens), 0.7f / std::sqrt(dens), 1.5f / std::sqrt(dens)};
    const float outer[3] = {22.0f * dist, 55.0f * dist, grassFarDistance()};
    const float width[3] = {0.034f, 0.06f, 0.13f};
    const int dim = 24;
    const float bladeHeight = 0.62f;
    s.set("u_bladeHeight", bladeHeight);
    // don't draw grass when the camera is far above it
    const float groundH = world_->height(center);
    if (eye.y - groundH > outer[2]) return;
    float inner = 0.0f;
    for (int r = 0; r < 3; ++r) {
        s.set("u_spacing", spacing[r]);
        s.set("u_blockDim", dim);
        s.set("u_innerHalf", inner);
        s.set("u_outerHalf", outer[r]);
        s.set("u_bladeWidth", width[r] * (spacing[r] / (0.30f / std::sqrt(dens))) * 0.6f + width[r] * 0.4f);
        s.set("u_grassShadows", r < 2 ? 1 : 0);
        const float block = spacing[r] * static_cast<float>(dim);
        const int lo_x = static_cast<int>(std::floor((center.x - outer[r]) / block));
        const int hi_x = static_cast<int>(std::floor((center.x + outer[r]) / block));
        const int lo_z = static_cast<int>(std::floor((center.y - outer[r]) / block));
        const int hi_z = static_cast<int>(std::floor((center.y + outer[r]) / block));
        grassTuft_[static_cast<std::size_t>(r)].bind();
        for (int bz = lo_z; bz <= hi_z; ++bz) {
            for (int bx = lo_x; bx <= hi_x; ++bx) {
                const glm::vec2 origin{static_cast<float>(bx) * block, static_cast<float>(bz) * block};
                const glm::vec2 mid = origin + glm::vec2(block * 0.5f);
                // skip blocks entirely inside the inner ring
                const glm::vec2 dmin = glm::abs(origin - center), dmax = glm::abs(origin + glm::vec2(block) - center);
                if (std::max(dmin.x, dmax.x) < inner && std::max(dmin.y, dmax.y) < inner) continue;
                const float h = world_->height(mid);
                if (!frustum_.sphere(glm::vec4(mid.x, h + 0.5f, mid.y, block * 0.75f + 2.0f))) continue;
                s.set("u_blockOrigin", origin);
                glDrawElementsInstanced(GL_TRIANGLES, grassTuft_[static_cast<std::size_t>(r)].indexCount(), GL_UNSIGNED_INT,
                                        nullptr, dim * dim);
                stats_.drawCalls++;
                stats_.grassBlocks++;
            }
        }
        inner = outer[r];
    }
}

void Renderer::renderWater() {
    if (lakes_.empty()) return;
    std::vector<InstanceData> visible;
    for (const glm::vec4& l : lakes_) {
        if (!frustum_.sphere(glm::vec4(l.x, l.w, l.y, l.z * 1.42f))) continue;
        InstanceData inst;
        inst.extra = l;
        visible.push_back(inst);
    }
    if (visible.empty()) return;
    // the water reads the opaque scene (colour + depth) for refraction and reflections
    glBindFramebuffer(GL_READ_FRAMEBUFFER, scene_.fbo());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sceneCopy_.fbo());
    const glm::ivec2 sz = scene_.size();
    glBlitFramebuffer(0, 0, sz.x, sz.y, 0, 0, sz.x, sz.y, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    scene_.bind();

    glBindBuffer(GL_ARRAY_BUFFER, terrainBuffer_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(visible.size() * sizeof(InstanceData)), visible.data(), GL_STREAM_DRAW);
    Shader& s = waterShader_;
    setFrameUniforms(s, camera_.viewProjection());
    s.set("u_sceneColor", 6);
    s.set("u_sceneDepth", 7);
    s.set("u_proj", camera_.projection());
    s.set("u_invProj", glm::inverse(camera_.projection()));
    s.set("u_resolution", glm::vec2(sz));
    s.set("u_ssr", settings_.rayTracing ? 1 : 0);
    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_2D, sceneCopy_.color());
    glActiveTexture(GL_TEXTURE7);
    glBindTexture(GL_TEXTURE_2D, sceneCopy_.depth());
    glActiveTexture(GL_TEXTURE0);
    glDisable(GL_CULL_FACE);
    drawInstanced(waterQuad_, terrainBuffer_, 0, static_cast<GLsizei>(visible.size()));
}

void Renderer::renderScene() {
    ensureTargets();
    computeCascades();
    uploadDynamic();
    uploadJoints();

    // nearest lights to the camera, up to the budget
    const glm::vec3 eye = camera_.position();
    std::sort(lights_.begin(), lights_.end(), [&](const PointLight& a, const PointLight& b) {
        return glm::dot(a.position - eye, a.position - eye) < glm::dot(b.position - eye, b.position - eye);
    });
    if (static_cast<int>(lights_.size()) > settings_.maxPointLights) lights_.resize(static_cast<std::size_t>(settings_.maxPointLights));
    lightPosRadius_.clear();
    lightColors_.clear();
    for (const PointLight& l : lights_) {
        lightPosRadius_.emplace_back(l.position, l.radius);
        lightColors_.push_back(l.color);
    }
    stats_.lights = static_cast<int>(lights_.size());

    renderShadows();

    scene_.bind();
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    renderSky();
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_BLEND);

    setFrameUniforms(terrainShader_, camera_.viewProjection());
    renderTerrain(terrainShader_, frustum_, false);

    for (Shader* s : {&litShader_, &skinnedShader_}) {
        setFrameUniforms(*s, camera_.viewProjection());
        s->set("u_emissiveScale", env_.emissive);
        s->set("u_lightCount", static_cast<int>(lights_.size()));
        s->setArray("u_lightPosRadius", std::span<const glm::vec4>(lightPosRadius_));
        s->setArray("u_lightColor", std::span<const glm::vec3>(lightColors_));
    }
    renderBatches(0, false);
    renderGrass();
    renderWater();
    glDisable(GL_CULL_FACE);
    // scene_ stays bound so particles can be drawn on top before present()
}

void Renderer::present() {
    const PostInputs inputs{scene_.color(), scene_.depth(), scene_.size(), viewport_, camera_, shadowTexture_,
                            cascadeViewProj_[2], glm::vec2(0.0f, 0.5f), env_, lightPosRadius_, lightColors_, settings_};
    post_->run(inputs);
}

}  // namespace ashwa
