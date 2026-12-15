#include "core/Paths.h"

#include <cstdlib>
#include <filesystem>
#include <stdexcept>

#include <SDL.h>

#include "core/Log.h"
#include "core/Platform.h"

namespace ashwa {

std::string Assets::root_;

void Assets::init() {
#if defined(AW_PLATFORM_ANDROID)
    root_.clear();  // SDL_RWFromFile reads relative paths from the APK's assets/
#else
    namespace fs = std::filesystem;
    std::vector<fs::path> candidates;
    if (const char* env = std::getenv("AW_ASSET_DIR")) candidates.emplace_back(env);
    if (char* base = SDL_GetBasePath()) {
        candidates.emplace_back(fs::path(base) / "assets");
        SDL_free(base);
    }
    candidates.emplace_back(AW_SOURCE_ASSET_DIR);
    for (const auto& c : candidates) {
        std::error_code ec;
        if (fs::is_directory(c / "models", ec) && fs::is_directory(c / "shaders", ec)) {
            root_ = c.string() + "/";
            log::info("assets: {}", c.string());
            return;
        }
    }
    throw std::runtime_error("could not locate the assets directory (set AW_ASSET_DIR)");
#endif
}

std::string Assets::resolve(const std::string& relative) { return root_ + relative; }

std::vector<std::uint8_t> Assets::readBytes(const std::string& relative) {
    const std::string path = resolve(relative);
    SDL_RWops* rw = SDL_RWFromFile(path.c_str(), "rb");
    if (!rw) throw std::runtime_error("cannot open asset " + path + ": " + SDL_GetError());
    const Sint64 size = SDL_RWsize(rw);
    std::vector<std::uint8_t> data(size > 0 ? static_cast<std::size_t>(size) : 0);
    const std::size_t read = data.empty() ? 0 : SDL_RWread(rw, data.data(), 1, data.size());
    SDL_RWclose(rw);
    if (read != data.size()) throw std::runtime_error("short read on asset " + path);
    return data;
}

std::string Assets::readText(const std::string& relative) {
    const auto bytes = readBytes(relative);
    return std::string(bytes.begin(), bytes.end());
}

}  // namespace ashwa
