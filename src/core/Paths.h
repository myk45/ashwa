#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ashwa {

/// Asset access that works both on disk (desktop) and inside the APK (Android):
/// every read goes through SDL_RWops with a path relative to the asset root.
class Assets {
public:
    /// Desktop: finds the asset directory ($AW_ASSET_DIR, next to the executable, then the
    /// source tree). Android: assets are packaged in the APK and need no root.
    static void init();
    static std::string resolve(const std::string& relative);
    static std::vector<std::uint8_t> readBytes(const std::string& relative);
    static std::string readText(const std::string& relative);

private:
    static std::string root_;
};

}  // namespace ashwa
