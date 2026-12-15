#pragma once

#include <string_view>
#include <vector>

#include <glm/glm.hpp>

#include "gfx/GL.h"
#include "gfx/Shader.h"

namespace ashwa {

enum class Align { Left, Center, Right };

/// Immediate-mode 2D overlay: solid rectangles and a built-in vector font (stb_easy_font).
/// Coordinates are pixels with the origin at the top-left. Colours are sRGB + alpha.
class UiRenderer {
public:
    UiRenderer();
    ~UiRenderer();
    UiRenderer(const UiRenderer&) = delete;
    UiRenderer& operator=(const UiRenderer&) = delete;

    /// `scale` maps virtual UI pixels to framebuffer pixels (bigger on phones).
    void begin(glm::ivec2 screenSize, float scale = 1.0f);
    void rect(glm::vec2 pos, glm::vec2 size, const glm::vec4& color);
    /// Draws text; `scale` multiplies the ~7 px tall base font. Returns the drawn width.
    float text(glm::vec2 pos, std::string_view str, float scale, const glm::vec4& color, Align align = Align::Left,
               bool shadow = true);
    float textWidth(std::string_view str, float scale) const;
    static float lineHeight(float scale) { return 9.0f * scale; }
    void end();

    /// Size of the screen in virtual UI pixels.
    glm::vec2 screenSize() const { return screen_; }

private:
    struct UiVertex {
        glm::vec2 position;
        glm::vec4 color;
    };
    void emitText(glm::vec2 pos, std::string_view str, float scale, const glm::vec4& color);

    Shader shader_;
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    std::vector<UiVertex> vertices_;
    std::vector<char> scratch_;
    glm::vec2 screen_{1.0f};
};

}  // namespace ashwa
