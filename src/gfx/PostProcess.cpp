#include "gfx/PostProcess.h"

#include <algorithm>

#include <glm/gtc/matrix_transform.hpp>

#include "core/Paths.h"
#include "gfx/Renderer.h"

namespace ashwa {
namespace {
/// Every post pass is a fullscreen triangle with its own fragment shader.
Shader fullscreenShader(const std::string& name) {
    return Shader::fromSource(Assets::readText("shaders/fullscreen.vert"), Assets::readText("shaders/" + name + ".frag"),
                              name);
}
}  // namespace

PostProcess::PostProcess()
    : aoShader_(fullscreenShader("post_ao")),
      blurShader_(fullscreenShader("post_blur")),
      volumetricShader_(fullscreenShader("post_volumetric")),
      downShader_(fullscreenShader("post_bloom_down")),
      upShader_(fullscreenShader("post_bloom_up")),
      compositeShader_(fullscreenShader("post_composite")),
      fxaaShader_(fullscreenShader("post_fxaa")) {
    glGenVertexArrays(1, &vao_);
}

PostProcess::~PostProcess() { glDeleteVertexArrays(1, &vao_); }

void PostProcess::ensureTargets(glm::ivec2 sceneSize, glm::ivec2 outputSize) {
    if (sceneSize != sceneSize_) {
        sceneSize_ = sceneSize;
        const glm::ivec2 half = glm::max(sceneSize / 2, glm::ivec2(1));
        aoRaw_ = RenderTarget(half, TexFormat::RGBA8, false);
        aoBlur_ = RenderTarget(half, TexFormat::RGBA8, false);
        volumetric_ = RenderTarget(glm::max(sceneSize / 4, glm::ivec2(1)), TexFormat::RGBA16F, true);
        glm::ivec2 s = half;
        for (auto& level : bloom_) {
            level = RenderTarget(s, TexFormat::RGBA16F, false);
            s = glm::max(s / 2, glm::ivec2(1));
        }
    }
    if (outputSize != outputSize_) {
        outputSize_ = outputSize;
        ldr_ = RenderTarget(outputSize, TexFormat::RGBA8, false);
    }
}

void PostProcess::drawFullscreen() {
    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ++passes_;
}

void PostProcess::bindTexture(int unit, GLuint texture) {
    glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
    glBindTexture(GL_TEXTURE_2D, texture);
}

void PostProcess::run(const PostInputs& in) {
    passes_ = 0;
    ensureTargets(in.sceneSize, in.outputSize);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDepthMask(GL_FALSE);

    if (in.settings.rayTracing) {
        runAmbientOcclusion(in);
        runVolumetrics(in);
    }
    if (in.settings.bloom) runBloom(in);
    runComposite(in);

    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glActiveTexture(GL_TEXTURE0);
}

void PostProcess::runAmbientOcclusion(const PostInputs& in) {
    aoRaw_.bind();
    aoShader_.use();
    aoShader_.set("u_depth", 0);
    aoShader_.set("u_proj", in.camera.projection());
    aoShader_.set("u_invProj", glm::inverse(in.camera.projection()));
    aoShader_.set("u_resolution", glm::vec2(aoRaw_.size()));
    aoShader_.set("u_time", in.env.time);
    bindTexture(0, in.sceneDepth);
    drawFullscreen();

    aoBlur_.bind();
    blurShader_.use();
    blurShader_.set("u_source", 0);
    blurShader_.set("u_depth", 1);
    blurShader_.set("u_texel", 1.0f / glm::vec2(aoRaw_.size()));
    bindTexture(0, aoRaw_.color());
    bindTexture(1, in.sceneDepth);
    drawFullscreen();
}

void PostProcess::runVolumetrics(const PostInputs& in) {
    volumetric_.bind();
    volumetricShader_.use();
    volumetricShader_.set("u_depth", 0);
    volumetricShader_.set("u_shadowMap", 1);
    volumetricShader_.set("u_invViewProj", glm::inverse(in.camera.viewProjection()));
    volumetricShader_.set("u_lightViewProj", in.lightViewProj);
    volumetricShader_.set("u_shadowTile", in.shadowTile);
    volumetricShader_.set("u_cameraPos", in.camera.position());
    volumetricShader_.set("u_sunDir", glm::normalize(in.env.sunDirection));
    volumetricShader_.set("u_sunColor", in.env.sunColor);
    volumetricShader_.set("u_density", in.env.volumetric);
    volumetricShader_.set("u_time", in.env.time);
    const int volumetricLights = std::min<int>(static_cast<int>(in.lightPosRadius.size()), 6);  // matches kMaxLights in post_volumetric.frag
    volumetricShader_.set("u_lightCount", volumetricLights);
    volumetricShader_.setArray("u_lightPosRadius", in.lightPosRadius.first(static_cast<std::size_t>(volumetricLights)));
    volumetricShader_.setArray("u_lightColor", in.lightColors.first(static_cast<std::size_t>(volumetricLights)));
    bindTexture(0, in.sceneDepth);
    bindTexture(1, in.shadowMap);
    drawFullscreen();
}

void PostProcess::runBloom(const PostInputs& in) {
    downShader_.use();
    downShader_.set("u_source", 0);
    GLuint source = in.sceneColor;
    glm::vec2 sourceSize = glm::vec2(in.sceneSize);
    for (int i = 0; i < kBloomLevels; ++i) {
        bloom_[static_cast<std::size_t>(i)].bind();
        downShader_.set("u_texel", 1.0f / sourceSize);
        downShader_.set("u_prefilter", i == 0 ? 1 : 0);
        bindTexture(0, source);
        drawFullscreen();
        source = bloom_[static_cast<std::size_t>(i)].color();
        sourceSize = glm::vec2(bloom_[static_cast<std::size_t>(i)].size());
    }
    // Upsample back up the chain, accumulating each level into the next larger one.
    upShader_.use();
    upShader_.set("u_source", 0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    for (int i = kBloomLevels - 1; i > 0; --i) {
        const RenderTarget& small = bloom_[static_cast<std::size_t>(i)];
        bloom_[static_cast<std::size_t>(i - 1)].bind();
        upShader_.set("u_texel", 1.0f / glm::vec2(small.size()));
        bindTexture(0, small.color());
        drawFullscreen();
    }
    glDisable(GL_BLEND);
}

void PostProcess::runComposite(const PostInputs& in) {
    const bool fxaa = in.settings.fxaa;
    if (fxaa) {
        ldr_.bind();
    } else {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, in.outputSize.x, in.outputSize.y);
    }
    compositeShader_.use();
    compositeShader_.set("u_scene", 0);
    compositeShader_.set("u_ao", 1);
    compositeShader_.set("u_volumetric", 2);
    compositeShader_.set("u_bloom", 3);
    compositeShader_.set("u_useRayTracing", in.settings.rayTracing ? 1 : 0);
    compositeShader_.set("u_useBloom", in.settings.bloom ? 1 : 0);
    compositeShader_.set("u_exposure", in.env.exposure);
    compositeShader_.set("u_bloomStrength", 0.05f + 0.04f * in.env.night);
    compositeShader_.set("u_night", in.env.night);
    bindTexture(0, in.sceneColor);
    bindTexture(1, aoBlur_.color());
    bindTexture(2, volumetric_.color());
    bindTexture(3, bloom_[0].color());
    drawFullscreen();

    if (fxaa) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, in.outputSize.x, in.outputSize.y);
        fxaaShader_.use();
        fxaaShader_.set("u_source", 0);
        fxaaShader_.set("u_texel", 1.0f / glm::vec2(in.outputSize));
        bindTexture(0, ldr_.color());
        drawFullscreen();
    }
}

}  // namespace ashwa
