#pragma once

#include <array>
#include <optional>

#include <SDL_scancode.h>
#include <glm/vec2.hpp>

union SDL_Event;

namespace ashwa {

/// Logical actions, so game code never hard-codes keys.
enum class Action {
    MoveForward, MoveBack, MoveLeft, MoveRight,
    Sprint, Walk, Eat, Jump, Neigh, Rear, CameraLeft, CameraRight,
    Confirm, Pause, ToggleFullscreen, ToggleStats, ToggleRayTracing, Screenshot, ToggleHud, TimeForward, Map,
    Count
};

/// On-screen touch controls, in normalised screen coordinates (x, y in [0,1]; radius as a
/// fraction of screen height). Shared by input hit-testing and HUD drawing.
struct TouchButton {
    Action action;
    glm::vec2 center;
    float radius;
    const char* label;
};

class TouchLayout {
public:
    static constexpr int kButtonCount = 6;
    static std::array<TouchButton, kButtonCount> buttons(float aspect);
    static constexpr float kStickRadius = 0.12f;   // of screen height
    static constexpr float kStickZone = 0.45f;     // left fraction of the screen
};

/// Per-frame keyboard/mouse/gamepad/touch state with edge detection.
class Input {
public:
    Input();
    ~Input();
    Input(const Input&) = delete;
    Input& operator=(const Input&) = delete;

    /// Call once per frame before polling events. `aspect` = window width / height.
    void beginFrame(float aspect);
    void handleEvent(const SDL_Event& event);

    bool held(Action a) const;
    bool pressed(Action a) const;

    /// Movement intent in [-1,1]^2: x = right, y = forward (keys, stick or touch joystick).
    glm::vec2 moveAxis() const;
    /// Mouse / touch-drag camera movement this frame, in pixels.
    /// Digital steering from keys / d-pad (x: right, y: forward), each -1, 0 or 1.
    glm::vec2 keyAxis() const;
    /// Analog steering from a gamepad stick or the touch joystick (x: right, y: forward).
    glm::vec2 stickAxis() const;
    glm::vec2 lookDelta() const { return lookDelta_; }
    /// Continuous camera orbit intent in [-1,1]^2 (right stick, Q/E keys); scale by dt.
    glm::vec2 lookRate() const;
    float wheelDelta() const { return wheel_; }
    bool quitRequested() const { return quit_; }

    /// A click or tap this frame, in normalised screen coordinates.
    std::optional<glm::vec2> tap() const { return tap_; }
    /// Last known pointer position (normalised); for menu hover.
    glm::vec2 pointer() const { return pointer_; }
    bool pointerMoved() const { return pointerMoved_; }

    /// Touch controls are shown once the player has touched the screen (always on Android).
    bool touchMode() const { return touchMode_; }
    bool stickActive() const { return stickFinger_ >= 0; }
    glm::vec2 stickOrigin() const { return stickOrigin_; }
    glm::vec2 stickVector() const { return stick_; }
    bool touchButtonHeld(int index) const { return buttonFinger_[static_cast<std::size_t>(index)] >= 0; }

    /// Android lifecycle.
    bool backgrounded() const { return backgrounded_; }

private:
    void openGamepad(int index);
    void refreshActions();
    void fingerDown(long long id, glm::vec2 p);
    void fingerMove(long long id, glm::vec2 p, glm::vec2 delta);
    void fingerUp(long long id);

    std::array<bool, static_cast<size_t>(Action::Count)> held_{};
    std::array<bool, static_cast<size_t>(Action::Count)> pressed_{};
    std::array<bool, SDL_NUM_SCANCODES> keys_{};
    bool mouseLeft_ = false;
    bool mouseRight_ = false;
    glm::vec2 lookDelta_{0.0f};
    float wheel_ = 0.0f;
    bool quit_ = false;
    void* gamepad_ = nullptr;  // SDL_GameController*

    std::optional<glm::vec2> tap_;
    glm::vec2 pointer_{0.5f};
    bool pointerMoved_ = false;
    float aspect_ = 16.0f / 9.0f;

    bool touchMode_ = false;
    bool backgrounded_ = false;
    long long stickFinger_ = -1;
    long long lookFinger_ = -1;
    std::array<long long, TouchLayout::kButtonCount> buttonFinger_{-1, -1, -1, -1, -1, -1};
    glm::vec2 stickOrigin_{0.0f};
    glm::vec2 stick_{0.0f};
};

}  // namespace ashwa
