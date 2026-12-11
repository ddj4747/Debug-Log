#ifndef DEBUG_LOG_H
#define DEBUG_LOG_H

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <fmt/core.h>

class Debug {
public:
    struct Settings {
        std::filesystem::path rootPath{};
        std::string           applicationName{"DebugLog"};
        size_t                maxFileSize{2 * 1024 * 1024};       // Bytes; 0 disables size-based rotation
        size_t                maxLogFilesAmount{10};              // 0 disables count-based pruning
        size_t                deleteLogsAfter{60 * 60 * 24 * 7};  // Seconds; 0 disables age-based pruning
        bool                  autoFlush{false};                   // Flush file streams on every log entry
    };

#if defined(DEBUG_LOG_DISABLE_LOGGING) || defined(DISABLE_LOGGING)
    static void Log(const char*) {}
    static void Log(std::string_view) {}
    template <typename T, std::enable_if_t<!std::is_convertible_v<T, std::string_view> && !std::is_null_pointer_v<std::decay_t<T>>, int> = 0>
    static void Log(const T&) {}
    template <typename S, typename Arg, typename... Args>
    static void Log(const S&, Arg&&, Args&&...) {}

    static void LogWarning(const char*) {}
    static void LogWarning(std::string_view) {}
    template <typename T, std::enable_if_t<!std::is_convertible_v<T, std::string_view> && !std::is_null_pointer_v<std::decay_t<T>>, int> = 0>
    static void LogWarning(const T&) {}
    template <typename S, typename Arg, typename... Args>
    static void LogWarning(const S&, Arg&&, Args&&...) {}

    static void LogError(const char*) {}
    static void LogError(std::string_view) {}
    template <typename T, std::enable_if_t<!std::is_convertible_v<T, std::string_view> && !std::is_null_pointer_v<std::decay_t<T>>, int> = 0>
    static void LogError(const T&) {}
    template <typename S, typename Arg, typename... Args>
    static void LogError(const S&, Arg&&, Args&&...) {}
#else
    static void Log(const char* value) {
        LogI(value ? std::string_view(value) : std::string_view("(null)"), DebugLogType_::DEFAULT_DEBUG_LOG);
    }
    static void LogWarning(const char* value) {
        LogI(value ? std::string_view(value) : std::string_view("(null)"), DebugLogType_::WARNING_DEBUG_LOG);
    }
    static void LogError(const char* value) {
        LogI(value ? std::string_view(value) : std::string_view("(null)"), DebugLogType_::ERROR_DEBUG_LOG);
    }

    static void Log(std::string_view value) {
        LogI(value, DebugLogType_::DEFAULT_DEBUG_LOG);
    }
    static void LogWarning(std::string_view value) {
        LogI(value, DebugLogType_::WARNING_DEBUG_LOG);
    }
    static void LogError(std::string_view value) {
        LogI(value, DebugLogType_::ERROR_DEBUG_LOG);
    }

    template <typename T, std::enable_if_t<!std::is_convertible_v<T, std::string_view> && !std::is_null_pointer_v<std::decay_t<T>>, int> = 0>
    static void Log(const T& value) {
        LogI(fmt::format("{}", value), DebugLogType_::DEFAULT_DEBUG_LOG);
    }

    template <typename T, std::enable_if_t<!std::is_convertible_v<T, std::string_view> && !std::is_null_pointer_v<std::decay_t<T>>, int> = 0>
    static void LogWarning(const T& value) {
        LogI(fmt::format("{}", value), DebugLogType_::WARNING_DEBUG_LOG);
    }

    template <typename T, std::enable_if_t<!std::is_convertible_v<T, std::string_view> && !std::is_null_pointer_v<std::decay_t<T>>, int> = 0>
    static void LogError(const T& value) {
        LogI(fmt::format("{}", value), DebugLogType_::ERROR_DEBUG_LOG);
    }

#if (__cplusplus >= 202002L) || (defined(_MSVC_LANG) && _MSVC_LANG >= 202002L)
    template <typename Arg, typename... Args>
    static void Log(fmt::format_string<Arg, Args...> fmt, Arg&& arg, Args&&... args) {
        LogI(fmt::vformat(fmt, fmt::make_format_args(arg, args...)), DebugLogType_::DEFAULT_DEBUG_LOG);
    }

    template <typename Arg, typename... Args>
    static void LogWarning(fmt::format_string<Arg, Args...> fmt, Arg&& arg, Args&&... args) {
        LogI(fmt::vformat(fmt, fmt::make_format_args(arg, args...)), DebugLogType_::WARNING_DEBUG_LOG);
    }

    template <typename Arg, typename... Args>
    static void LogError(fmt::format_string<Arg, Args...> fmt, Arg&& arg, Args&&... args) {
        LogI(fmt::vformat(fmt, fmt::make_format_args(arg, args...)), DebugLogType_::ERROR_DEBUG_LOG);
    }
#else
    template <typename S, typename Arg, typename... Args>
    static void Log(const S& format_str, Arg&& arg, Args&&... args) {
        LogI(fmt::format(format_str, std::forward<Arg>(arg), std::forward<Args>(args)...), DebugLogType_::DEFAULT_DEBUG_LOG);
    }

    template <typename S, typename Arg, typename... Args>
    static void LogWarning(const S& format_str, Arg&& arg, Args&&... args) {
        LogI(fmt::format(format_str, std::forward<Arg>(arg), std::forward<Args>(args)...), DebugLogType_::WARNING_DEBUG_LOG);
    }

    template <typename S, typename Arg, typename... Args>
    static void LogError(const S& format_str, Arg&& arg, Args&&... args) {
        LogI(fmt::format(format_str, std::forward<Arg>(arg), std::forward<Args>(args)...), DebugLogType_::ERROR_DEBUG_LOG);
    }
#endif
#endif // DEBUG_LOG_DISABLE_LOGGING

    static void SetSettings(const Settings& settings);
    static Settings GetSettings();
    static void Flush();
    static void Shutdown();

private:
    enum class DebugLogType_ {
        DEFAULT_DEBUG_LOG,
        WARNING_DEBUG_LOG,
        ERROR_DEBUG_LOG
    };

    static void LogI(std::string_view message, DebugLogType_ type);
};

#endif // DEBUG_LOG_H
