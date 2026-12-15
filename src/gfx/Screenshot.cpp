#include "gfx/Screenshot.h"

#include <vector>

#include <stb/stb_image_write.h>

#include "core/Log.h"
#include "gfx/GL.h"

namespace ashwa {

bool saveScreenshot(const std::filesystem::path& path, glm::ivec2 size) {
    std::vector<unsigned char> pixels(static_cast<std::size_t>(size.x) * static_cast<std::size_t>(size.y) * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, size.x, size.y, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    stbi_flip_vertically_on_write(1);
    const bool ok = stbi_write_png(path.string().c_str(), size.x, size.y, 3, pixels.data(), size.x * 3) != 0;
    if (ok) {
        log::info("screenshot saved: {}", path.string());
    } else {
        log::error("failed to write screenshot {}", path.string());
    }
    return ok;
}

}  // namespace ashwa
