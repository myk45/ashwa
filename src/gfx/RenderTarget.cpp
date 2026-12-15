#include "gfx/RenderTarget.h"

#include <cstring>
#include <stdexcept>
#include <utility>

namespace ashwa {

bool halfFloatTargetsSupported() {
#if defined(AW_GLES)
    static const bool supported = [] {
        GLint count = 0;
        glGetIntegerv(GL_NUM_EXTENSIONS, &count);
        for (GLint i = 0; i < count; ++i) {
            const char* ext = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i)));
            if (ext && (std::strcmp(ext, "GL_EXT_color_buffer_half_float") == 0 ||
                        std::strcmp(ext, "GL_EXT_color_buffer_float") == 0)) {
                return true;
            }
        }
        return false;
    }();
    return supported;
#else
    return true;
#endif
}

GLuint createTexture(glm::ivec2 size, TexFormat format, bool linearFilter) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    switch (format) {
        case TexFormat::RGBA8:
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size.x, size.y, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            break;
        case TexFormat::RGBA16F:
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, size.x, size.y, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
            break;
        case TexFormat::Depth24:
            glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size.x, size.y, 0, GL_DEPTH_COMPONENT,
                         GL_UNSIGNED_INT, nullptr);
            linearFilter = false;  // depth textures are sampled raw (GLES requires NEAREST)
            break;
    }
    const GLint filter = linearFilter ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return tex;
}

RenderTarget::RenderTarget(glm::ivec2 size, TexFormat color, bool withDepth, bool linearFilter) : size_(size) {
    if (color == TexFormat::RGBA16F && !halfFloatTargetsSupported()) color = TexFormat::RGBA8;
    glGenFramebuffers(1, &fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    color_ = createTexture(size, color, linearFilter);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color_, 0);
    if (withDepth) {
        depth_ = createTexture(size, TexFormat::Depth24, false);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth_, 0);
    }
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        throw std::runtime_error("render target incomplete");
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

RenderTarget::~RenderTarget() { release(); }

RenderTarget::RenderTarget(RenderTarget&& o) noexcept
    : fbo_(std::exchange(o.fbo_, 0)),
      color_(std::exchange(o.color_, 0)),
      depth_(std::exchange(o.depth_, 0)),
      size_(o.size_) {}

RenderTarget& RenderTarget::operator=(RenderTarget&& o) noexcept {
    if (this != &o) {
        release();
        fbo_ = std::exchange(o.fbo_, 0);
        color_ = std::exchange(o.color_, 0);
        depth_ = std::exchange(o.depth_, 0);
        size_ = o.size_;
    }
    return *this;
}

void RenderTarget::bind() const {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, size_.x, size_.y);
}

void RenderTarget::release() {
    if (color_) glDeleteTextures(1, &color_);
    if (depth_) glDeleteTextures(1, &depth_);
    if (fbo_) glDeleteFramebuffers(1, &fbo_);
    fbo_ = color_ = depth_ = 0;
}

}  // namespace ashwa
