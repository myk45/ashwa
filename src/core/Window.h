#pragma once

#include <string>

#include <glm/vec2.hpp>

struct SDL_Window;

namespace ashwa {

struct WindowConfig {
    std::string title = "Ashwa";
    int width = 1600;
    int height = 900;
    bool fullscreen = false;
    bool vsync = true;
    int msaaSamples = 0;  // the HDR pipeline anti-aliases with FXAA
};

/// Owns the SDL window and its OpenGL 3.3 core (desktop) or GLES 3.0 (Android) context.
class Window {
public:
    explicit Window(const WindowConfig& config);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    void swapBuffers();
    void setRelativeMouse(bool enabled);
    void toggleFullscreen();

    glm::ivec2 drawableSize() const;
    float aspect() const;
    SDL_Window* handle() const { return window_; }

private:
    SDL_Window* window_ = nullptr;
    void* glContext_ = nullptr;
    bool fullscreen_ = false;
};

}  // namespace ashwa
