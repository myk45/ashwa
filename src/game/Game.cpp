#include "game/Game.h"

#include <algorithm>
#include <map>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <format>
#include <fstream>
#include <sstream>

#include <SDL.h>
#include <glm/gtc/matrix_transform.hpp>

#include "audio/AudioEngine.h"
#include "core/Input.h"
#include "core/Log.h"
#include "core/Paths.h"
#include "core/MathUtil.h"
#include "core/Platform.h"
#include "game/Atmosphere.h"
#include "game/Breeds.h"
#include "gfx/GL.h"
#include "gfx/ParticleSystem.h"
#include "gfx/Screenshot.h"
#include "gfx/UiRenderer.h"
#include "world/World.h"

namespace ashwa {
namespace {

bool SDL_RWops_close_if_exists(const std::string& path) {
    SDL_RWops* rw = SDL_RWFromFile(path.c_str(), "rb");
    if (!rw) return false;
    SDL_RWclose(rw);
    return true;
}

const glm::vec4 kWhite{1.0f, 1.0f, 1.0f, 1.0f};
const glm::vec4 kGold{1.0f, 0.83f, 0.45f, 1.0f};
const glm::vec4 kSoft{0.92f, 0.9f, 0.85f, 0.9f};
const glm::vec4 kPanel{0.05f, 0.05f, 0.07f, 0.45f};

/// How far each kind of scenery is drawn (metres), and its wind sway.
struct PropLook {
    float maxDistance;
    float sway;
    bool twoSided;
    bool shadow;
};

PropLook propLook(PropType t) {
    switch (t) {
        case PropType::Oak:
        case PropType::Pine:
        case PropType::Birch:
        case PropType::Banyan:
        case PropType::AppleTree: return {2000.0f, 1.0f, true, true};
        case PropType::Bush: return {260.0f, 0.8f, true, true};
        case PropType::Reeds: return {140.0f, 1.8f, true, false};
        case PropType::Sunflower: return {180.0f, 1.2f, true, false};
        case PropType::LilyPad: return {120.0f, 0.0f, true, false};
        case PropType::Rock:
        case PropType::FlatRock:
        case PropType::Log:
        case PropType::Signpost:
        case PropType::Campfire: return {220.0f, 0.0f, false, true};
        case PropType::Fence:
        case PropType::Cart:
        case PropType::Haystack:
        case PropType::Well:
        case PropType::Tent:
        case PropType::Shrine: return {400.0f, 0.0f, false, true};
        case PropType::PrayerFlags: return {300.0f, 2.0f, true, false};
        default: return {2000.0f, 0.0f, false, true};
    }
}

std::string hhmm(float hours) {
    const int total = static_cast<int>(hours * 60.0f) % (24 * 60);
    return std::format("{:02}:{:02}", total / 60, total % 60);
}

/// Compass bearing (radians clockwise from north = -Z) of a planar direction.
float bearingOf(glm::vec2 d) { return std::atan2(d.x, -d.y); }

}  // namespace

Game::Game(const GameOptions& options) : options_(options), npcs_(options.seed ^ 0x5151u) {
    WindowConfig wc = options_.window;
    wc.title = "Ashwa";
    window_ = std::make_unique<Window>(wc);
    input_ = std::make_unique<Input>();
    if (!options_.mute) audio_ = std::make_unique<AudioEngine>();

    switch (options_.quality) {
        case Quality::High: settings_ = GraphicsSettings::high(); break;
        case Quality::Low: settings_ = GraphicsSettings::low(); break;
        case Quality::Phone: settings_ = GraphicsSettings::phone(); break;
    }
    if constexpr (platform::kMobile) {
        if (options_.quality == Quality::High) settings_ = GraphicsSettings::phone();
    }
    renderer_ = std::make_unique<Renderer>(settings_);
    particles_ = std::make_unique<ParticleSystem>();
    ui_ = std::make_unique<UiRenderer>();

    const auto t0 = std::chrono::steady_clock::now();
    WorldConfig wcfg;
    wcfg.seed = options_.seed;
    if constexpr (platform::kMobile) wcfg.grassResolution = 1024;
    world_ = std::make_unique<World>(wcfg);
    renderer_->setWorld(*world_);
    log::info("world built in {} ms", std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());

    // pick the starting breed
    if (!options_.breed.empty()) {
        for (std::size_t i = 0; i < kBreedCount; ++i) {
            if (options_.breed == kBreeds[i].id) breedIndex_ = i;
        }
    }
    const bool resumed = !options_.fresh && options_.breed.empty() && load();
    if (!resumed) chooseBreed(breedIndex_);
    if (options_.hour) hours_ = *options_.hour;
    cloudCover_ = cloudTarget_ = options_.clouds;
    if (options_.at) horse_.teleport(*options_.at, options_.heading.value_or(horse_.heading()), *world_);
    else if (options_.heading) horse_.teleport(horse_.position(), *options_.heading, *world_);
    if (!options_.noNpcs) npcs_.populate(*world_);

    rig_.reset(horse_.position3() + glm::vec3(0, 1.4f, 0), horse_.heading());
    showHud_ = !options_.noHud;
    if (options_.skipTitle || !options_.breed.empty() || !options_.screenshotPath.empty() || options_.benchmarkSeconds > 0.0f) {
        startPlaying();
    }
    const glm::ivec2 size = window_->drawableSize();
    uiScale_ = options_.uiScale > 0.0f ? options_.uiScale
                                         : std::max(1.0f, static_cast<float>(size.y) / 720.0f) * (platform::kMobile ? 1.35f : 1.0f);
    fullnessShown_ = horse_.fullness();
    if (audio_) audio_->setMusicStyle(MusicStyle::Day);
}

Game::~Game() {
    if (screen_ == Screen::Playing || screen_ == Screen::Paused) save();
}

std::string Game::savePath() const {
    char* base = SDL_GetPrefPath("myk45", "ashwa");
    std::string p = base ? base : "./";
    SDL_free(base);
    return p + "save.txt";
}

void Game::save() const {
    if (!options_.screenshotPath.empty() || options_.benchmarkSeconds > 0.0f || options_.autopilot) return;
    std::ofstream f(savePath());
    if (!f) return;
    f << "breed " << horse_.breed().id << "\n";
    f << "pos " << horse_.position().x << " " << horse_.position().y << " " << horse_.heading() << "\n";
    f << "fullness " << horse_.fullness() << "\n";
    f << "hours " << hours_ << "\n";
    f << "treats " << treatsEaten_ << "\n";
    for (const std::string& d : discovered_) f << "found " << d << "\n";
}

bool Game::load() {
    std::ifstream f(savePath());
    if (!f) return false;
    std::string line;
    glm::vec2 pos{0.0f};
    float heading = 0.0f, fullness = 0.4f;
    bool havePos = false;
    while (std::getline(f, line)) {
        std::istringstream ss(line);
        std::string key;
        ss >> key;
        if (key == "breed") {
            std::string id;
            ss >> id;
            for (std::size_t i = 0; i < kBreedCount; ++i) {
                if (id == kBreeds[i].id) breedIndex_ = i;
            }
        } else if (key == "pos") {
            ss >> pos.x >> pos.y >> heading;
            havePos = true;
        } else if (key == "fullness") {
            ss >> fullness;
        } else if (key == "hours") {
            ss >> hours_;
        } else if (key == "treats") {
            ss >> treatsEaten_;
        } else if (key == "found") {
            std::string rest;
            std::getline(ss, rest);
            if (!rest.empty() && rest.front() == ' ') rest.erase(0, 1);
            discovered_.insert(rest);
        }
    }
    chooseBreed(breedIndex_);
    if (havePos && world_->terrain().inside(pos, 120.0f)) horse_.teleport(pos, heading, *world_);
    horse_.setFullness(std::clamp(fullness, 0.0f, 1.0f));
    log::info("resumed save: {} at ({:.0f}, {:.0f}), {} landmarks found", horse_.breed().name, pos.x, pos.y, discovered_.size());
    return true;
}

void Game::chooseBreed(std::size_t index) {
    breedIndex_ = index % kBreedCount;
    const glm::vec2 p = screen_ == Screen::Playing ? horse_.position() : world_->spawnPoint();
    const float heading = screen_ == Screen::Playing ? horse_.heading() : 2.4f;
    const float fullness = horse_.fullness();
    horse_ = Horse(kBreeds[breedIndex_], p, heading);
    horse_.teleport(p, heading, *world_);
    horse_.setFullness(fullness);
    models_.tryGet(std::string("horse_") + kBreeds[breedIndex_].id);
}

void Game::startPlaying() {
    screen_ = Screen::Playing;
    rig_.reset(horse_.position3() + glm::vec3(0, 1.4f, 0), horse_.heading());
    rig_.setDistance(6.5f * horse_.breed().scale);
    rig_.setPitch(0.28f);
    if (discovered_.empty()) {
        message(std::format("You are a {}", horse_.breed().name),
                platform::kMobile ? "Hold EAT to graze. Explore and find all the landmarks."
                                  : "Hold E to graze. Shift to gallop. Explore and find all the landmarks.",
                6.0f);
    } else {
        message("Welcome back", std::format("{} of {} landmarks found", discovered_.size(), world_->landmarks().size()));
    }
}

void Game::message(std::string title, std::string body, float duration) {
    messages_.push_back({std::move(title), std::move(body), 0.0f, duration});
    if (messages_.size() > 3) messages_.erase(messages_.begin());
}

int Game::run() {
    auto last = std::chrono::steady_clock::now();
    while (running_) {
        const auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        frameTime_ = dt;
        // screenshots and benchmarks use a fixed step so results are reproducible
        if (!options_.screenshotPath.empty()) dt = 1.0f / 60.0f;
        dt = std::min(dt, 0.1f);
        frame(dt);
    }
    return 0;
}

void Game::injectScriptedInput() {
    // Presses and releases real SDL key events, so tests exercise the same path as a player.
    if (options_.inputScript.empty() || screen_ != Screen::Playing) return;
    static const std::map<std::string, SDL_Scancode> names = {
        {"w", SDL_SCANCODE_W}, {"a", SDL_SCANCODE_A}, {"s", SDL_SCANCODE_S}, {"d", SDL_SCANCODE_D},
        {"shift", SDL_SCANCODE_LSHIFT}, {"ctrl", SDL_SCANCODE_LCTRL}, {"space", SDL_SCANCODE_SPACE},
        {"e", SDL_SCANCODE_E}, {"q", SDL_SCANCODE_Q}, {"z", SDL_SCANCODE_Z}, {"up", SDL_SCANCODE_UP},
        {"left", SDL_SCANCODE_LEFT}, {"right", SDL_SCANCODE_RIGHT}};
    scriptClock_ = scriptClock_ < 0.0f ? 0.0f : scriptClock_ + 1.0f / 60.0f;
    std::map<SDL_Scancode, bool> want;
    std::string_view rest = options_.inputScript;
    while (!rest.empty()) {
        const std::size_t comma = rest.find(',');
        const std::string item(rest.substr(0, comma));
        rest = comma == std::string_view::npos ? std::string_view{} : rest.substr(comma + 1);
        const std::size_t c1 = item.find(':'), c2 = item.rfind(':');
        if (c1 == std::string::npos || c2 == c1) continue;
        const auto it = names.find(item.substr(0, c1));
        if (it == names.end()) continue;
        const float t0 = std::stof(item.substr(c1 + 1, c2 - c1 - 1)), t1 = std::stof(item.substr(c2 + 1));
        want[it->second] = want[it->second] || (scriptClock_ >= t0 && scriptClock_ < t1);
    }
    for (const auto& [code, on] : want) {
        if (on == scriptKeys_[code]) continue;
        scriptKeys_[code] = on;
        SDL_Event ev{};
        ev.type = on ? SDL_KEYDOWN : SDL_KEYUP;
        ev.key.keysym.scancode = code;
        ev.key.state = on ? SDL_PRESSED : SDL_RELEASED;
        SDL_PushEvent(&ev);
        log::info("INPUT {} {} at {:.2f}s: horse at ({:.1f}, {:.1f}) heading {:.2f} speed {:.1f} gait {}", SDL_GetScancodeName(code),
                  on ? "down" : "up", scriptClock_, horse_.position().x, horse_.position().y, horse_.heading(), horse_.speed(),
                  gaitName(horse_.gait()));
    }
}

void Game::frame(float dt) {
    input_->beginFrame(window_->aspect());
    injectScriptedInput();
    SDL_Event e;
    while (SDL_PollEvent(&e)) input_->handleEvent(e);
    if (input_->quitRequested()) running_ = false;
    if (input_->backgrounded()) {
        if (audio_) audio_->setPaused(true);
        if (screen_ == Screen::Playing) {
            screen_ = Screen::Paused;
            save();
        }
        SDL_Delay(50);
        return;
    }
    if (audio_) audio_->setPaused(false);
    if (input_->pressed(Action::ToggleFullscreen)) window_->toggleFullscreen();
    if (input_->pressed(Action::ToggleStats)) showStats_ = !showStats_;
    if (input_->pressed(Action::ToggleHud)) showHud_ = !showHud_;
    if (input_->pressed(Action::ToggleRayTracing)) {
        settings_.rayTracing = !settings_.rayTracing;
        renderer_->applySettings(settings_);
    }
    update(dt);
    render();

    if (!options_.screenshotPath.empty()) {
        screenshotTimer_ += dt;
        if (screenshotTimer_ >= options_.screenshotDelay) {
            if (saveScreenshot(options_.screenshotPath, window_->drawableSize())) log::info("saved {}", options_.screenshotPath);
            running_ = false;
        }
    }
    if (options_.benchmarkSeconds > 0.0f) {
        benchmarkTimer_ += frameTime_;
        if (benchmarkTimer_ > 3.0f) {
            ++benchmarkFrames_;
            benchmarkWorst_ = std::max(benchmarkWorst_, frameTime_);
        }
        if (benchmarkTimer_ > options_.benchmarkSeconds + 3.0f) {
            const RenderStats& s = renderer_->stats();
            std::printf("BENCHMARK %.1f fps avg, worst frame %.1f ms, %d draw calls, %d instances, %d grass blocks, %d skinned\n",
                        static_cast<float>(benchmarkFrames_) / options_.benchmarkSeconds, benchmarkWorst_ * 1000.0f, s.drawCalls,
                        s.instances, s.grassBlocks, s.skinned);
            running_ = false;
        }
    }
    window_->swapBuffers();
}

void Game::update(float dt) {
    menuTime_ += dt;
    fpsSmoothed_ += (1.0f / std::max(frameTime_, 1e-4f) - fpsSmoothed_) * 0.05f;
    if (screen_ == Screen::Playing) {
        const float sdt = dt * options_.timeScale;
        time_ += sdt;
        updatePlaying(sdt);
    } else {
        time_ += dt;
        updateMenus(dt);
    }
    updateEnvironment(dt);
    for (Message& m : messages_) m.time += dt;
    std::erase_if(messages_, [](const Message& m) { return m.time > m.duration; });
    particles_->update(dt);
    spawnAmbientParticles(dt);
    updateCamera(dt);
    updateAudio(dt);
}

void Game::updateMenus(float dt) {
    const auto tap = input_->tap();
    if (screen_ == Screen::Title) {
        if (input_->pressed(Action::Confirm) || input_->pressed(Action::Jump) || tap) screen_ = Screen::Breeds;
        if (input_->pressed(Action::Pause) && !platform::kMobile) running_ = false;
    } else if (screen_ == Screen::Breeds) {
        int step = 0;
        if (input_->pressed(Action::MoveLeft)) step = -1;
        if (input_->pressed(Action::MoveRight)) step = 1;
        bool go = input_->pressed(Action::Confirm) || input_->pressed(Action::Jump);
        if (tap) {
            if (tap->x < 0.18f) step = -1;
            else if (tap->x > 0.82f) step = 1;
            else if (tap->y > 0.72f) go = true;
        }
        if (step != 0) {
            chooseBreed((breedIndex_ + kBreedCount + static_cast<std::size_t>(step + static_cast<int>(kBreedCount))) % kBreedCount);
            if (audio_) audio_->play(Sfx::Click, 0.5f);
        }
        if (go) {
            if (audio_) audio_->playAt(Sfx::Neigh, horse_.position3(), 0.8f, 0.0f);
            startPlaying();
        }
        if (input_->pressed(Action::Pause)) screen_ = Screen::Title;
    } else if (screen_ == Screen::Paused) {
        if (input_->pressed(Action::Pause) || input_->pressed(Action::Confirm)) screen_ = Screen::Playing;
        if (tap) {
            if (tap->y > 0.45f && tap->y < 0.58f) screen_ = Screen::Playing;
            else if (tap->y >= 0.58f && tap->y < 0.7f) {
                screen_ = Screen::Breeds;
            }
        }
        if (input_->pressed(Action::Map)) screen_ = Screen::Breeds;
    }
    // keep the horse breathing in menus
    HorseIntent idle;
    HorseEvents ev;
    horse_.update(dt, idle, *world_, ev);
}

HorseIntent Game::playerIntent() {
    HorseIntent in;
    const glm::vec2 keys = input_->keyAxis();
    const glm::vec2 stick = input_->stickAxis();
    if (keys != glm::vec2(0.0f)) {
        // Keyboard / d-pad: steer the horse like a rider. W goes, A/D turn relative to where the
        // horse faces (so the camera swinging round behind it never changes the meaning of a key),
        // S turns back the way you came.
        const float steer = -keys.x;  // +heading is to the horse's left
        const float h = horse_.heading();
        if (keys.y > 0.0f) {
            in.move = forwardOf(h + steer * 0.75f);
        } else if (keys.y < 0.0f) {
            in.move = forwardOf(h + kPi * 0.6f * (steer >= 0.0f ? 1.0f : -1.0f)) * 0.4f;
        } else {
            in.move = forwardOf(h + steer * 1.1f) * 0.32f;  // turning on the spot at a walk
        }
    } else if (glm::length(stick) > 0.05f) {
        // analog stick / touch joystick: push the way you want to go, relative to the camera
        const glm::vec2 f = rig_.planarForward();
        const glm::vec2 right{-f.y, f.x};
        in.move = f * stick.y + right * stick.x;
        if (glm::length(in.move) > 1.0f) in.move = glm::normalize(in.move);
    }
    in.sprint = input_->held(Action::Sprint);
    in.walk = input_->held(Action::Walk);
    in.eat = input_->held(Action::Eat);
    in.jump = input_->pressed(Action::Jump);
    in.neigh = input_->pressed(Action::Neigh);
    in.rear = input_->pressed(Action::Rear);
    // on a touch screen, pushing the stick all the way canters; the RUN button gallops
    return in;
}

HorseIntent Game::autopilotIntent(float dt) {
    HorseIntent in;
    autoTimer_ -= dt;
    const auto& marks = world_->landmarks();
    if (marks.empty()) return in;
    const glm::vec2 goal = marks[static_cast<std::size_t>(autoLandmark_) % marks.size()].center;
    const glm::vec2 to = goal - horse_.position();
    if (glm::length(to) < 25.0f) autoLandmark_++;
    // graze in good grass when hungry, otherwise travel
    const bool hungry = horse_.fullness() < 0.92f;
    if (autoTimer_ <= 0.0f) {
        autoTimer_ = 8.0f;
        autoGoal_ = glm::vec2(world_->grass(horse_.muzzle()) > 0.5f && hungry ? 1.0f : 0.0f, 0.0f);
    }
    if (autoGoal_.x > 0.5f && autoTimer_ > 3.0f) {
        in.eat = true;
        return in;
    }
    glm::vec2 dir = safeNormalize(to);
    // feel ahead for obstacles and water
    for (float a : {0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.6f, -1.6f}) {
        const glm::vec2 d = forwardOf(headingOf(dir) + a);
        const glm::vec2 probe = horse_.position() + d * 6.0f;
        if (!world_->blocked(probe, 1.0f) && world_->waterDepth(probe) < 0.5f) {
            dir = d;
            break;
        }
    }
    in.move = dir;
    in.sprint = horse_.stamina() > 0.5f && glm::length(to) > 120.0f;
    in.jump = std::fmod(time_, 17.0f) < dt;
    in.neigh = std::fmod(time_, 41.0f) < dt;
    return in;
}

void Game::updatePlaying(float dt) {
    if (input_->pressed(Action::Pause)) {
        screen_ = Screen::Paused;
        save();
        return;
    }
    if (input_->pressed(Action::Map)) showMap_ = !showMap_;
    if (input_->held(Action::TimeForward)) hours_ += dt * 1.5f;
    if (!options_.freezeTime) hours_ += dt * hoursRate_;
    hours_ = std::fmod(hours_, 24.0f);

    HorseIntent intent;
    if (options_.gait) intent = {};
    else if (options_.autopilot || options_.benchmarkSeconds > 0.0f) intent = autopilotIntent(dt);
    else intent = playerIntent();
    // a villager's treat counts as eating when the horse is at their hand
    HorseEvents ev;
    horse_.update(dt, intent, *world_, ev);
    handleHorseEvents(ev);

    if (!options_.noNpcs) {
        NpcEvents nev;
        npcs_.update(dt, horse_, intent.eat, *world_, nev, hours_);
        handleNpcEvents(nev);
    }

    world_->regrow(dt);
    grassUploadTimer_ -= dt;
    if (grassUploadTimer_ <= 0.0f) {
        grassUploadTimer_ = 0.1f;
        glm::ivec4 rect;
        if (world_->takeDirtyRect(rect)) renderer_->updateGrass(*world_, rect);
    }
    updateDiscoveries();

    // fullness milestones
    const float full = horse_.fullness();
    for (float m : {0.5f, 0.75f, 1.0f}) {
        if (full >= m - 0.001f && lastFullnessMilestone_ < m) {
            lastFullnessMilestone_ = m;
            if (m >= 1.0f) message("Belly full!", "A happy, well-fed horse. Time to explore.");
            else message(std::format("{}% full", static_cast<int>(m * 100.0f)), "Mmm, sweet meadow grass.", 2.5f);
        }
    }
    if (full < lastFullnessMilestone_ - 0.3f) lastFullnessMilestone_ = std::floor(full * 4.0f) / 4.0f;

    saveTimer_ -= dt;
    if (saveTimer_ <= 0.0f) {
        saveTimer_ = 30.0f;
        save();
    }
    // weather drifts slowly
    if (std::fmod(time_, 180.0f) < dt) cloudTarget_ = std::clamp(cloudTarget_ + std::sin(time_ * 0.37f) * 0.35f, 0.05f, 0.7f);
}

void Game::handleHorseEvents(const HorseEvents& ev) {
    const glm::vec3 hp = horse_.position3();
    const float scale = horse_.breed().scale;
    const bool onPath = world_->pathMask().sample(hp.x, hp.z) > 0.45f;
    if (ev.hoofbeats > 0 && audio_) {
        const float vol = 0.25f + 0.12f * horse_.gaitBlend();
        Sfx s = onPath ? Sfx::HoofDirt : Sfx::HoofGrass;
        if (horse_.waterDepth() > 0.05f) s = Sfx::Splash;
        for (int i = 0; i < std::min(ev.hoofbeats, 2); ++i) audio_->playAt(s, hp, s == Sfx::Splash ? vol * 0.5f : vol, 0.12f);
    }
    // dust kicked up by the hooves: billowing clouds on trails and dry ground, a little haze
    // and flying clods of earth and grass when galloping across the meadow
    if (ev.hoofbeats > 0 && horse_.gaitBlend() > 1.5f && horse_.waterDepth() <= 0.0f && !horse_.airborne()) {
        const float dry = world_->dryness().sample(hp.x, hp.z);
        const float speedK = std::clamp(horse_.speed() / 12.0f, 0.0f, 1.0f);
        const glm::vec2 fwd = horse_.forward();
        const glm::vec2 side{fwd.y, -fwd.x};
        const float dustiness = onPath ? 1.0f : 0.15f + 0.5f * dry;
        const int puffs = static_cast<int>(std::round((1.0f + 4.0f * speedK) * dustiness * 1.6f));
        for (int i = 0; i < puffs; ++i) {
            Particle p;
            const float a = static_cast<float>(i) * 2.4f + time_ * 7.0f;
            const float along = (std::fmod(a, 2.0f) < 1.0f ? 0.85f : -0.75f) * scale;  // front or hind hooves
            const float across = (std::sin(a * 3.1f) > 0.0f ? 0.22f : -0.22f) * scale;
            const glm::vec2 at = glm::vec2(hp.x, hp.z) + fwd * along + side * across;
            p.position = glm::vec3(at.x, world_->height(at) + 0.12f, at.y);
            // dust hangs where it was kicked up while the horse runs on
            p.velocity = glm::vec3(-fwd.x, 0.0f, -fwd.y) * (0.4f + 0.8f * speedK) +
                         glm::vec3(std::sin(a * 1.7f) * 0.6f, 0.45f + 0.35f * std::cos(a), std::cos(a * 1.3f) * 0.6f);
            const glm::vec3 c = onPath ? glm::vec3(0.70f, 0.60f, 0.46f) : glm::vec3(0.62f, 0.58f, 0.44f);
            p.color = glm::vec4(c * (0.9f + 0.1f * std::sin(a * 2.3f)), (onPath ? 0.55f : 0.22f) * (0.6f + 0.4f * speedK));
            p.size = (0.32f + 0.1f * std::sin(a)) * scale;
            p.grow = 3.5f + 2.0f * speedK;
            p.soft = true;
            p.life = p.maxLife = 2.2f + 1.8f * speedK;
            p.drag = 1.2f;
            p.gravity = -0.08f;  // warm dust drifts up a little
            particles_->emit(p);
        }
        if (horse_.gait() == Gait::Gallop) {
            for (int i = 0; i < 4; ++i) {
                Particle p;
                const float a = static_cast<float>(i) * 1.9f + time_ * 11.0f;
                const glm::vec2 at = glm::vec2(hp.x, hp.z) - fwd * 0.7f * scale + side * (std::sin(a) * 0.25f * scale);
                const float ground = world_->height(at);
                p.position = glm::vec3(at.x, ground + 0.08f, at.y);
                p.velocity = glm::vec3(-fwd.x, 0.0f, -fwd.y) * (2.0f + std::cos(a)) + glm::vec3(std::sin(a * 2.3f) * 0.7f, 2.2f + 0.8f * std::sin(a * 1.3f), std::cos(a * 1.7f) * 0.7f);
                const bool earth = onPath || std::fmod(a, 1.0f) < 0.4f;
                p.color = earth ? glm::vec4(0.30f, 0.23f, 0.15f, 1.0f) : glm::vec4(0.22f, 0.36f, 0.08f, 1.0f);
                p.size = earth ? 0.025f + 0.01f * std::cos(a) : 0.012f;
                if (!earth) p.stretch = 0.07f;  // torn grass blades tumble as streaks
                p.life = p.maxLife = 1.0f;
                p.gravity = 9.8f;
                p.groundY = ground;
                p.fade = false;
                particles_->emit(p);
            }
        }
    }
    if (ev.splashed || (ev.hoofbeats > 0 && horse_.waterDepth() > 0.05f)) {
        for (int i = 0; i < 10; ++i) {
            Particle p;
            const float a = static_cast<float>(i) * 0.63f + time_ * 3.0f;
            p.position = glm::vec3(hp.x, world_->waterLevel() + 0.05f, hp.z) + glm::vec3(std::sin(a), 0.0f, std::cos(a)) * 0.5f * scale;
            p.velocity = glm::vec3(std::sin(a) * 1.2f, 2.5f + std::sin(a * 3.0f), std::cos(a) * 1.2f);
            p.color = glm::vec4(0.85f, 0.92f, 1.0f, 0.6f);
            p.size = 0.05f;
            p.life = p.maxLife = 0.8f;
            p.gravity = 9.8f;
            p.groundY = world_->waterLevel();
            particles_->emit(p);
        }
    }
    if (ev.bite) {
        const glm::vec2 m = horse_.muzzle();
        for (int i = 0; i < 5; ++i) {
            Particle p;
            const float a = static_cast<float>(i) * 1.3f + time_ * 5.0f;
            p.position = glm::vec3(m.x, world_->height(m) + 0.15f, m.y);
            p.velocity = glm::vec3(std::sin(a) * 0.5f, 0.9f + 0.3f * std::cos(a), std::cos(a) * 0.5f);
            p.color = glm::vec4(0.35f, 0.55f, 0.18f, 1.0f);
            p.size = 0.03f;
            p.life = p.maxLife = 0.7f;
            p.gravity = 5.0f;
            p.groundY = world_->height(m);
            particles_->emit(p);
        }
        if (audio_) audio_->playAt(Sfx::Chew, glm::vec3(m.x, hp.y + 0.3f, m.y), 0.45f, 0.1f);
    }
    if (audio_) {
        const float voice = horse_.breed().voice;
        if (ev.neighed || ev.reared) audio_->playAt(Sfx::Neigh, hp + glm::vec3(0, 1.6f, 0), 1.0f, 0.03f);
        if (ev.snorted) audio_->playAt(Sfx::Snort, hp + glm::vec3(0, 1.2f, 0), 0.5f, 0.1f);
        if (ev.jumped) audio_->playAt(Sfx::Snort, hp, 0.4f, 0.1f);
        if (ev.landed) audio_->playAt(Sfx::Land, hp, 0.6f, 0.1f);
        (void)voice;
    }
}

void Game::handleNpcEvents(const NpcEvents& ev) {
    if (audio_) {
        for (const glm::vec3& p : ev.birdsUp) audio_->playAt(Sfx::BirdFlap, p, 0.8f);
        for (const glm::vec3& p : ev.barks) audio_->playAt(Sfx::Bark, p, 0.8f);
        for (std::size_t i = 0; i < ev.calls.size(); ++i) {
            Sfx s = Sfx::Chirp;
            switch (ev.callSpecies[i]) {
                case Species::Sheep: s = Sfx::Baa; break;
                case Species::Cow: s = Sfx::Moo; break;
                case Species::WildHorse: s = Sfx::Whinny; break;
                case Species::Dog: s = Sfx::Bark; break;
                case Species::Fox: s = Sfx::FoxYip; break;
                default: break;
            }
            audio_->playAt(s, ev.calls[i], 0.7f);
        }
    }
    if (ev.treatEaten) {
        horse_.setFullness(std::min(1.0f, horse_.fullness() + 0.12f));
        ++treatsEaten_;
        message("A treat!", "A villager gave you a crunchy apple.", 3.0f);
        if (audio_) audio_->play(Sfx::Treat, 0.6f);
        for (int i = 0; i < 16; ++i) {
            Particle p;
            const float a = static_cast<float>(i) * 0.39f;
            p.position = ev.treatPos;
            p.velocity = glm::vec3(std::sin(a) * 0.8f, 1.2f + 0.5f * std::sin(a * 3.0f), std::cos(a) * 0.8f);
            p.color = glm::vec4(1.0f, 0.85f, 0.4f, 1.0f);
            p.size = 0.04f;
            p.life = p.maxLife = 1.2f;
            p.drag = 2.0f;
            p.glow = 2.0f;
            particles_->emit(p);
        }
    }
    if (ev.herdJoined) {
        message("New friends", "The wild horses accept you. Gallop and they will run with you.", 4.5f);
        if (audio_) audio_->playAt(Sfx::Whinny, horse_.position3(), 0.9f);
    }
}

void Game::updateDiscoveries() {
    nearestLandmark_.clear();
    float best = 160.0f;
    for (const Landmark& l : world_->landmarks()) {
        const float d = glm::length(l.center - horse_.position());
        if (d < l.radius && !discovered_.count(l.name)) {
            discovered_.insert(l.name);
            message(l.name, l.blurb, 5.0f);
            if (audio_) audio_->play(Sfx::Discover, 0.6f);
            if (discovered_.size() == world_->landmarks().size()) {
                message("Every landmark found!", "You know every corner of the valley. Keep grazing, wanderer.", 7.0f);
            }
            save();
        }
        if (d < best) {
            best = d;
            nearestLandmark_ = l.name;
        }
    }
}

void Game::updateEnvironment(float dt) {
    cloudCover_ += (cloudTarget_ - cloudCover_) * damp(0.02f, dt);
    wind_ = glm::vec2(std::cos(time_ * 0.03f), std::sin(time_ * 0.03f)) * (0.8f + 0.4f * std::sin(time_ * 0.11f));
    const float hours = screen_ == Screen::Playing || screen_ == Screen::Paused || options_.hour ? hours_ : 17.2f;
    env_ = computeEnvironment(hours, time_, cloudCover_, wind_);
}

void Game::updateCamera(float dt) {
    const float scale = horse_.breed().scale;
    const glm::vec3 hp = horse_.position3();
    const glm::vec2 f = horse_.forward();
    const glm::vec3 fwd{f.x, 0.0f, f.y};
    const glm::vec3 left{f.y, 0.0f, -f.x};
    if (!options_.lineup.empty()) {
        // a row of horses side by side: look at their left flanks
        const float n = static_cast<float>(std::count(options_.lineup.begin(), options_.lineup.end(), ',') + 1);
        const float width = (n - 1.0f) * 3.2f;
        const glm::vec3 c = hp + glm::vec3(0.0f, 1.0f, 0.0f) + left * 0.0f + fwd * 0.0f;
        const glm::vec3 eye = c + left * (width * 0.9f + 6.0f) + glm::vec3(0, 0.6f, 0) - glm::vec3(0, 0, 0);
        camera_.setPerspective(glm::radians(40.0f), window_->aspect(), 0.1f, 2600.0f);
        camera_.lookAt(eye, c + glm::vec3(-f.x, 0, -f.y) * (width * 0.5f));
        return;
    }
    if (screen_ == Screen::Title) {
        rig_.orbit(dt, hp + glm::vec3(0, 1.4f * scale, 0), 7.5f * scale, 1.5f * scale, 0.12f, world_.get());
        rig_.apply(camera_, window_->aspect());
        return;
    }
    if (screen_ == Screen::Breeds) {
        rig_.orbit(dt, hp + glm::vec3(0, 1.1f * scale, 0) + left * 0.0f, 5.2f * scale, 0.6f * scale, 0.25f, world_.get());
        rig_.apply(camera_, window_->aspect());
        return;
    }
    const glm::vec3 target = hp + glm::vec3(0.0f, 1.45f * scale, 0.0f) + fwd * 0.3f;
    switch (options_.view) {
        case ViewPreset::Follow:
            rig_.setOverview(showMap_ && false);
            rig_.follow(dt, target, horse_.heading(), horse_.speed(), screen_ == Screen::Playing ? input_.get() : nullptr,
                        !input_->touchMode() || true, *world_);
            rig_.apply(camera_, window_->aspect());
            return;
        case ViewPreset::Side: {
            const glm::vec3 eye = hp + left * 5.2f * scale + glm::vec3(0, 1.1f * scale, 0);
            camera_.setPerspective(glm::radians(45.0f), window_->aspect(), 0.1f, 2600.0f);
            camera_.lookAt(eye, hp + glm::vec3(0, 1.05f * scale, 0));
            return;
        }
        case ViewPreset::Front: {
            const glm::vec3 eye = hp + fwd * 5.0f * scale + left * 1.6f * scale + glm::vec3(0, 1.3f * scale, 0);
            camera_.setPerspective(glm::radians(45.0f), window_->aspect(), 0.1f, 2600.0f);
            camera_.lookAt(eye, hp + glm::vec3(0, 1.2f * scale, 0) + fwd * 0.5f);
            return;
        }
        case ViewPreset::Closeup: {
            const glm::vec3 head = hp + fwd * 1.0f * scale + glm::vec3(0, 1.55f * scale, 0);
            const glm::vec3 eye = head + fwd * 1.4f + left * 1.3f + glm::vec3(0, 0.1f, 0);
            camera_.setPerspective(glm::radians(40.0f), window_->aspect(), 0.05f, 2600.0f);
            camera_.lookAt(eye, head);
            return;
        }
        case ViewPreset::Aerial: {
            const glm::vec3 eye = hp - fwd * 45.0f + glm::vec3(0, 38.0f, 0);
            camera_.setPerspective(glm::radians(55.0f), window_->aspect(), 0.2f, 3000.0f);
            camera_.lookAt(eye, hp + fwd * 25.0f);
            return;
        }
        case ViewPreset::Low: {
            glm::vec3 eye = hp - fwd * 4.5f * scale + left * 1.5f + glm::vec3(0, 0.35f, 0);
            eye.y = std::max(eye.y, world_->height({eye.x, eye.z}) + 0.3f);
            camera_.setPerspective(glm::radians(50.0f), window_->aspect(), 0.05f, 2600.0f);
            camera_.lookAt(eye, hp + glm::vec3(0, 1.0f * scale, 0) + fwd * 2.0f);
            return;
        }
        case ViewPreset::Orbit:
            rig_.orbit(dt, hp + glm::vec3(0, 1.2f * scale, 0), 7.0f * scale, 1.2f * scale, 0.2f, world_.get());
            rig_.apply(camera_, window_->aspect());
            return;
    }
}

void Game::updateAudio(float dt) {
    if (!audio_) return;
    audio_->setListener(camera_.position(), camera_.right());
    const float day = 1.0f - env_.night;
    const float speedK = std::clamp(horse_.speed() / 12.0f, 0.0f, 1.0f);
    const float altitude = std::clamp((camera_.position().y - 20.0f) / 80.0f, 0.0f, 1.0f);
    audio_->setLoopVolume(Loop::Wind, 0.12f + 0.3f * speedK + 0.2f * altitude + 0.1f * cloudCover_);
    audio_->setLoopVolume(Loop::Birds, 0.35f * day * (1.0f - 0.5f * cloudCover_));
    audio_->setLoopVolume(Loop::Crickets, 0.35f * env_.night);
    float lakeDist = 1e9f;
    for (const Lake& l : world_->lakes()) lakeDist = std::min(lakeDist, glm::length(l.center - horse_.position()) - l.radius);
    audio_->setLoopVolume(Loop::Water, 0.4f * std::clamp(1.0f - lakeDist / 40.0f, 0.0f, 1.0f));
    audio_->setLoopVolume(Loop::Music, screen_ == Screen::Playing ? 0.28f : 0.4f);
    musicTimer_ -= dt;
    if (musicTimer_ <= 0.0f) {
        musicTimer_ = 5.0f;
        audio_->setMusicStyle(env_.night > 0.5f ? MusicStyle::Night : MusicStyle::Day);
    }
}

void Game::spawnAmbientParticles(float dt) {
    // fireflies at night, drifting pollen and butterflies by day
    const glm::vec3 c = camera_.position();
    static float acc = 0.0f;
    acc += dt;
    const float rate = 0.05f;
    while (acc > rate) {
        acc -= rate;
        const float a = std::fmod(time_ * 7.13f + acc * 91.0f, kTau);
        const float r = 4.0f + std::fmod(time_ * 13.7f, 26.0f);
        const glm::vec2 p{c.x + std::cos(a * 3.7f) * r, c.z + std::sin(a * 3.7f) * r};
        if (world_->waterDepth(p) > 0.3f) continue;
        Particle q;
        const float ground = world_->height(p);
        if (env_.night > 0.5f) {
            q.position = glm::vec3(p.x, ground + 0.4f + std::fmod(a * 5.0f, 1.5f), p.y);
            q.velocity = glm::vec3(std::sin(a * 9.0f), 0.1f * std::cos(a * 4.0f), std::cos(a * 7.0f)) * 0.25f;
            q.color = glm::vec4(0.75f, 1.0f, 0.35f, 1.0f);
            q.size = 0.035f;
            q.life = q.maxLife = 5.0f;
            q.glow = 6.0f;
            q.flicker = 1.2f + std::fmod(a, 1.0f);
        } else {
            if (std::fmod(a * 11.0f, 1.0f) > 0.35f) continue;
            q.position = glm::vec3(p.x, ground + 0.5f + std::fmod(a * 5.0f, 3.0f), p.y);
            q.velocity = glm::vec3(wind_.x, 0.05f, wind_.y) * 0.5f;
            q.color = glm::vec4(1.0f, 0.97f, 0.85f, 0.5f);
            q.size = 0.015f;
            q.life = q.maxLife = 6.0f;
        }
        particles_->emit(q);
    }
    // campfire flames and smoke near the player
    for (const Prop& pr : world_->props()) {
        if (pr.type != PropType::Campfire) continue;
        if (glm::length(glm::vec2(pr.position.x, pr.position.z) - glm::vec2(c.x, c.z)) > 120.0f) continue;
        if (std::fmod(time_ * 30.0f, 1.0f) > dt * 30.0f * 0.8f) continue;
        Particle f;
        const float a = time_ * 17.0f;
        f.position = pr.position + glm::vec3(std::sin(a) * 0.2f, 0.2f, std::cos(a * 1.3f) * 0.2f);
        f.velocity = glm::vec3(0.0f, 1.2f, 0.0f);
        f.color = glm::vec4(1.0f, 0.55f, 0.15f, 1.0f);
        f.size = 0.18f;
        f.life = f.maxLife = 0.6f;
        f.glow = 5.0f;
        f.shrink = true;
        particles_->emit(f);
        Particle s = f;
        s.color = glm::vec4(0.4f, 0.4f, 0.42f, 0.18f);
        s.glow = 0.0f;
        s.size = 0.35f;
        s.shrink = false;
        s.position.y += 0.8f;
        s.velocity = glm::vec3(wind_.x * 0.4f, 0.9f, wind_.y * 0.4f);
        s.life = s.maxLife = 4.0f;
        particles_->emit(s);
    }
}

glm::mat4 Game::creatureMatrix(glm::vec3 pos, float heading, float scale, float pitch, float roll) const {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), pos);
    m = glm::rotate(m, heading, glm::vec3(0, 1, 0));
    m = glm::rotate(m, -pitch, glm::vec3(1, 0, 0));
    m = glm::rotate(m, roll, glm::vec3(0, 0, 1));
    return glm::scale(m, glm::vec3(scale));
}

