#include "Log.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <deque>
#include <iomanip>
#include <mutex>

#ifdef PCM_USE_SPDLOG
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>
#ifdef _WIN32
#include <spdlog/sinks/msvc_sink.h>
#endif
#endif

namespace pcm::log {
namespace {

std::atomic<int> g_level{static_cast<int>(Level::Info)};
std::mutex g_mutex;
std::deque<std::string> g_recent;
std::string g_filePath;
constexpr size_t kRecentCapacity = 1000;

#ifdef PCM_USE_SPDLOG
std::shared_ptr<spdlog::logger> g_logger;

spdlog::level::level_enum toSpd(Level l) {
    switch (l) {
        case Level::Trace: return spdlog::level::trace;
        case Level::Debug: return spdlog::level::debug;
        case Level::Info: return spdlog::level::info;
        case Level::Warn: return spdlog::level::warn;
        case Level::Error: return spdlog::level::err;
        case Level::Critical: return spdlog::level::critical;
        default: return spdlog::level::off;
    }
}
#else
FILE* g_file = nullptr;
#endif

const char* levelTag(Level l) {
    switch (l) {
        case Level::Trace: return "TRACE";
        case Level::Debug: return "DEBUG";
        case Level::Info: return "INFO ";
        case Level::Warn: return "WARN ";
        case Level::Error: return "ERROR";
        case Level::Critical: return "CRIT ";
        default: return "     ";
    }
}

std::string timestamp() {
    using namespace std::chrono;
    const auto now = system_clock::now();
    const auto t = system_clock::to_time_t(now);
    const auto ms = duration_cast<milliseconds>(now.time_since_epoch()).count() % 1000;
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    std::ostringstream os;
    os << std::put_time(&tm, "%H:%M:%S") << '.' << std::setw(3) << std::setfill('0') << ms;
    return os.str();
}

}  // namespace

void init(const std::string& logDir, bool verbose) {
    setLevel(verbose ? Level::Debug : Level::Info);
    std::lock_guard<std::mutex> lock(g_mutex);
#ifdef PCM_USE_SPDLOG
    if (g_logger) return;
    std::vector<spdlog::sink_ptr> sinks;
    sinks.push_back(std::make_shared<spdlog::sinks::stdout_color_sink_mt>());
#ifdef _WIN32
    sinks.push_back(std::make_shared<spdlog::sinks::msvc_sink_mt>());
#endif
    if (!logDir.empty()) {
        g_filePath = logDir + "/easymirror.log";
        try {
            // 5 MB x 5 files keeps a long streaming session debuggable without filling the disk.
            sinks.push_back(std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
                g_filePath, 5 * 1024 * 1024, 5, true));
        } catch (const std::exception& e) {
            std::fprintf(stderr, "log file sink failed: %s\n", e.what());
            g_filePath.clear();
        }
    }
    g_logger = std::make_shared<spdlog::logger>("pcm", sinks.begin(), sinks.end());
    g_logger->set_pattern("%Y-%m-%d %H:%M:%S.%e [%t] %^%l%$ %v");
    g_logger->set_level(spdlog::level::trace);
    g_logger->flush_on(spdlog::level::warn);
    spdlog::flush_every(std::chrono::seconds(2));
    spdlog::set_default_logger(g_logger);
#else
    if (!logDir.empty() && !g_file) {
        g_filePath = logDir + "/easymirror.log";
        g_file = std::fopen(g_filePath.c_str(), "a");
        if (!g_file) g_filePath.clear();
    }
#endif
}

void shutdown() {
    std::lock_guard<std::mutex> lock(g_mutex);
#ifdef PCM_USE_SPDLOG
    if (g_logger) g_logger->flush();
    spdlog::shutdown();
    g_logger.reset();
#else
    if (g_file) {
        std::fclose(g_file);
        g_file = nullptr;
    }
#endif
}

void setLevel(Level lvl) { g_level.store(static_cast<int>(lvl)); }
Level level() { return static_cast<Level>(g_level.load()); }

void write(Level lvl, const char* module, const std::string& msg) {
    std::string line = timestamp() + " " + levelTag(lvl) + " [" + module + "] " + msg;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_recent.push_back(line);
    while (g_recent.size() > kRecentCapacity) g_recent.pop_front();
#ifdef PCM_USE_SPDLOG
    if (g_logger) {
        g_logger->log(toSpd(lvl), "[{}] {}", module, msg);
        return;
    }
#else
    if (g_file) {
        std::fprintf(g_file, "%s\n", line.c_str());
        if (lvl >= Level::Warn) std::fflush(g_file);
    }
#endif
    std::fprintf(stderr, "%s\n", line.c_str());
}

std::vector<std::string> recentLines(size_t maxLines) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const size_t n = std::min(maxLines, g_recent.size());
    return std::vector<std::string>(g_recent.end() - static_cast<std::ptrdiff_t>(n), g_recent.end());
}

std::string logFilePath() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_filePath;
}

}  // namespace pcm::log
