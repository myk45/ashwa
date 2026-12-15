#include "gfx/Shader.h"

#include <stdexcept>
#include <utility>

#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "core/Paths.h"

namespace ashwa {
namespace {

GLuint compile(GLenum type, std::string_view source, const std::string& label) {
    const GLuint shader = glCreateShader(type);
    const char* src = source.data();
    const auto len = static_cast<GLint>(source.size());
    glShaderSource(shader, 1, &src, &len);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char infoLog[4096];
        glGetShaderInfoLog(shader, sizeof(infoLog), nullptr, infoLog);
        glDeleteShader(shader);
        throw std::runtime_error("shader compile failed (" + label + "):\n" + infoLog);
    }
    return shader;
}

/// Replaces the file's #version line with the platform's GLSL dialect header, so one
/// source serves both GL 3.3 core and GLES 3.0.
void appendExpanded(std::string& out, std::string_view source, int depth) {
    std::size_t pos = 0;
    while (pos < source.size()) {
        std::size_t end = source.find('\n', pos);
        if (end == std::string_view::npos) end = source.size();
        const std::string_view line = source.substr(pos, end - pos);
        if (line.rfind("#version", 0) == 0) {
            // dropped: the platform header supplies it
        } else if (line.rfind("#include", 0) == 0 && depth < 4) {
            const auto q0 = line.find('"');
            const auto q1 = line.rfind('"');
            if (q0 == std::string_view::npos || q1 <= q0) throw std::runtime_error("bad #include line");
            const std::string file(line.substr(q0 + 1, q1 - q0 - 1));
            appendExpanded(out, Assets::readText("shaders/" + file), depth + 1);
        } else {
            out.append(line);
            out.push_back('\n');
        }
        pos = end + 1;
    }
}

std::string withPlatformHeader(std::string_view source, std::string_view defines) {
#if defined(AW_GLES)
    std::string out =
        "#version 300 es\n#define AW_GLES 1\nprecision highp float;\nprecision highp int;\n"
        "precision highp sampler2D;\nprecision highp sampler2DShadow;\n";
#else
    std::string out = "#version 330 core\n";
#endif
    out.append(defines);
    appendExpanded(out, source, 0);
    return out;
}

}  // namespace

Shader Shader::load(const std::string& name, std::string_view defines) {
    return loadPair(name, name, defines);
}

Shader Shader::loadPair(const std::string& vertName, const std::string& fragName, std::string_view defines) {
    const std::string vs = Assets::readText("shaders/" + vertName + ".vert");
    const std::string fs = Assets::readText("shaders/" + fragName + ".frag");
    return fromSource(vs, fs, vertName + "/" + fragName, defines);
}

Shader Shader::fromSource(std::string_view vertexSrc, std::string_view fragmentSrc, const std::string& label,
                          std::string_view defines) {
    const std::string vsDefines = std::string(defines) + "#define VERTEX_STAGE 1\n";
    const std::string fsDefines = std::string(defines) + "#define FRAGMENT_STAGE 1\n";
    const GLuint vs = compile(GL_VERTEX_SHADER, withPlatformHeader(vertexSrc, vsDefines), label + ".vert");
    const GLuint fs = compile(GL_FRAGMENT_SHADER, withPlatformHeader(fragmentSrc, fsDefines), label + ".frag");
    Shader shader;
    shader.program_ = glCreateProgram();
    glAttachShader(shader.program_, vs);
    glAttachShader(shader.program_, fs);
    glLinkProgram(shader.program_);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(shader.program_, GL_LINK_STATUS, &ok);
    if (!ok) {
        char infoLog[4096];
        glGetProgramInfoLog(shader.program_, sizeof(infoLog), nullptr, infoLog);
        throw std::runtime_error("shader link failed (" + label + "):\n" + infoLog);
    }
    return shader;
}

Shader::~Shader() {
    if (program_) glDeleteProgram(program_);
}

Shader::Shader(Shader&& other) noexcept
    : program_(std::exchange(other.program_, 0)), locations_(std::move(other.locations_)) {}

Shader& Shader::operator=(Shader&& other) noexcept {
    if (this != &other) {
        if (program_) glDeleteProgram(program_);
        program_ = std::exchange(other.program_, 0);
        locations_ = std::move(other.locations_);
    }
    return *this;
}

GLint Shader::location(const char* name) {
    auto it = locations_.find(name);
    if (it != locations_.end()) return it->second;
    const GLint loc = glGetUniformLocation(program_, name);
    locations_.emplace(name, loc);
    return loc;
}

void Shader::set(const char* name, int v) { glUniform1i(location(name), v); }
void Shader::set(const char* name, float v) { glUniform1f(location(name), v); }
void Shader::set(const char* name, const glm::vec2& v) { glUniform2f(location(name), v.x, v.y); }
void Shader::set(const char* name, const glm::vec3& v) { glUniform3f(location(name), v.x, v.y, v.z); }
void Shader::set(const char* name, const glm::vec4& v) { glUniform4f(location(name), v.x, v.y, v.z, v.w); }
void Shader::setArray(const char* name, std::span<const glm::vec4> values) {
    if (!values.empty()) glUniform4fv(location(name), static_cast<GLsizei>(values.size()), glm::value_ptr(values[0]));
}
void Shader::setArray(const char* name, std::span<const glm::vec3> values) {
    if (!values.empty()) glUniform3fv(location(name), static_cast<GLsizei>(values.size()), glm::value_ptr(values[0]));
}
void Shader::setArray(const char* name, std::span<const glm::vec2> values) {
    if (!values.empty()) glUniform2fv(location(name), static_cast<GLsizei>(values.size()), glm::value_ptr(values[0]));
}
void Shader::setArray(const char* name, std::span<const float> values) {
    if (!values.empty()) glUniform1fv(location(name), static_cast<GLsizei>(values.size()), values.data());
}
void Shader::setArray(const char* name, std::span<const glm::mat4> values) {
    if (!values.empty()) {
        glUniformMatrix4fv(location(name), static_cast<GLsizei>(values.size()), GL_FALSE, glm::value_ptr(values[0]));
    }
}
void Shader::set(const char* name, const glm::mat4& m) {
    glUniformMatrix4fv(location(name), 1, GL_FALSE, glm::value_ptr(m));
}

}  // namespace ashwa
