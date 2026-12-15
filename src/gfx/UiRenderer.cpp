#include "gfx/UiRenderer.h"

#include <algorithm>
#include <cstddef>
#include <string>

#include <stb/stb_easy_font.h>

namespace ashwa {

UiRenderer::UiRenderer() : shader_(Shader::load("ui")) {
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    const auto stride = static_cast<GLsizei>(sizeof(UiVertex));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offsetof(UiVertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offsetof(UiVertex, color)));
    glBindVertexArray(0);
    scratch_.resize(64 * 1024);
}

UiRenderer::~UiRenderer() {
    glDeleteBuffers(1, &vbo_);
    glDeleteVertexArrays(1, &vao_);
}

void UiRenderer::begin(glm::ivec2 screenSize, float scale) {
    screen_ = glm::vec2(screenSize) / std::max(scale, 0.1f);
    glViewport(0, 0, screenSize.x, screenSize.y);
    vertices_.clear();
}

void UiRenderer::rect(glm::vec2 pos, glm::vec2 size, const glm::vec4& color) {
    const glm::vec2 a = pos, b = pos + glm::vec2(size.x, 0), c = pos + size, d = pos + glm::vec2(0, size.y);
    for (const glm::vec2& p : {a, b, c, a, c, d}) vertices_.push_back({p, color});
}

float UiRenderer::textWidth(std::string_view str, float scale) const {
    std::string s(str);
    return static_cast<float>(stb_easy_font_width(s.data())) * scale;
}

void UiRenderer::emitText(glm::vec2 pos, std::string_view str, float scale, const glm::vec4& color) {
    std::string s(str);
    unsigned char rgba[4] = {255, 255, 255, 255};
    const int quads = stb_easy_font_print(0.0f, 0.0f, s.data(), rgba, scratch_.data(), static_cast<int>(scratch_.size()));
    // stb_easy_font emits quads of 4 vertices: float x, y, z + 4 colour bytes (16 bytes each).
    const auto* v = reinterpret_cast<const float*>(scratch_.data());
    for (int q = 0; q < quads; ++q) {
        glm::vec2 corner[4];
        for (int k = 0; k < 4; ++k) {
            const float* vert = v + (q * 4 + k) * 4;
            corner[k] = pos + glm::vec2(vert[0], vert[1]) * scale;
        }
        for (int idx : {0, 1, 2, 0, 2, 3}) vertices_.push_back({corner[idx], color});
    }
}

float UiRenderer::text(glm::vec2 pos, std::string_view str, float scale, const glm::vec4& color, Align align,
                       bool shadow) {
    const float width = textWidth(str, scale);
    if (align == Align::Center) pos.x -= width * 0.5f;
    if (align == Align::Right) pos.x -= width;
    if (shadow) emitText(pos + glm::vec2(scale * 0.6f), str, scale, glm::vec4(0.0f, 0.0f, 0.0f, color.a * 0.55f));
    emitText(pos, str, scale, color);
    return width;
}

void UiRenderer::end() {
    if (vertices_.empty()) return;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    shader_.use();
    shader_.set("u_screenSize", screen_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices_.size() * sizeof(UiVertex)), vertices_.data(),
                 GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices_.size()));
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

}  // namespace ashwa
