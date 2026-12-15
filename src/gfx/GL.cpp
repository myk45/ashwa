#include "gfx/GL.h"

#if !defined(AW_GLES)

#include "core/Log.h"

#define AW_GL_DEFINE(type, name) type aw_##name = nullptr;
AW_GL_FUNCTIONS(AW_GL_DEFINE)
#undef AW_GL_DEFINE

namespace ashwa::gl {

bool load(ProcLoader loader) {
    bool ok = true;
#define AW_GL_LOAD(type, name)                                     \
    aw_##name = reinterpret_cast<type>(loader(#name));             \
    if (!aw_##name) {                                              \
        log::error("missing OpenGL function {}", #name);           \
        ok = false;                                                \
    }
    AW_GL_FUNCTIONS(AW_GL_LOAD)
#undef AW_GL_LOAD
    return ok;
}

}  // namespace ashwa::gl

#endif  // !AW_GLES