QuadrupedAnimator& Game::quadAnimator(const Model& model) {
    auto& a = quadAnimators_[&model];
    if (!a) a = std::make_unique<QuadrupedAnimator>(model.skeleton());
    return *a;
}

void Game::submitQuadruped(const Model& model, const LocomotionState& s, const glm::mat4& world, const glm::vec4& tint) {
    if (!model.skinned()) {
        renderer_->submitModel(model, world, tint);
        return;
    }
    quadAnimator(model).evaluate(s, pose_);
    model.skeleton().skinMatrices(pose_, world, skin_, scratch_);
    renderer_->submitSkinned(model, skin_, tint);
}

void Game::render() {
    const glm::ivec2 size = window_->drawableSize();
    renderer_->beginFrame(camera_, env_, size);
    submitWorld();
    if (!options_.lineup.empty()) submitLineup();
    else submitHorse();
    if (screen_ == Screen::Playing || screen_ == Screen::Paused) submitNpcs();
    renderer_->setInteractors(interactors_);
    renderer_->renderScene();
    // dust and debris are lit by the sun (and moon) plus the sky, like everything else
    particles_->render(camera_, env_.sunColor * std::max(env_.sunDirection.y, 0.0f) * 0.9f + env_.skyAmbient);
    renderer_->present();

    ui_->begin(size, uiScale_);
    switch (screen_) {
        case Screen::Title: drawTitle(); break;
        case Screen::Breeds: drawBreedPicker(); break;
        case Screen::Playing:
            if (showHud_) drawHud();
            if (showMap_) drawMap();
            break;
        case Screen::Paused: drawPause(); break;
    }
    if (showStats_) {
        const RenderStats& s = renderer_->stats();
        const glm::vec2 scr = ui_->screenSize();
        ui_->text({scr.x - 10.0f, scr.y - 70.0f},
                  std::format("{:.0f} fps  {} draws  {} inst  {} grass blocks  {} skinned  {} lights", fpsSmoothed_, s.drawCalls,
                              s.instances, s.grassBlocks, s.skinned, s.lights),
                  1.6f, kSoft, Align::Right);
        ui_->text({scr.x - 10.0f, scr.y - 50.0f},
                  std::format("pos {:.0f} {:.0f}  h {:.1f}  {}", horse_.position().x, horse_.position().y, horse_.position3().y,
                              settings_.rayTracing ? "ray-marched AO/volumetrics/SSR on (F4)" : "fast mode (F4)"),
                  1.6f, kSoft, Align::Right);
    }
    ui_->end();
}

