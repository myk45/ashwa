#pragma once

#include <cstdio>
#include <format>
#include <string_view>

#if defined(__ANDROID__)
#include <android/log.h>
#endif

namespace ashwa::log {

enum class Level { Info, Warn, Error };

inline void write(Level level, std::string_view message) {
#if defined(__ANDROID__)
    static constexpr int kPriorities[] = {ANDROID_LOG_INFO, ANDROID_LOG_WARN, ANDROID_LOG_ERROR};
    __android_log_print(kPriorities[static_cast<int>(level)], "Ashwa", "%.*s",
                        static_cast<int>(message.size()), message.data());
    return;
#endif
    static constexpr const char* kTags[] = {"info", "warn", "error"};
    std::FILE* out = level == Level::Info ? stdout : stderr;
    std::fprintf(out, "[%s] %.*s\n", kTags[static_cast<int>(level)], static_cast<int>(message.size()),
                 message.data());
    std::fflush(out);
}

template <typename... Args>
void info(std::format_string<Args...> fmt, Args&&... args) {
    write(Level::Info, std::format(fmt, std::forward<Args>(args)...));
}

template <typename... Args>
void warn(std::format_string<Args...> fmt, Args&&... args) {
    write(Level::Warn, std::format(fmt, std::forward<Args>(args)...));
}

template <typename... Args>
void error(std::format_string<Args...> fmt, Args&&... args) {
    write(Level::Error, std::format(fmt, std::forward<Args>(args)...));
}

}  // namespace ashwa::log
