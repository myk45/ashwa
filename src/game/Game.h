#pragma once

#include <array>
#include <map>
#include <SDL.h>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "anim/BipedAnimator.h"
#include "anim/QuadrupedAnimator.h"
#include "anim/Skeleton.h"
#include "core/Window.h"
#include "game/CameraRig.h"
#include "game/Horse.h"
#include "game/Npc.h"
#include "gfx/Camera.h"
#include "gfx/Model.h"
#include "gfx/Renderer.h"
#include "world/World.h"

namespace ashwa {

class AudioEngine;
class Input;
class ParticleSystem;
class UiRenderer;
class World;

enum class Quality { High, Low, Phone };

/// Fixed camera framings for screenshots and visual tests.
enum class ViewPreset { Follow, Side, Front, Closeup, Aerial, Low, Orbit };

struct GameOptions {
    WindowConfig window;
    bool mute = false;
    bool skipTitle = false;
    std::string breed;              // skip the breed picker with this breed id
    std::optional<float> hour;      // start time of day (0..24)
    bool freezeTime = false;
    bool autopilot = false;
    std::uint64_t seed = 0xA5B3A;
    float benchmarkSeconds = 0.0f;
    std::string screenshotPath;
    float screenshotDelay = 4.0f;
    float timeScale = 1.0f;
    Quality quality = Quality::High;
    float uiScale = 0.0f;           // 0 = automatic
    ViewPreset view = ViewPreset::Follow;
    std::optional<glm::vec2> at;    // start position
    std::optional<float> heading;
    std::optional<float> gait;      // pose test: animate this gait in place
    float clouds = 0.25f;
    bool noNpcs = false;
    bool noHud = false;
    bool fresh = false;             // ignore the save file
    std::string lineup;             // screenshot: show every breed (or a list) side by side
    std::string inputScript;        // test: "key:start:end,..." presses real keys (w a s d shift space e q z ctrl)
};

/// The whole game: title, breed choice and the open world. Owns the window, renderer,
/// world, horse, NPCs, audio and HUD, and runs the main loop.
class Game {
public:
    explicit Game(const GameOptions& options);
    ~Game();
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    int run();

private:
    void injectScriptedInput();
    float scriptClock_ = -1.0f;
    std::map<SDL_Scancode, bool> scriptKeys_;

public:

private:
    enum class Screen { Title, Breeds, Playing, Paused };

    struct Message {
        std::string title;
        std::string body;
        float time = 0.0f;
        float duration = 4.0f;
    };

    void frame(float dt);
    void update(float dt);
    void updatePlaying(float dt);
    void updateMenus(float dt);
    HorseIntent playerIntent();
    HorseIntent autopilotIntent(float dt);
    void handleHorseEvents(const HorseEvents& ev);
    void handleNpcEvents(const NpcEvents& ev);
    void updateEnvironment(float dt);
    void updateAudio(float dt);
    void updateCamera(float dt);
    void updateDiscoveries();
    void spawnAmbientParticles(float dt);

    void render();
    void submitWorld();
    void loadPropModels();
    void submitHorse();
    void submitNpcs();
    void submitLineup();
    void drawHud();
    void drawTitle();
    void drawBreedPicker();
    void drawPause();
    void drawMap();
    void drawTouchControls();
    void drawCompass();
    void drawBar(glm::vec2 pos, glm::vec2 size, float value, const glm::vec4& color, const char* label);

    void chooseBreed(std::size_t index);
    void startPlaying();
    void message(std::string title, std::string body, float duration = 4.0f);
    void save() const;
    bool load();
    std::string savePath() const;

    /// Skins one creature: evaluates the pose, builds joint matrices and submits.
    void submitQuadruped(const Model& model, const LocomotionState& s, const glm::mat4& world, const glm::vec4& tint);
    QuadrupedAnimator& quadAnimator(const Model& model);
    glm::mat4 creatureMatrix(glm::vec3 pos, float heading, float scale, float pitch, float roll) const;

    GameOptions options_;
    std::unique_ptr<Window> window_;
    std::unique_ptr<Input> input_;
    std::unique_ptr<AudioEngine> audio_;
    std::unique_ptr<Renderer> renderer_;
    std::unique_ptr<ParticleSystem> particles_;
    std::unique_ptr<UiRenderer> ui_;
    std::unique_ptr<World> world_;
    ModelLibrary models_;
    Camera camera_;
    CameraRig rig_;
    Horse horse_;
    NpcSystem npcs_;
    Environment env_;
    GraphicsSettings settings_;

    Screen screen_ = Screen::Title;
    std::size_t breedIndex_ = 0;
    bool running_ = true;
    bool showStats_ = false;
    bool showHud_ = true;
    bool showMap_ = false;
    float time_ = 0.0f;
    float hours_ = 8.5f;
    float hoursRate_ = 1.0f / 60.0f;   // in-game hours per real second (24 min days)
    float cloudCover_ = 0.25f;
    float cloudTarget_ = 0.25f;
    glm::vec2 wind_{1.0f, 0.3f};
    float frameTime_ = 0.016f;
    float fpsSmoothed_ = 60.0f;
    float uiScale_ = 1.0f;
    float menuTime_ = 0.0f;
    float saveTimer_ = 30.0f;
    float grassUploadTimer_ = 0.0f;
    float regrowTimer_ = 0.0f;
    float autoTimer_ = 0.0f;
    glm::vec2 autoGoal_{0.0f};
    int autoLandmark_ = 0;
    float screenshotTimer_ = 0.0f;
    float benchmarkTimer_ = 0.0f;
    int benchmarkFrames_ = 0;
    float benchmarkWorst_ = 0.0f;
    float fullnessShown_ = 0.0f;
    float treats_ = 0.0f;
    int treatsEaten_ = 0;
    float hoofDust_ = 0.0f;
    float chewSoundTimer_ = 0.0f;
    float lastFullnessMilestone_ = 0.0f;
    std::set<std::string> discovered_;
    std::vector<Message> messages_;
    std::string nearestLandmark_;
    float musicTimer_ = 0.0f;

    // animation scratch
    std::unordered_map<const Model*, std::unique_ptr<QuadrupedAnimator>> quadAnimators_;
    std::unordered_map<const Model*, std::unique_ptr<BipedAnimator>> bipedAnimators_;
    std::unordered_map<const Model*, std::unique_ptr<BirdAnimator>> birdAnimators_;
    Pose pose_;
    std::vector<glm::mat4> skin_;
    std::vector<glm::mat4> scratch_;
    std::vector<GrassInteractor> interactors_;
    std::array<std::array<const Model*, 3>, static_cast<std::size_t>(PropType::Count)> propModels_{};
    std::vector<glm::mat4> propMatrices_;
};

}  // namespace ashwa