void Game::loadPropModels() {
    for (std::size_t t = 0; t < propModels_.size(); ++t) {
        const std::string name = World::propModelName(static_cast<PropType>(t));
        propModels_[t][0] = models_.tryGet(name);
        for (int l = 1; l < 3; ++l) {
            const std::string lodName = std::format("{}_lod{}", name, l);
            const bool exists = SDL_RWops_close_if_exists(Assets::resolve("models/" + lodName + ".glb"));
            propModels_[t][static_cast<std::size_t>(l)] = exists ? models_.tryGet(lodName) : nullptr;
        }
    }
    propMatrices_.clear();
    for (const Prop& p : world_->props()) {
        glm::mat4 w = glm::translate(glm::mat4(1.0f), p.position);
        w = glm::rotate(w, p.yaw, glm::vec3(0, 1, 0));
        propMatrices_.push_back(glm::scale(w, glm::vec3(p.scale)));
    }
}

void Game::submitWorld() {
    interactors_.clear();
    if (propMatrices_.size() != world_->props().size()) loadPropModels();
    const glm::vec3 eye = camera_.position();
    const float drawDist = settings_.drawDistance;
    const float lodScale = settings_.mobile ? 0.6f : 1.0f;
    const Model* windmill = propModels_[static_cast<std::size_t>(PropType::Windmill)][0];
    const int sails = windmill ? windmill->findPart("sails") : -1;
    const glm::mat4 sailSpin = glm::rotate(glm::mat4(1.0f), time_ * 0.7f, glm::vec3(0, 0, 1));
    const auto& props = world_->props();
    for (std::size_t i = 0; i < props.size(); ++i) {
        const Prop& p = props[i];
        const auto& lods = propModels_[static_cast<std::size_t>(p.type)];
        if (!lods[0]) continue;
        const PropLook look = propLook(p.type);
        const glm::vec3 d = p.position - eye;
        const float dist2 = d.x * d.x + d.z * d.z;
        const float maxD = std::min(look.maxDistance * (settings_.mobile ? 0.7f : 1.0f), drawDist + 300.0f);
        if (dist2 > maxD * maxD) continue;
        // level of detail by distance (scaled by the prop's size)
        const Model* m = lods[0];
        const float k = p.scale * lodScale;
        if (lods[2] && dist2 > (260.0f * k) * (260.0f * k)) m = lods[2];
        else if (lods[1] && dist2 > (70.0f * k) * (70.0f * k)) m = lods[1];
        std::uint32_t flags = draw::kDefault;
        if (look.twoSided) flags |= draw::kTwoSided;
        if (!look.shadow) flags |= draw::kNoShadow;
        // distant small things don't need shadows
        if (dist2 > 140.0f * 140.0f && p.type > PropType::AppleTree && p.type < PropType::Windmill) flags |= draw::kNoShadow;
        const glm::vec4 extra{0.0f, look.sway, p.position.x * 0.37f + p.position.z * 0.21f, 0.0f};
        const glm::mat4& w = propMatrices_[i];
        if (p.type == PropType::Windmill && sails >= 0) renderer_->submitModel(*m, w, glm::vec4(1.0f), flags, extra, &sailSpin, sails);
        else renderer_->submitModel(*m, w, glm::vec4(1.0f), flags, extra);
        // lights
        if (p.type == PropType::Campfire && dist2 < 200.0f * 200.0f) {
            const float flicker = 0.85f + 0.15f * std::sin(time_ * 13.0f + p.position.x) * std::sin(time_ * 7.3f);
            renderer_->addLight({p.position + glm::vec3(0, 0.6f, 0), 9.0f, glm::vec3(4.0f, 1.8f, 0.6f) * flicker * (0.4f + env_.emissive)});
        } else if ((p.type == PropType::Cottage || p.type == PropType::Hut || p.type == PropType::Shrine) && env_.emissive > 0.2f &&
                   dist2 < 250.0f * 250.0f) {
            renderer_->addLight({p.position + glm::vec3(0, 1.4f, 0), 7.0f, glm::vec3(2.2f, 1.3f, 0.6f) * env_.emissive});
        }
    }
}

