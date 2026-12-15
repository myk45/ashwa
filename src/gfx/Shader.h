#pragma once

#include <span>
#include <string>
#include <string_view>
#include <unordered_map>

#include <glm/glm.hpp>

#include "gfx/GL.h"

namespace ashwa {

/// A linked GLSL program with cached uniform locations. Move-only.
class Shader {
public:
    Shader() = default;
    /// Loads assets/shaders/<name>.vert and <name>.frag. Throws on compile/link failure.
    /// `defines` is GLSL inserted after the version line (e.g. "#define SKINNED 1\n").
    /// Sources may `#include "file.glsl"` from assets/shaders/.
    static Shader load(const std::string& name, std::string_view defines = {});
    static Shader loadPair(const std::string& vertName, const std::string& fragName, std::string_view defines = {});
    static Shader fromSource(std::string_view vertexSrc, std::string_view fragmentSrc, const std::string& label,
                             std::string_view defines = {});

    ~Shader();
    Shader(Shader&& other) noexcept;
    Shader& operator=(Shader&& other) noexcept;
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    void use() const { glUseProgram(program_); }

    void set(const char* name, int v);
    void set(const char* name, float v);
    void set(const char* name, const glm::vec2& v);
    void set(const char* name, const glm::vec3& v);
    void set(const char* name, const glm::vec4& v);
    void set(const char* name, const glm::mat4& m);
    void setArray(const char* name, std::span<const glm::vec4> values);
    void setArray(const char* name, std::span<const glm::vec3> values);
    void setArray(const char* name, std::span<const glm::vec2> values);
    void setArray(const char* name, std::span<const float> values);
    void setArray(const char* name, std::span<const glm::mat4> values);
    bool valid() const { return program_ != 0; }

private:
    GLint location(const char* name);

    GLuint program_ = 0;
    std::unordered_map<std::string, GLint> locations_;
};

}  // namespace ashwa
