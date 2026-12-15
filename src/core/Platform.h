#pragma once

// Compile-time platform switches.
#if defined(__ANDROID__)
#define AW_PLATFORM_ANDROID 1
#define AW_GLES 1
#else
#define AW_PLATFORM_DESKTOP 1
#endif

namespace ashwa::platform {

#if defined(AW_PLATFORM_ANDROID)
inline constexpr bool kMobile = true;
#else
inline constexpr bool kMobile = false;
#endif

}  // namespace ashwa::platform