void Game::submitHorse() {
    const Model* model = models_.tryGet(std::string("horse_") + horse_.breed().id);
    if (!model) return;
    LocomotionState s;
    s.gait = horse_.gaitBlend();
    s.phase = horse_.stridePhase();
    s.speed = horse_.speed();
    s.turnRate = horse_.turnRate();
    s.graze = horse_.grazeAmount();
    s.chew = horse_.chewPhase();
    s.airborne = horse_.airborne();
    s.airTime = horse_.airTime();
    s.rear = horse_.rearAmount();
    s.neigh = horse_.neighAmount();
    s.time = time_;
    s.seed = 0.3f;
    s.alert = horse_.speed() > 3.0f ? 0.4f : 0.0f;
    if (options_.gait) {
        s.gait = *options_.gait;
        const float hz = s.gait < 1.5f ? 0.9f : s.gait < 2.5f ? 1.35f : s.gait < 3.5f ? 1.6f : 2.1f;
        s.phase = std::fmod(time_ * hz, 1.0f);
        s.speed = s.gait < 0.5f ? 0.0f : (s.gait < 1.5f ? 1.7f : s.gait < 2.5f ? 3.9f : s.gait < 3.5f ? 7.0f : 12.5f);
    }
    const float scale = horse_.breed().scale;
    const glm::mat4 world = creatureMatrix(horse_.position3(), horse_.heading(), scale, horse_.bodyPitch(), horse_.bodyRoll());
    submitQuadruped(*model, s, world, glm::vec4(1.0f));
    const glm::vec3 hp = horse_.position3();
    const glm::vec2 f = horse_.forward();
    interactors_.push_back({hp + glm::vec3(f.x, 0, f.y) * 0.5f * scale, 0.75f * scale, 1.0f});
    interactors_.push_back({hp - glm::vec3(f.x, 0, f.y) * 0.5f * scale, 0.7f * scale, 1.0f});
}

