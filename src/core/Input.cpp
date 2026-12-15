#include "core/Input.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include <SDL.h>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include "core/Platform.h"

namespace ashwa {
namespace {

struct Binding {
    Action action;
    std::initializer_list<SDL_Scancode> keys;
    std::initializer_list<SDL_GameControllerButton> buttons;
};

const Binding kBindings[] = {
    {Action::MoveForward, {SDL_SCANCODE_W, SDL_SCANCODE_UP}, {SDL_CONTROLLER_BUTTON_DPAD_UP}},
    {Action::MoveBack, {SDL_SCANCODE_S, SDL_SCANCODE_DOWN}, {SDL_CONTROLLER_BUTTON_DPAD_DOWN}},
    {Action::MoveLeft, {SDL_SCANCODE_A, SDL_SCANCODE_LEFT}, {SDL_CONTROLLER_BUTTON_DPAD_LEFT}},
    {Action::MoveRight, {SDL_SCANCODE_D, SDL_SCANCODE_RIGHT}, {SDL_CONTROLLER_BUTTON_DPAD_RIGHT}},
    {Action::Sprint, {SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT}, {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER}},
    {Action::Walk, {SDL_SCANCODE_LCTRL, SDL_SCANCODE_C}, {SDL_CONTROLLER_BUTTON_LEFTSHOULDER}},
    {Action::Eat, {SDL_SCANCODE_E, SDL_SCANCODE_G}, {SDL_CONTROLLER_BUTTON_X}},
    {Action::Jump, {SDL_SCANCODE_SPACE}, {SDL_CONTROLLER_BUTTON_A}},
    {Action::Neigh, {SDL_SCANCODE_N, SDL_SCANCODE_F}, {SDL_CONTROLLER_BUTTON_B}},
    {Action::Rear, {SDL_SCANCODE_R}, {SDL_CONTROLLER_BUTTON_Y}},
    {Action::CameraLeft, {SDL_SCANCODE_Q}, {}},
    {Action::CameraRight, {SDL_SCANCODE_Z}, {}},
    {Action::Confirm, {SDL_SCANCODE_RETURN, SDL_SCANCODE_KP_ENTER}, {SDL_CONTROLLER_BUTTON_START}},
    {Action::Pause, {SDL_SCANCODE_ESCAPE, SDL_SCANCODE_P, SDL_SCANCODE_AC_BACK}, {SDL_CONTROLLER_BUTTON_BACK}},
    {Action::ToggleFullscreen, {SDL_SCANCODE_F11}, {}},
    {Action::ToggleStats, {SDL_SCANCODE_F3}, {}},
    {Action::ToggleRayTracing, {SDL_SCANCODE_F4}, {}},
    {Action::Screenshot, {SDL_SCANCODE_F12}, {}},
    {Action::ToggleHud, {SDL_SCANCODE_H}, {}},
    {Action::TimeForward, {SDL_SCANCODE_T}, {}},
    {Action::Map, {SDL_SCANCODE_M, SDL_SCANCODE_TAB}, {SDL_CONTROLLER_BUTTON_LEFTSTICK}},
};

float padAxis(SDL_GameController* pad, SDL_GameControllerAxis axis) {
    if (!pad) return 0.0f;
    const float v = static_cast<float>(SDL_GameControllerGetAxis(pad, axis)) / 32767.0f;
    constexpr float kDeadZone = 0.2f;
    if (std::abs(v) < kDeadZone) return 0.0f;
    return std::copysign((std::abs(v) - kDeadZone) / (1.0f - kDeadZone), v);
}

glm::vec2 windowNormalized(int x, int y) {
    int w = 1, h = 1;
    if (SDL_Window* win = SDL_GetMouseFocus()) SDL_GetWindowSize(win, &w, &h);
    return {static_cast<float>(x) / static_cast<float>(std::max(w, 1)),
            static_cast<float>(y) / static_cast<float>(std::max(h, 1))};
}

}  // namespace

std::array<TouchButton, TouchLayout::kButtonCount> TouchLayout::buttons(float aspect) {
    // Positions are in normalised coordinates; horizontal offsets are scaled by 1/aspect
    // so the buttons keep their spacing on wide phones.
    const auto right = [aspect](float heightUnits) { return 1.0f - heightUnits / aspect; };
    return {{
        {Action::Eat, {right(0.17f), 0.78f}, 0.11f, "EAT"},
        {Action::Sprint, {right(0.42f), 0.86f}, 0.08f, "RUN"},
        {Action::Jump, {right(0.17f), 0.50f}, 0.075f, "JUMP"},
        {Action::Neigh, {right(0.40f), 0.63f}, 0.065f, "NEIGH"},
        {Action::Rear, {right(0.60f), 0.80f}, 0.06f, "REAR"},
        {Action::Pause, {right(0.09f), 0.25f}, 0.05f, "II"},  // under the clock, clear of the compass
    }};
}

Input::Input() {
    SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
    for (int i = 0; i < SDL_NumJoysticks() && !gamepad_; ++i) openGamepad(i);
    touchMode_ = platform::kMobile;
}

Input::~Input() {
    if (gamepad_) SDL_GameControllerClose(static_cast<SDL_GameController*>(gamepad_));
    SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
}

void Input::openGamepad(int index) {
    if (SDL_IsGameController(index)) gamepad_ = SDL_GameControllerOpen(index);
}

void Input::beginFrame(float aspect) {
    aspect_ = std::max(aspect, 0.1f);
    lookDelta_ = {0.0f, 0.0f};
    wheel_ = 0.0f;
    pressed_.fill(false);
    tap_.reset();
    pointerMoved_ = false;
}

void Input::fingerDown(long long id, glm::vec2 p) {
    touchMode_ = true;
    tap_ = p;
    const auto buttons = TouchLayout::buttons(aspect_);
    for (int i = 0; i < TouchLayout::kButtonCount; ++i) {
        const glm::vec2 d = (p - buttons[static_cast<std::size_t>(i)].center) * glm::vec2(aspect_, 1.0f);
        if (glm::length(d) < buttons[static_cast<std::size_t>(i)].radius * 1.25f) {
            buttonFinger_[static_cast<std::size_t>(i)] = id;
            return;
        }
    }
    if (p.x < TouchLayout::kStickZone && stickFinger_ < 0) {
        stickFinger_ = id;
        stickOrigin_ = p;
        stick_ = glm::vec2(0.0f);
    } else if (lookFinger_ < 0) {
        lookFinger_ = id;
    }
}

void Input::fingerMove(long long id, glm::vec2 p, glm::vec2 delta) {
    if (id == stickFinger_) {
        glm::vec2 v = (p - stickOrigin_) * glm::vec2(aspect_, 1.0f) / TouchLayout::kStickRadius;
        const float len = glm::length(v);
        if (len > 1.0f) v /= len;
        stick_ = v;
    } else if (id == lookFinger_) {
        // Convert to "pixels" comparable with mouse motion so the camera code is shared.
        lookDelta_ += delta * glm::vec2(aspect_, 1.0f) * 900.0f;
    }
}

void Input::fingerUp(long long id) {
    if (id == stickFinger_) {
        stickFinger_ = -1;
        stick_ = glm::vec2(0.0f);
    }
    if (id == lookFinger_) lookFinger_ = -1;
    for (auto& f : buttonFinger_) {
        if (f == id) f = -1;
    }
}

void Input::handleEvent(const SDL_Event& event) {
    switch (event.type) {
        case SDL_QUIT: quit_ = true; break;
        case SDL_APP_WILLENTERBACKGROUND: backgrounded_ = true; break;
        case SDL_APP_DIDENTERFOREGROUND: backgrounded_ = false; break;
        case SDL_KEYDOWN:
        case SDL_KEYUP:
            if (!event.key.repeat) keys_[event.key.keysym.scancode] = event.type == SDL_KEYDOWN;
            break;
        case SDL_MOUSEMOTION:
            if (event.motion.which == SDL_TOUCH_MOUSEID) break;
            // the camera turns while the left button is held (drag to look); a mouse that is
            // merely crossing the window leaves it alone
            if (event.motion.state & SDL_BUTTON_LMASK) {
                lookDelta_ += glm::vec2(static_cast<float>(event.motion.xrel), static_cast<float>(event.motion.yrel));
            }
            pointer_ = windowNormalized(event.motion.x, event.motion.y);
            pointerMoved_ = true;
            break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            if (event.button.which == SDL_TOUCH_MOUSEID) break;
            if (event.button.button == SDL_BUTTON_RIGHT) {
                mouseRight_ = event.type == SDL_MOUSEBUTTONDOWN;
                break;
            }
            if (event.button.button != SDL_BUTTON_LEFT) break;
            mouseLeft_ = event.type == SDL_MOUSEBUTTONDOWN;
            if (mouseLeft_) {
                pointer_ = windowNormalized(event.button.x, event.button.y);
                tap_ = pointer_;
            }
            break;
        case SDL_MOUSEWHEEL: wheel_ += event.wheel.preciseY; break;
        case SDL_FINGERDOWN: fingerDown(static_cast<long long>(event.tfinger.fingerId), {event.tfinger.x, event.tfinger.y}); break;
        case SDL_FINGERMOTION:
            fingerMove(static_cast<long long>(event.tfinger.fingerId), {event.tfinger.x, event.tfinger.y},
                       {event.tfinger.dx, event.tfinger.dy});
            break;
        case SDL_FINGERUP: fingerUp(static_cast<long long>(event.tfinger.fingerId)); break;
        case SDL_CONTROLLERDEVICEADDED:
            if (!gamepad_) openGamepad(event.cdevice.which);
            break;
        default: break;
    }
    refreshActions();
}

void Input::refreshActions() {
    // Recompute logical actions; edges are detected against the previous held state.
    auto* pad = static_cast<SDL_GameController*>(gamepad_);
    const auto touchButtons = TouchLayout::buttons(aspect_);
    for (const Binding& b : kBindings) {
        bool down = std::any_of(b.keys.begin(), b.keys.end(), [&](SDL_Scancode k) { return keys_[k]; });
        if (pad) {
            down = down || std::any_of(b.buttons.begin(), b.buttons.end(), [&](SDL_GameControllerButton btn) {
                       return SDL_GameControllerGetButton(pad, btn) != 0;
                   });
        }
        if (b.action == Action::Eat) down = down || mouseRight_;
        for (int i = 0; i < TouchLayout::kButtonCount; ++i) {
            if (touchButtons[static_cast<std::size_t>(i)].action == b.action && buttonFinger_[static_cast<std::size_t>(i)] >= 0) {
                down = true;
            }
        }
        const auto i = static_cast<size_t>(b.action);
        if (down && !held_[i]) pressed_[i] = true;
        held_[i] = down;
    }
}

bool Input::held(Action a) const { return held_[static_cast<size_t>(a)]; }
bool Input::pressed(Action a) const { return pressed_[static_cast<size_t>(a)]; }

glm::vec2 Input::keyAxis() const {
    glm::vec2 axis{0.0f};
    if (held(Action::MoveForward)) axis.y += 1.0f;
    if (held(Action::MoveBack)) axis.y -= 1.0f;
    if (held(Action::MoveRight)) axis.x += 1.0f;
    if (held(Action::MoveLeft)) axis.x -= 1.0f;
    return axis;
}

glm::vec2 Input::stickAxis() const {
    auto* pad = static_cast<SDL_GameController*>(gamepad_);
    glm::vec2 axis{padAxis(pad, SDL_CONTROLLER_AXIS_LEFTX), -padAxis(pad, SDL_CONTROLLER_AXIS_LEFTY)};
    axis += glm::vec2(stick_.x, -stick_.y);
    const float len = std::sqrt(axis.x * axis.x + axis.y * axis.y);
    return len > 1.0f ? axis / len : axis;
}

glm::vec2 Input::moveAxis() const {
    glm::vec2 axis{0.0f};
    if (held(Action::MoveForward)) axis.y += 1.0f;
    if (held(Action::MoveBack)) axis.y -= 1.0f;
    if (held(Action::MoveRight)) axis.x += 1.0f;
    if (held(Action::MoveLeft)) axis.x -= 1.0f;
    auto* pad = static_cast<SDL_GameController*>(gamepad_);
    axis.x += padAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
    axis.y -= padAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
    axis += glm::vec2(stick_.x, -stick_.y);
    const float len = std::sqrt(axis.x * axis.x + axis.y * axis.y);
    return len > 1.0f ? axis / len : axis;
}

glm::vec2 Input::lookRate() const {
    auto* pad = static_cast<SDL_GameController*>(gamepad_);
    glm::vec2 r{padAxis(pad, SDL_CONTROLLER_AXIS_RIGHTX), padAxis(pad, SDL_CONTROLLER_AXIS_RIGHTY)};
    if (held(Action::CameraLeft)) r.x -= 1.0f;
    if (held(Action::CameraRight)) r.x += 1.0f;
    return glm::clamp(r, glm::vec2(-1.0f), glm::vec2(1.0f));
}

}  // namespace ashwa
