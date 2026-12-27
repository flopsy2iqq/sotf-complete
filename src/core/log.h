#pragma once
// Thread-safe file log. Every line is flushed at once so that a crash keeps
// everything written before it.
#include <string>

namespace sc {

enum class LogLevel : int { Error = 0, Warn = 1, Info = 2, Debug = 3 };

// Creates the parent directories, truncates the file and writes nothing else.
// Calling it again reopens the log at the new path.
bool LogOpen(const std::wstring& path, LogLevel level);
// Before LogOpen: the log of the last start becomes "name.1.log", that one
// "name.2.log" and so on, count of them. So a crash is still on record after
// the game was started again.
void LogKeep(const std::wstring& path, int count);
void LogClose();
void LogSetLevel(LogLevel level);
LogLevel LogGetLevel();

// Line format: "HH:MM:SS.mmm [tid] LEVEL message\n". No-op while the log is
// closed or when level is above the configured level.
void LogWrite(LogLevel level, const char* fmt, ...);

}  // namespace sc

#define LOGE(...) ::sc::LogWrite(::sc::LogLevel::Error, __VA_ARGS__)
#define LOGW(...) ::sc::LogWrite(::sc::LogLevel::Warn, __VA_ARGS__)
#define LOGI(...) ::sc::LogWrite(::sc::LogLevel::Info, __VA_ARGS__)
#define LOGD(...) ::sc::LogWrite(::sc::LogLevel::Debug, __VA_ARGS__)

#include <atomic>

// At most n lines from this place in the whole session, for things that would
// otherwise repeat every frame.
#define LOG_LIMITED(level, n, ...)                                       \
    do {                                                                  \
        static std::atomic<int> sc_log_left_{(n)};                       \
        if (sc_log_left_.fetch_sub(1) > 0)                               \
            ::sc::LogWrite(::sc::LogLevel::level, __VA_ARGS__);          \
    } while (0)