void Game::submitLineup() {
    // comma-separated breed ids, or "all"
    std::vector<std::string> ids;
    if (options_.lineup == "all") {
        for (const BreedInfo& b : kBreeds) ids.emplace_back(b.id);
    } else {
        std::stringstream ss(options_.lineup);
        std::string id;
        while (std::getline(ss, id, ',')) ids.push_back(id);
    }
    const glm::vec2 f = horse_.forward();
    const glm::vec3 fwd{f.x, 0.0f, f.y};
    for (std::size_t i = 0; i < ids.size(); ++i) {
        const Model* model = models_.tryGet("horse_" + ids[i]);
        if (!model) continue;
        float scale = 1.0f;
        for (const BreedInfo& b : kBreeds) {
            if (ids[i] == b.id) scale = b.scale;
        }
        glm::vec3 p = horse_.position3() - fwd * (static_cast<float>(i) * 3.2f);
        p.y = world_->height({p.x, p.z});
        LocomotionState s;
        s.time = time_ + static_cast<float>(i);
        s.seed = static_cast<float>(i) * 0.37f;
        if (options_.gait) {
            s.gait = *options_.gait;
            s.phase = std::fmod(time_ * 1.2f + static_cast<float>(i) * 0.1f, 1.0f);
            s.speed = 3.0f * s.gait;
        }
        submitQuadruped(*model, s, creatureMatrix(p, horse_.heading(), scale, 0.0f, 0.0f), glm::vec4(1.0f));
    }
}

