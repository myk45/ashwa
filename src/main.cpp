// Ashwa — be a horse, roam an open valley and graze.

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <stdexcept>
#include <string>
#include <string_view>

#include <SDL.h>

#include "core/Log.h"
#include "core/Paths.h"
#include "game/Game.h"

namespace {

void printUsage() {
    std::puts(
        "Usage: ashwa [options]\n"
        "  --width N --height N     window size (default 1600x900)\n"
        "  --fullscreen             start fullscreen\n"
        "  --no-vsync               uncap the frame rate\n"
        "  --mute                   no audio\n"
        "  --breed ID               play this breed and skip the menus\n"
        "                           (marwari arabian thoroughbred mustang friesian clydesdale\n"
        "                            appaloosa palomino pinto shetland)\n"
        "  --skip-title             start playing immediately\n"
        "  --fresh                  ignore the save file\n"
        "  --hour H                 time of day (0-24)\n"
        "  --freeze-time            stop the clock\n"
        "  --clouds C               cloud cover 0..1\n"
        "  --at X,Z                 start position (metres)\n"
        "  --heading RAD            start heading\n"
        "  --quality high|low|phone graphics preset\n"
        "  --fast                   no ray-marched AO / volumetrics / SSR\n"
        "  --autopilot              let the horse wander by itself\n"
        "  --seed N                 world seed\n"
        "  --benchmark SECONDS      autopilot, uncapped, report FPS\n"
        "  --screenshot FILE        save a PNG after --screenshot-delay seconds and exit\n"
        "  --screenshot-delay S     (default 4)\n"
        "  --view NAME              follow|side|front|closeup|aerial|low|orbit\n"
        "  --gait G                 animate gait G in place (0 stand .. 4 gallop)\n"
        "  --lineup all|a,b,c       show breeds side by side\n"
        "  --no-npcs --no-hud       for screenshots\n"
        "  --input-script SCRIPT    press real keys on a schedule, e.g. w:0.5:4,shift:1:4,d:2:3\n"
        "                           (key:start:end in seconds; w a s d shift ctrl space e q z)\n"
        "  --time-scale S           simulation speed multiplier\n"
        "  --ui-scale S             UI scale (default: automatic)\n");
}

ashwa::GameOptions parseArgs(int argc, char** argv) {
    ashwa::GameOptions o;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        const auto next = [&]() -> const char* {
            if (i + 1 >= argc) {
                ashwa::log::error("missing value for {}", arg);
                std::exit(2);
            }
            return argv[++i];
        };
        const auto number = [&]() { return static_cast<float>(std::atof(next())); };
        if (arg == "--width") o.window.width = std::atoi(next());
        else if (arg == "--height") o.window.height = std::atoi(next());
        else if (arg == "--fullscreen") o.window.fullscreen = true;
        else if (arg == "--no-vsync") o.window.vsync = false;
        else if (arg == "--mute") o.mute = true;
        else if (arg == "--breed") o.breed = next();
        else if (arg == "--skip-title") o.skipTitle = true;
        else if (arg == "--fresh") o.fresh = true;
        else if (arg == "--hour") o.hour = number();
        else if (arg == "--freeze-time") o.freezeTime = true;
        else if (arg == "--clouds") o.clouds = std::clamp(number(), 0.0f, 1.0f);
        else if (arg == "--at") {
            const std::string v = next();
            const auto comma = v.find(',');
            o.at = glm::vec2(std::stof(v.substr(0, comma)), comma == std::string::npos ? 0.0f : std::stof(v.substr(comma + 1)));
        }
        else if (arg == "--heading") o.heading = number();
        else if (arg == "--quality") {
            const std::string_view q = next();
            o.quality = q == "low" ? ashwa::Quality::Low : q == "phone" ? ashwa::Quality::Phone : ashwa::Quality::High;
        }
        else if (arg == "--fast") o.quality = ashwa::Quality::Low;
        else if (arg == "--autopilot") o.autopilot = true;
        else if (arg == "--seed") o.seed = std::strtoull(next(), nullptr, 10);
        else if (arg == "--benchmark") { o.benchmarkSeconds = number(); o.window.vsync = false; }
        else if (arg == "--screenshot") o.screenshotPath = next();
        else if (arg == "--screenshot-delay") o.screenshotDelay = number();
        else if (arg == "--view") {
            const std::string_view v = next();
            using ashwa::ViewPreset;
            o.view = v == "side" ? ViewPreset::Side : v == "front" ? ViewPreset::Front : v == "closeup" ? ViewPreset::Closeup
                   : v == "aerial" ? ViewPreset::Aerial : v == "low" ? ViewPreset::Low : v == "orbit" ? ViewPreset::Orbit
                                                                                                         : ViewPreset::Follow;
        }
        else if (arg == "--gait") o.gait = number();
        else if (arg == "--lineup") o.lineup = next();
        else if (arg == "--no-npcs") o.noNpcs = true;
        else if (arg == "--input-script") o.inputScript = next();
        else if (arg == "--no-hud") o.noHud = true;
        else if (arg == "--time-scale") o.timeScale = std::max(0.1f, number());
        else if (arg == "--ui-scale") o.uiScale = number();
        else if (arg == "--help" || arg == "-h") { printUsage(); std::exit(0); }
        else { ashwa::log::warn("unknown option {}", arg); }
    }
    if (!o.screenshotPath.empty() || o.benchmarkSeconds > 0.0f) o.fresh = true;
    return o;
}

}  // namespace

int main(int argc, char** argv) {
    bool interactive = true;
    try {
        const ashwa::GameOptions options = parseArgs(argc, argv);
        interactive = options.screenshotPath.empty() && options.benchmarkSeconds <= 0.0f;
        if (SDL_Init(0) != 0) throw std::runtime_error(SDL_GetError());
        ashwa::Assets::init();
        int code = 0;
        {
            ashwa::Game game(options);
            code = game.run();
        }
        SDL_Quit();
        return code;
    } catch (const std::exception& e) {
        ashwa::log::error("fatal: {}", e.what());
        if (interactive) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Ashwa", e.what(), nullptr);
        return 1;
    }
}
