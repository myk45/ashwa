#pragma once

#include <glm/vec2.hpp>

#include "gfx/GL.h"

namespace ashwa {

/// Texture formats used by the pipeline.
enum class TexFormat { RGBA8, RGBA16F, Depth24 };

/// True if half-float colour attachments are renderable (always on desktop GL 3.3;
/// needs EXT_color_buffer_(half_)float on GLES 3.0).
bool halfFloatTargetsSupported();

GLuint createTexture(glm::ivec2 size, TexFormat format, bool linearFilter);

/// A framebuffer with an optional colour texture and optional depth texture. Move-only.
class RenderTarget {
public:
    RenderTarget() = default;
    RenderTarget(glm::ivec2 size, TexFormat color, bool withDepth, bool linearFilter = true);
    ~RenderTarget();
    RenderTarget(RenderTarget&& other) noexcept;
    RenderTarget& operator=(RenderTarget&& other) noexcept;
    RenderTarget(const RenderTarget&) = delete;
    RenderTarget& operator=(const RenderTarget&) = delete;

    void bind() const;
    GLuint fbo() const { return fbo_; }
    GLuint color() const { return color_; }
    GLuint depth() const { return depth_; }
    glm::ivec2 size() const { return size_; }
    bool valid() const { return fbo_ != 0; }

private:
    void release();

    GLuint fbo_ = 0;
    GLuint color_ = 0;
    GLuint depth_ = 0;
    glm::ivec2 size_{0};
};

}  // namespace ashwa