void Game::submitNpcs() {
    const glm::vec3 eye = camera_.position();
    for (const Npc& n : npcs_.npcs()) {
        const glm::vec3 pos{n.position.x, n.y, n.position.y};
        const float dist = glm::length(pos - eye);
        if (dist > (n.species == Species::Bird || n.species == Species::Rabbit ? 120.0f : 260.0f)) continue;
        const Model* model = models_.tryGet(n.model);
        if (!model) continue;
        const glm::mat4 world = creatureMatrix(pos, n.heading, n.scale, 0.0f, 0.0f);
        switch (n.species) {
            case Species::Person: {
                if (!model->skinned()) {
                    renderer_->submitModel(*model, world, n.tint);
                    break;
                }
                auto& a = bipedAnimators_[model];
                if (!a) a = std::make_unique<BipedAnimator>(model->skeleton());
                BipedState s;
                s.phase = n.phase;
                s.speed = n.speed;
                s.wave = n.wave;
                s.offer = n.offer;
                s.lookYaw = n.lookYaw;
                s.time = time_;
                s.seed = n.seed;
                a->evaluate(s, pose_);
                model->skeleton().skinMatrices(pose_, world, skin_, scratch_);
                renderer_->submitSkinned(*model, skin_, n.tint);
                // the treat: an apple in the offered hand
                if (n.offer > 0.3f) {
                    if (const Model* apple = models_.tryGet("apple")) {
                        const int hand = model->skeleton().find("forearm_R");
                        if (hand >= 0) {
                            scratch_.clear();
                            model->skeleton().globals(pose_, scratch_);
                            const glm::mat4 handM = world * scratch_[static_cast<std::size_t>(hand)] *
                                                    glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.3f, 0.0f));
                            renderer_->submitModel(*apple, glm::translate(glm::mat4(1.0f), glm::vec3(handM[3])) *
                                                               glm::scale(glm::mat4(1.0f), glm::vec3(n.offer)));
                        }
                    }
                }
                break;
            }
            case Species::Bird: {
                if (!model->skinned()) {
                    renderer_->submitModel(*model, world, n.tint, draw::kNoShadow);
                    break;
                }
                auto& a = birdAnimators_[model];
                if (!a) a = std::make_unique<BirdAnimator>(model->skeleton());
                BirdState s;
                s.flap = n.flap;
                s.flying = std::clamp(n.altitude, 0.0f, 1.0f);
                s.peck = n.graze;
                s.time = time_ + n.seed;
                a->evaluate(s, pose_);
                model->skeleton().skinMatrices(pose_, world, skin_, scratch_);
                renderer_->submitSkinned(*model, skin_, n.tint, draw::kNoShadow);
                break;
            }
            default: {
                LocomotionState s;
                s.gait = n.gait;
                s.phase = n.phase;
                s.speed = n.speed;
                s.graze = n.graze;
                s.chew = time_ * 1.3f + n.seed;
                s.time = time_ + n.seed;
                s.lookYaw = n.lookYaw;
                s.alert = n.alert;
                s.seed = n.seed;
                s.hop = n.species == Species::Rabbit ? 1.0f : 0.0f;
                submitQuadruped(*model, s, world, n.tint);
                break;
            }
        }
        if (dist < 40.0f && n.species != Species::Bird) interactors_.push_back({pos, traits(n.species).radius * n.scale * 1.4f, 0.8f});
    }
}

