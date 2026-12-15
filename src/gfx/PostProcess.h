#pragma once

#include <array>
#include <span>

#include <glm/glm.hpp>

#include "gfx/Camera.h"
#include "gfx/RenderTarget.h"
#include "gfx/Shader.h"

namespace ashwa {

struct Environment;
struct GraphicsSettings;

struct PostInputs {
    GLuint sceneColor = 0;
    GLuint sceneDepth = 0;
    glm::ivec2 sceneSize{1};
    glm::ivec2 outputSize{1};
    const Camera& camera;
    GLuint shadowMap = 0;
    glm::mat4 lightViewProj{1.0f};
    glm::vec2 shadowTile{0.0f};
    const Environment& env;
    std::span<const glm::vec4> lightPosRadius;
    std::span<const glm::vec3> lightColors;
    const GraphicsSettings& settings;
};

/// Screen-space passes after the scene:
///   * ray-marched ambient occlusion (horizon search along screen-space rays in the depth buffer)
///   * ray-marched volumetric light (in-scattering sampled through the shadow map + point lights)
///   * bloom (progressive down/up-sample chain)
///   * composite with ACES tone mapping, then FXAA to the default framebuffer.
class PostProcess {
public:
    PostProcess();
    ~PostProcess();
    PostProcess(const PostProcess&) = delete;
    PostProcess& operator=(const PostProcess&) = delete;

    void run(const PostInputs& in);
    int passCount() const { return passes_; }

private:
    static constexpr int kBloomLevels = 5;

    void ensureTargets(glm::ivec2 sceneSize, glm::ivec2 outputSize);
    void drawFullscreen();
    void bindTexture(int unit, GLuint texture);
    void runAmbientOcclusion(const PostInputs& in);
    void runVolumetrics(const PostInputs& in);
    void runBloom(const PostInputs& in);
    void runComposite(const PostInputs& in);

    Shader aoShader_, blurShader_, volumetricShader_, downShader_, upShader_, compositeShader_, fxaaShader_;
    GLuint vao_ = 0;
    glm::ivec2 sceneSize_{0};
    glm::ivec2 outputSize_{0};
    RenderTarget aoRaw_, aoBlur_, volumetric_, ldr_;
    std::array<RenderTarget, kBloomLevels> bloom_;
    int passes_ = 0;
};

}  // namespace ashwa
