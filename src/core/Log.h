// easyMirror — logging facade.
// Uses spdlog when PCM_USE_SPDLOG is defined (Windows app build), otherwise a
// small built-in sink (unit tests, tools). The formatter understands "{}"
// placeholders only, so the same call sites work in both configurations.
#pragma once

#include <cstdint>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pcm::log {

enum class Level : int { Trace = 0, Debug, Info, Warn, Error, Critical, Off };

// Initialise sinks. logDir may be empty (console only). Safe to call once.
void init(const std::string& logDir, bool verbose);
void shutdown();
void setLevel(Level lvl);
Level level();
void write(Level lvl, const char* module, const std::string& msg);

// Last N formatted lines kept in memory for the in-app log viewer and the
// "copy diagnostics" button.
std::vector<std::string> recentLines(size_t maxLines = 300);
std::string logFilePath();

namespace detail {
inline void formatInto(std::ostringstream& os, std::string_view fmt) { os << fmt; }

template <typename T>
inline void put(std::ostringstream& os, const T& v) { os << v; }
inline void put(std::ostringstream& os, uint8_t v) { os << static_cast<unsigned>(v); }
inline void put(std::ostringstream& os, int8_t v) { os << static_cast<int>(v); }
inline void put(std::ostringstream& os, bool v) { os << (v ? "true" : "false"); }

template <typename T, typename... Rest>
void formatInto(std::ostringstream& os, std::string_view fmt, const T& v, const Rest&... rest) {
    const auto pos = fmt.find("{}");
    if (pos == std::string_view::npos) {
        os << fmt;
        return;
    }
    os << fmt.substr(0, pos);
    put(os, v);
    formatInto(os, fmt.substr(pos + 2), rest...);
}
}  // namespace detail

template <typename... Args>
std::string format(std::string_view fmt, const Args&... args) {
    std::ostringstream os;
    detail::formatInto(os, fmt, args...);
    return os.str();
}

}  // namespace pcm::log

#define PCM_LOG_AT(lvl, module, ...)                                              \
    do {                                                                          \
        if (static_cast<int>(lvl) >= static_cast<int>(::pcm::log::level()))      \
            ::pcm::log::write(lvl, module, ::pcm::log::format(__VA_ARGS__));      \
    } while (0)

#define PCM_TRACE(module, ...) PCM_LOG_AT(::pcm::log::Level::Trace, module, __VA_ARGS__)
#define PCM_DEBUG(module, ...) PCM_LOG_AT(::pcm::log::Level::Debug, module, __VA_ARGS__)
#define PCM_INFO(module, ...) PCM_LOG_AT(::pcm::log::Level::Info, module, __VA_ARGS__)
#define PCM_WARN(module, ...) PCM_LOG_AT(::pcm::log::Level::Warn, module, __VA_ARGS__)
#define PCM_ERROR(module, ...) PCM_LOG_AT(::pcm::log::Level::Error, module, __VA_ARGS__)
#define PCM_CRITICAL(module, ...) PCM_LOG_AT(::pcm::log::Level::Critical, module, __VA_ARGS__)