// ---------------------------------------------------------------------------------- HUD

void Game::drawBar(glm::vec2 pos, glm::vec2 size, float value, const glm::vec4& color, const char* label) {
    ui_->rect(pos - glm::vec2(2.0f), size + glm::vec2(4.0f), kPanel);
    ui_->rect(pos, {size.x * std::clamp(value, 0.0f, 1.0f), size.y}, color);
    ui_->text(pos + glm::vec2(6.0f, size.y * 0.5f - 6.0f), label, 1.4f, kWhite);
}

void Game::drawCompass() {
    const glm::vec2 scr = ui_->screenSize();
    const float w = std::min(520.0f, scr.x * 0.5f);
    const glm::vec2 c{scr.x * 0.5f, 22.0f};
    ui_->rect({c.x - w * 0.5f, c.y - 12.0f}, {w, 30.0f}, kPanel);
    const glm::vec3 cf = camera_.forward();
    const float facing = bearingOf({cf.x, cf.z});
    const float fov = kPi * 0.6f;
    const auto place = [&](float bearing) -> std::optional<float> {
        const float d = wrapAngle(bearing - facing);
        if (std::abs(d) > fov * 0.5f) return std::nullopt;
        return c.x + d / (fov * 0.5f) * w * 0.5f;
    };
    const char* names[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    for (int i = 0; i < 8; ++i) {
        if (auto x = place(static_cast<float>(i) * kPi / 4.0f)) {
            ui_->text({*x, c.y - 7.0f}, names[i], i % 2 == 0 ? 2.0f : 1.4f, i == 0 ? glm::vec4(1.0f, 0.55f, 0.4f, 1.0f) : kSoft,
                      Align::Center);
        }
    }
    for (const Landmark& l : world_->landmarks()) {
        const glm::vec2 d = l.center - horse_.position();
        const float dist = glm::length(d);
        if (dist > 700.0f) continue;
        if (auto x = place(bearingOf(d))) {
            const bool found = discovered_.count(l.name) != 0;
            ui_->rect({*x - 3.0f, c.y + 12.0f}, {6.0f, 6.0f}, found ? kGold : glm::vec4(1.0f, 1.0f, 1.0f, 0.7f));
        }
    }
    ui_->rect({c.x - 1.0f, c.y - 14.0f}, {2.0f, 34.0f}, glm::vec4(1.0f, 1.0f, 1.0f, 0.5f));
}

void Game::drawHud() {
    const glm::vec2 scr = ui_->screenSize();
    const bool touch = input_->touchMode();
    // status
    fullnessShown_ += (horse_.fullness() - fullnessShown_) * 0.1f;
    ui_->text({20.0f, 16.0f}, horse_.breed().name, 2.6f, kGold);
    drawBar({20.0f, 48.0f}, {220.0f, 16.0f}, fullnessShown_, glm::vec4(0.55f, 0.78f, 0.3f, 0.9f),
            std::format("Belly {}%", static_cast<int>(fullnessShown_ * 100.0f)).c_str());
    drawBar({20.0f, 72.0f}, {220.0f, 16.0f}, horse_.stamina(), glm::vec4(0.35f, 0.6f, 0.95f, 0.9f), "Stamina");
    ui_->text({20.0f, 98.0f},
              std::format("{}   {:.1f} m/s   {} of {} landmarks", gaitName(horse_.gait()), horse_.speed(), discovered_.size(),
                          world_->landmarks().size()),
              1.5f, kSoft);
    drawCompass();
    if (!nearestLandmark_.empty()) {
        for (const Landmark& l : world_->landmarks()) {
            if (l.name != nearestLandmark_) continue;
            const float d = glm::length(l.center - horse_.position());
            const bool found = discovered_.count(l.name) != 0;
            ui_->text({scr.x * 0.5f, 56.0f}, std::format("{}  {:.0f} m", found ? l.name : std::string("Something nearby..."), d), 1.6f,
                      kSoft, Align::Center);
        }
    }
    // clock
    const float h = std::fmod(hours_, 24.0f);
    ui_->text({scr.x - 20.0f, 16.0f}, hhmm(h), 2.6f, kWhite, Align::Right);
    ui_->text({scr.x - 20.0f, 46.0f}, h < 5.0f || h > 20.0f ? "night" : h < 8.0f ? "dawn" : h < 17.0f ? "day" : "dusk", 1.5f, kSoft,
              Align::Right);
    // eat prompt when standing on good grass
    if (!horse_.grazing() && horse_.speed() < 0.5f && world_->grass(horse_.muzzle()) > 0.5f && horse_.fullness() < 0.97f) {
        ui_->text({scr.x * 0.5f, scr.y * 0.72f}, touch ? "Hold EAT to graze" : "Hold E to graze", 1.8f,
                  glm::vec4(1, 1, 1, 0.55f + 0.3f * std::sin(time_ * 3.0f)), Align::Center);
    }
    if (npcs_.offeringNear(horse_.muzzle(), kTreatReach) >= 0) {
        ui_->text({scr.x * 0.5f, scr.y * 0.66f}, touch ? "Someone has an apple! Walk up and EAT" : "Someone has an apple! Walk up and press E",
                  1.8f, kGold, Align::Center);
    }
    // messages
    float y = scr.y * 0.22f;
    for (const Message& m : messages_) {
        const float a = std::clamp(std::min(m.time * 3.0f, (m.duration - m.time) * 1.5f), 0.0f, 1.0f);
        ui_->text({scr.x * 0.5f, y}, m.title, 3.2f, glm::vec4(kGold.r, kGold.g, kGold.b, a), Align::Center);
        if (!m.body.empty()) ui_->text({scr.x * 0.5f, y + 34.0f}, m.body, 1.7f, glm::vec4(1, 1, 1, 0.9f * a), Align::Center);
        y += 70.0f;
    }
    if (touch) {
        drawTouchControls();
    } else {
        ui_->text({20.0f, scr.y - 26.0f}, "W go  A/D turn  S turn back  Shift gallop  Ctrl walk  E graze  Space jump  Drag mouse look  N neigh  R rear  M map  Esc pause",
                  1.3f, glm::vec4(1, 1, 1, 0.55f));
    }
}

void Game::drawTouchControls() {
    const glm::vec2 scr = ui_->screenSize();
    const float aspect = scr.x / scr.y;
    const auto buttons = TouchLayout::buttons(aspect);
    for (int i = 0; i < TouchLayout::kButtonCount; ++i) {
        const TouchButton& b = buttons[static_cast<std::size_t>(i)];
        const glm::vec2 c = b.center * scr;
        const float r = b.radius * scr.y;
        const bool held = input_->touchButtonHeld(i);
        // a round-ish button from stacked rects
        for (int k = 0; k < 6; ++k) {
            const float t = static_cast<float>(k) / 6.0f;
            const float hw = r * std::sqrt(1.0f - t * t);
            ui_->rect({c.x - hw, c.y - r * (1.0f - t)}, {hw * 2.0f, r * (1.0f - t) * 2.0f},
                      held ? glm::vec4(1.0f, 0.85f, 0.5f, 0.09f) : glm::vec4(1.0f, 1.0f, 1.0f, 0.045f));
        }
        ui_->text({c.x, c.y - 6.0f}, b.label, 1.6f, kWhite, Align::Center);
    }
    if (input_->stickActive()) {
        const glm::vec2 o = input_->stickOrigin() * scr;
        const float r = TouchLayout::kStickRadius * scr.y;
        ui_->rect(o - glm::vec2(r), glm::vec2(r * 2.0f), glm::vec4(1, 1, 1, 0.08f));
        const glm::vec2 k = o + input_->stickVector() * r;
        ui_->rect(k - glm::vec2(r * 0.35f), glm::vec2(r * 0.7f), glm::vec4(1, 1, 1, 0.3f));
    } else {
        ui_->text({scr.x * 0.16f, scr.y * 0.8f}, "drag to move", 1.4f, glm::vec4(1, 1, 1, 0.4f), Align::Center);
    }
}

void Game::drawMap() {
    const glm::vec2 scr = ui_->screenSize();
    const float size = std::min(scr.x, scr.y) * 0.8f;
    const glm::vec2 o{(scr.x - size) * 0.5f, (scr.y - size) * 0.5f};
    ui_->rect(o - glm::vec2(8.0f), glm::vec2(size + 16.0f), glm::vec4(0.1f, 0.08f, 0.05f, 0.85f));
    const int cells = 72;
    const float cell = size / static_cast<float>(cells);
    const float ws = world_->terrain().size();
    for (int z = 0; z < cells; ++z) {
        for (int x = 0; x < cells; ++x) {
            const glm::vec2 p{(static_cast<float>(x) + 0.5f) / static_cast<float>(cells) * ws - ws * 0.5f,
                              (static_cast<float>(z) + 0.5f) / static_cast<float>(cells) * ws - ws * 0.5f};
            const float h = world_->height(p);
            glm::vec3 col;
            if (h < world_->waterLevel()) col = {0.25f, 0.45f, 0.6f};
            else if (h > 60.0f) col = glm::mix(glm::vec3(0.5f, 0.48f, 0.42f), glm::vec3(0.9f), std::clamp((h - 90.0f) / 60.0f, 0.0f, 1.0f));
            else {
                const float f = world_->forest(p);
                const float dry = world_->dryness().sample(p.x, p.y);
                col = glm::mix(glm::vec3(0.55f, 0.66f, 0.32f), glm::vec3(0.72f, 0.66f, 0.4f), dry);
                col = glm::mix(col, glm::vec3(0.22f, 0.38f, 0.2f), f);
                if (world_->pathMask().sample(p.x, p.y) > 0.5f) col = {0.78f, 0.7f, 0.52f};
                col *= 0.85f + 0.004f * h;
            }
            // north (-Z) is up on the map
            ui_->rect({o.x + static_cast<float>(x) * cell, o.y + static_cast<float>(z) * cell}, glm::vec2(cell + 0.5f), glm::vec4(col, 1.0f));
        }
    }
    const auto toMap = [&](glm::vec2 p) { return o + (p / ws + 0.5f) * size; };
    for (const Landmark& l : world_->landmarks()) {
        const bool found = discovered_.count(l.name) != 0;
        const glm::vec2 m = toMap(l.center);
        ui_->rect(m - glm::vec2(4.0f), glm::vec2(8.0f), found ? kGold : glm::vec4(0.2f, 0.2f, 0.2f, 0.9f));
        ui_->text(m + glm::vec2(0.0f, 8.0f), found ? l.name : "?", 1.2f, found ? kWhite : kSoft, Align::Center);
    }
    const glm::vec2 hp = toMap(horse_.position());
    ui_->rect(hp - glm::vec2(5.0f), glm::vec2(10.0f), glm::vec4(1.0f, 0.3f, 0.25f, 1.0f));
    const glm::vec2 f = horse_.forward();
    for (int i = 1; i <= 4; ++i) ui_->rect(hp + f * static_cast<float>(i * 4) - glm::vec2(1.5f), glm::vec2(3.0f), glm::vec4(1, 0.3f, 0.25f, 1));
    ui_->text({scr.x * 0.5f, o.y - 30.0f}, "The Valley", 2.4f, kGold, Align::Center);
}

void Game::drawTitle() {
    const glm::vec2 scr = ui_->screenSize();
    const float a = std::clamp(menuTime_ * 0.8f, 0.0f, 1.0f);
    // lay the title and tagline out from their real heights so they never overlap, whatever
    // the screen's shape or UI scale
    const float titleScale = std::min(13.0f, scr.y * 0.2f / UiRenderer::lineHeight(1.0f));
    const float titleY = scr.y * 0.14f;
    const float taglineY = titleY + UiRenderer::lineHeight(titleScale) + 10.0f;
    const float bandBottom = taglineY + UiRenderer::lineHeight(2.2f) + 12.0f;
    ui_->rect({0.0f, titleY - 14.0f}, {scr.x, bandBottom - titleY + 14.0f}, glm::vec4(0.0f, 0.0f, 0.0f, 0.22f * a));
    ui_->text({scr.x * 0.5f, titleY}, "ASHWA", titleScale, glm::vec4(1.0f, 0.9f, 0.7f, a), Align::Center);
    ui_->text({scr.x * 0.5f, taglineY}, "be a horse. roam the valley. eat the grass.", 2.2f, glm::vec4(1, 1, 1, 0.85f * a), Align::Center);
    const float blink = 0.55f + 0.45f * std::sin(menuTime_ * 2.5f);
    ui_->text({scr.x * 0.5f, scr.y * 0.82f}, platform::kMobile ? "tap to begin" : "press Enter to begin", 2.0f,
              glm::vec4(1, 1, 1, blink * a), Align::Center);
}

void Game::drawBreedPicker() {
    const glm::vec2 scr = ui_->screenSize();
    const BreedInfo& b = horse_.breed();
    ui_->text({scr.x * 0.5f, 26.0f}, "Choose your horse", 2.4f, kSoft, Align::Center);
    ui_->rect({0.0f, scr.y * 0.7f}, {scr.x, scr.y * 0.3f}, glm::vec4(0.0f, 0.0f, 0.0f, 0.35f));
    ui_->text({scr.x * 0.5f, scr.y * 0.72f}, b.name, 4.5f, kGold, Align::Center);
    ui_->text({scr.x * 0.5f, scr.y * 0.72f + 46.0f}, b.origin, 1.7f, kSoft, Align::Center);
    ui_->text({scr.x * 0.5f, scr.y * 0.72f + 70.0f}, b.description, 1.7f, kWhite, Align::Center);
    const float bw = 150.0f;
    const float bx = scr.x * 0.5f - (bw * 3.0f + 40.0f) * 0.5f;
    const float by = scr.y * 0.72f + 100.0f;
    drawBar({bx, by}, {bw, 12.0f}, (b.speed - 0.7f) / 0.5f, glm::vec4(0.95f, 0.6f, 0.3f, 0.9f), "speed");
    drawBar({bx + bw + 20.0f, by}, {bw, 12.0f}, (b.stamina - 0.7f) / 0.65f, glm::vec4(0.35f, 0.6f, 0.95f, 0.9f), "stamina");
    drawBar({bx + 2.0f * (bw + 20.0f), by}, {bw, 12.0f}, (b.scale - 0.55f) / 0.65f, glm::vec4(0.6f, 0.8f, 0.4f, 0.9f), "size");
    ui_->text({scr.x * 0.06f, scr.y * 0.45f}, "<", 6.0f, kWhite, Align::Center);
    ui_->text({scr.x * 0.94f, scr.y * 0.45f}, ">", 6.0f, kWhite, Align::Center);
    ui_->text({scr.x * 0.5f, scr.y - 30.0f},
              std::format("{} / {}     {}", breedIndex_ + 1, kBreedCount,
                          platform::kMobile ? "tap the arrows, tap here to ride" : "Left/Right to browse, Enter to ride"),
              1.6f, kSoft, Align::Center);
}

void Game::drawPause() {
    const glm::vec2 scr = ui_->screenSize();
    ui_->rect({0.0f, 0.0f}, scr, glm::vec4(0.0f, 0.0f, 0.0f, 0.4f));
    ui_->text({scr.x * 0.5f, scr.y * 0.25f}, "Paused", 5.0f, kGold, Align::Center);
    ui_->text({scr.x * 0.5f, scr.y * 0.36f},
              std::format("{} landmarks found   {} treats   {:.0f} m travelled", discovered_.size(), treatsEaten_,
                          horse_.distanceTravelled()),
              1.8f, kSoft, Align::Center);
    ui_->text({scr.x * 0.5f, scr.y * 0.5f}, platform::kMobile ? "Resume" : "Resume (Esc)", 2.6f, kWhite, Align::Center);
    ui_->text({scr.x * 0.5f, scr.y * 0.62f}, platform::kMobile ? "Change horse" : "Change horse (M)", 2.6f, kWhite, Align::Center);
}

}  // namespace ashwa
