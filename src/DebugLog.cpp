#include "DebugLog.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <mutex>
#include <optional>
#include <queue>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#if defined(DEBUG_LOG_DISABLE_LOGGING) || defined(DISABLE_LOGGING)
#define DEBUG_LOG_INTERNAL_ALL_DISABLED 1
#endif

#if defined(DEBUG_LOG_DISABLE_CONSOLE_LOGGING) || defined(DISABLE_CONSOLE_LOGGING)
#define DEBUG_LOG_INTERNAL_CONSOLE_DISABLED 1
#endif

#if defined(DEBUG_LOG_DISABLE_FILE_LOGGING) || defined(DISABLE_FILE_LOGGING)
#define DEBUG_LOG_INTERNAL_FILE_DISABLED 1
#endif

#if defined(DEBUG_LOG_DISABLE_STACKTRACE) || defined(DISABLE_LOGGING_STACKTRACE)
#define DEBUG_LOG_INTERNAL_STACKTRACE_DISABLED 1
#endif

#ifdef __ANDROID__
#include <android/log.h>
#elif !defined(DEBUG_LOG_INTERNAL_ALL_DISABLED) && !defined(DEBUG_LOG_INTERNAL_CONSOLE_DISABLED)
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif
#endif

#if !defined(DEBUG_LOG_INTERNAL_ALL_DISABLED) && !defined(DEBUG_LOG_INTERNAL_STACKTRACE_DISABLED)
#include <boost/stacktrace.hpp>
#endif

#include <fmt/color.h>
#include <utf8.h>

namespace {

struct StreamState {
    std::ofstream         stream;
    std::filesystem::path currentPath;
    std::string           lastTimestamp;
    std::uint64_t         lastSequence = 0;
    size_t                currentSize  = 0;
    bool                  initialized  = false;
    bool                  initFailed   = false;
};

struct LoggerState {
    std::mutex      mutex;
    Debug::Settings settings{};
    StreamState     allLog;
    StreamState     errorLog;
};

LoggerState& GetState() {
    static LoggerState state;
    return state;
}

void CloseStream(StreamState& s) {
    if (s.stream.is_open()) {
        s.stream.flush();
        s.stream.close();
    }
    s.stream.clear();
    s.currentPath.clear();
    s.currentSize = 0;
    s.initialized = false;
}

#if !defined(DEBUG_LOG_INTERNAL_ALL_DISABLED)

std::string GetTimestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t nowTime = std::chrono::system_clock::to_time_t(now);
    std::tm localTime{};

#if defined(_WIN32)
    localtime_s(&localTime, &nowTime);
#else
    localtime_r(&nowTime, &localTime);
#endif

    char buf[32]{};
    const std::size_t len = std::strftime(buf, sizeof(buf), "%Y-%m-%d_%H-%M-%S", &localTime);
    return std::string(buf, len);
}

std::string_view SanitizeUtf8(std::string_view input, std::string& storage) {
    if (utf8::is_valid(input.begin(), input.end())) {
        return input;
    }
    storage.clear();
    storage.reserve(input.size());
    utf8::replace_invalid(input.begin(), input.end(), std::back_inserter(storage), U'\uFFFD');
    return storage;
}

#if !defined(DEBUG_LOG_INTERNAL_CONSOLE_DISABLED) && !defined(__ANDROID__)

bool SupportsAnsiColor(FILE* stream) {
#if defined(_WIN32)
    const int fd = _fileno(stream);
    if (fd < 0 || _isatty(fd) == 0) {
        return false;
    }
    const DWORD stdHandleId = (stream == stderr) ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE;
    HANDLE handle = GetStdHandle(stdHandleId);
    if (handle == INVALID_HANDLE_VALUE || handle == nullptr) {
        return false;
    }
    DWORD mode = 0;
    if (!GetConsoleMode(handle, &mode)) {
        return false;
    }
    if ((mode & ENABLE_VIRTUAL_TERMINAL_PROCESSING) == 0) {
        if (!SetConsoleMode(handle, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING)) {
            return false;
        }
    }
    return true;
#else
    const int fd = fileno(stream);
    return fd >= 0 && isatty(fd) != 0;
#endif
}

#endif // !DEBUG_LOG_INTERNAL_CONSOLE_DISABLED && !__ANDROID__

#endif // !DEBUG_LOG_INTERNAL_ALL_DISABLED

#if !defined(DEBUG_LOG_INTERNAL_FILE_DISABLED)

struct ParsedLogFile {
    std::chrono::system_clock::time_point timestamp;
    std::uint64_t                         sequence = 0;
};

bool ParseDigits(std::string_view sv, int& out) {
    if (sv.empty()) {
        return false;
    }
    int value = 0;
    for (char c : sv) {
        if (c < '0' || c > '9') {
            return false;
        }
        value = value * 10 + (c - '0');
    }
    out = value;
    return true;
}

bool ParseUint64(std::string_view sv, std::uint64_t& out) {
    if (sv.empty()) {
        return false;
    }
    std::uint64_t value = 0;
    for (char c : sv) {
        if (c < '0' || c > '9') {
            return false;
        }
        const auto digit = static_cast<std::uint64_t>(c - '0');
        if (value > (std::numeric_limits<std::uint64_t>::max() - digit) / 10) {
            return false;
        }
        value = value * 10 + digit;
    }
    out = value;
    return true;
}

std::optional<ParsedLogFile> ParseLogFilename(std::string_view stem) {
    // Expected: YYYY-MM-DD_HH-MM-SS or YYYY-MM-DD_HH-MM-SS_<seq>
    if (stem.size() < 19) {
        return std::nullopt;
    }
    if (stem[4] != '-' || stem[7] != '-' || stem[10] != '_' || stem[13] != '-' || stem[16] != '-') {
        return std::nullopt;
    }

    int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
    if (!ParseDigits(stem.substr(0, 4), year) ||
        !ParseDigits(stem.substr(5, 2), month) ||
        !ParseDigits(stem.substr(8, 2), day) ||
        !ParseDigits(stem.substr(11, 2), hour) ||
        !ParseDigits(stem.substr(14, 2), minute) ||
        !ParseDigits(stem.substr(17, 2), second)) {
        return std::nullopt;
    }

    if (month < 1 || month > 12 || day < 1 || day > 31 ||
        hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 60) {
        return std::nullopt;
    }

    std::uint64_t sequence = 0;
    if (stem.size() > 19) {
        if (stem[19] != '_' || !ParseUint64(stem.substr(20), sequence)) {
            return std::nullopt;
        }
    }

    std::tm tm{};
    tm.tm_year  = year - 1900;
    tm.tm_mon   = month - 1;
    tm.tm_mday  = day;
    tm.tm_hour  = hour;
    tm.tm_min   = minute;
    tm.tm_sec   = second;
    tm.tm_isdst = -1;

    const std::time_t tt = std::mktime(&tm);
    if (tt == static_cast<std::time_t>(-1)) {
        return std::nullopt;
    }

    return ParsedLogFile{std::chrono::system_clock::from_time_t(tt), sequence};
}

void ClearLogs(const std::filesystem::path& dir, const Debug::Settings& settings, const std::filesystem::path& activeFile) {
    if (settings.deleteLogsAfter == 0 && settings.maxLogFilesAmount == 0) {
        return;
    }

    std::error_code ec;
    if (!std::filesystem::exists(dir, ec) || ec) {
        return;
    }

    struct LogEntry {
        std::chrono::system_clock::time_point timestamp;
        std::uint64_t                         sequence;
        std::filesystem::path                 path;

        bool operator>(const LogEntry& other) const {
            return std::tie(timestamp, sequence, path) > std::tie(other.timestamp, other.sequence, other.path);
        }
    };

    std::priority_queue<LogEntry, std::vector<LogEntry>, std::greater<LogEntry>> retained;
    const auto now = std::chrono::system_clock::now();
    const std::filesystem::path activeFilename = activeFile.filename();

    std::filesystem::directory_iterator it(dir, ec);
    if (ec) {
        return;
    }

    for (const std::filesystem::directory_iterator end; it != end; it.increment(ec)) {
        if (ec) {
            break;
        }

        std::error_code entryEc;
        if (!it->is_regular_file(entryEc) || entryEc) {
            continue;
        }

        const std::filesystem::path& entryPath = it->path();
        if (entryPath.extension() != ".log") {
            continue;
        }

        if (!activeFilename.empty() && entryPath.filename() == activeFilename) {
            continue;
        }

        const auto parsed = ParseLogFilename(entryPath.stem().string());
        if (!parsed.has_value()) {
            continue;
        }

        if (settings.deleteLogsAfter > 0) {
            const auto diff = std::chrono::duration_cast<std::chrono::seconds>(now - parsed->timestamp);
            if (diff.count() > 0 && static_cast<size_t>(diff.count()) > settings.deleteLogsAfter) {
                std::error_code removeEc;
                std::filesystem::remove(entryPath, removeEc);
                continue;
            }
        }

        retained.push(LogEntry{parsed->timestamp, parsed->sequence, entryPath});
    }

    if (settings.maxLogFilesAmount > 0) {
        const size_t maxOtherFiles = activeFilename.empty()
            ? settings.maxLogFilesAmount
            : (settings.maxLogFilesAmount - 1);

        while (retained.size() > maxOtherFiles) {
            std::error_code removeEc;
            std::filesystem::remove(retained.top().path, removeEc);
            retained.pop();
        }
    }
}

#if !defined(DEBUG_LOG_INTERNAL_ALL_DISABLED)

std::filesystem::path MakeUniqueLogPath(const std::filesystem::path& dir, const std::string& timestamp, StreamState& s) {
    std::uint64_t seq = 0;
    if (timestamp == s.lastTimestamp) {
        seq = s.lastSequence + 1;
    }

    std::error_code ec;
    while (true) {
        std::string filename = (seq == 0)
            ? (timestamp + ".log")
            : (timestamp + "_" + std::to_string(seq) + ".log");
        std::filesystem::path candidate = dir / filename;
        ec.clear();
        if (!std::filesystem::exists(candidate, ec) || ec) {
            s.lastTimestamp = timestamp;
            s.lastSequence  = seq;
            return candidate;
        }
        ++seq;
    }
}

bool EnsureStreamOpen(StreamState& s, const std::filesystem::path& dir, const Debug::Settings& settings, const std::string& timestamp) {
    if (s.initialized) {
        return true;
    }
    if (s.initFailed) {
        return false;
    }

    CloseStream(s);

    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) {
#ifdef __ANDROID__
        __android_log_print(ANDROID_LOG_ERROR, settings.applicationName.c_str(),
                            "Failed to create log directory %s: %s", dir.string().c_str(), ec.message().c_str());
#endif
        s.initFailed = true;
        return false;
    }

    const std::filesystem::path logPath = MakeUniqueLogPath(dir, timestamp, s);
    s.stream.open(logPath, std::ios::out | std::ios::app | std::ios::binary);
    if (!s.stream.is_open()) {
#ifdef __ANDROID__
        __android_log_print(ANDROID_LOG_ERROR, settings.applicationName.c_str(),
                            "Failed to open log file: %s", logPath.string().c_str());
#endif
        s.stream.clear();
        s.initFailed = true;
        return false;
    }

    s.currentPath = logPath;
    ec.clear();
    const auto existingSize = std::filesystem::file_size(logPath, ec);
    s.currentSize = ec ? 0 : static_cast<size_t>(existingSize);
    s.initialized = true;

    ClearLogs(dir, settings, s.currentPath);
    return true;
}

void WriteToStream(StreamState& s,
                   const std::filesystem::path& dir,
                   const Debug::Settings& settings,
                   const std::string& timestamp,
                   std::string_view line,
                   bool shouldFlush) {
    if (!EnsureStreamOpen(s, dir, settings, timestamp)) {
        return;
    }

    s.stream.write(line.data(), static_cast<std::streamsize>(line.size()));
    s.stream.put('\n');
    if (shouldFlush) {
        s.stream.flush();
    }

    if (s.stream.good()) {
        s.currentSize += line.size() + 1;
    }

    if (settings.maxFileSize > 0 && s.currentSize >= settings.maxFileSize) {
        CloseStream(s);
    }
}

#endif // !DEBUG_LOG_INTERNAL_ALL_DISABLED

#endif // !DEBUG_LOG_INTERNAL_FILE_DISABLED

} // namespace

void Debug::LogI(std::string_view message, DebugLogType_ type) {
#if defined(DEBUG_LOG_INTERNAL_ALL_DISABLED)
    (void)message;
    (void)type;
#else
    const char* typeStr = "UNKNOWN";
    switch (type) {
        case DebugLogType_::DEFAULT_DEBUG_LOG: typeStr = "LOG"; break;
        case DebugLogType_::WARNING_DEBUG_LOG: typeStr = "WARNING"; break;
        case DebugLogType_::ERROR_DEBUG_LOG:   typeStr = "ERROR"; break;
    }

    const std::string timeStamp = GetTimestamp();

    std::string formatted;
#if !defined(DEBUG_LOG_INTERNAL_STACKTRACE_DISABLED)
    if (type != DebugLogType_::DEFAULT_DEBUG_LOG) {
        const boost::stacktrace::stacktrace trace(1, std::numeric_limits<std::size_t>::max());
        formatted = fmt::format("[{:<8}{}] {}\nStacktrace (\n{})",
                                typeStr, timeStamp, message, boost::stacktrace::to_string(trace));
    } else {
        formatted = fmt::format("[{:<8}{}] {}", typeStr, timeStamp, message);
    }
#else
    formatted = fmt::format("[{:<8}{}] {}", typeStr, timeStamp, message);
#endif

    std::string sanitizedStorage;
    const std::string_view output = SanitizeUtf8(formatted, sanitizedStorage);

    LoggerState& state = GetState();
    std::lock_guard<std::mutex> lock(state.mutex);

#if !defined(DEBUG_LOG_INTERNAL_CONSOLE_DISABLED)
#ifdef __ANDROID__
    android_LogPriority priority = ANDROID_LOG_DEBUG;
    switch (type) {
        case DebugLogType_::DEFAULT_DEBUG_LOG: priority = ANDROID_LOG_DEBUG; break;
        case DebugLogType_::WARNING_DEBUG_LOG: priority = ANDROID_LOG_WARN; break;
        case DebugLogType_::ERROR_DEBUG_LOG:   priority = ANDROID_LOG_ERROR; break;
    }
    __android_log_print(priority, state.settings.applicationName.c_str(),
                        "%.*s", static_cast<int>(output.size()), output.data());
#else
    FILE* outStream = (type == DebugLogType_::DEFAULT_DEBUG_LOG) ? stdout : stderr;
    const bool useColor = SupportsAnsiColor(outStream);

    switch (type) {
        case DebugLogType_::DEFAULT_DEBUG_LOG:
            fmt::print(outStream, "{}\n", output);
            break;
        case DebugLogType_::WARNING_DEBUG_LOG:
            if (useColor) {
                fmt::print(outStream, fg(fmt::color::yellow), "{}\n", output);
            } else {
                fmt::print(outStream, "{}\n", output);
            }
            break;
        case DebugLogType_::ERROR_DEBUG_LOG:
            if (useColor) {
                fmt::print(outStream, fg(fmt::color::red), "{}\n", output);
            } else {
                fmt::print(outStream, "{}\n", output);
            }
            break;
    }
#endif // __ANDROID__
#endif // !DEBUG_LOG_INTERNAL_CONSOLE_DISABLED

#if !defined(DEBUG_LOG_INTERNAL_FILE_DISABLED)
    const bool shouldFlush = state.settings.autoFlush || (type == DebugLogType_::ERROR_DEBUG_LOG);
    const std::filesystem::path allLogsRoot = state.settings.rootPath / "logs" / "all";
    WriteToStream(state.allLog, allLogsRoot, state.settings, timeStamp, output, shouldFlush);

    if (type == DebugLogType_::WARNING_DEBUG_LOG || type == DebugLogType_::ERROR_DEBUG_LOG) {
        const std::filesystem::path errorLogsRoot = state.settings.rootPath / "logs" / "errors";
        WriteToStream(state.errorLog, errorLogsRoot, state.settings, timeStamp, output, shouldFlush);
    }
#endif // !DEBUG_LOG_INTERNAL_FILE_DISABLED
#endif // DEBUG_LOG_INTERNAL_ALL_DISABLED
}

void Debug::SetSettings(const Settings& settings) {
    LoggerState& state = GetState();
    std::lock_guard<std::mutex> lock(state.mutex);

    CloseStream(state.allLog);
    CloseStream(state.errorLog);
    state.allLog.initFailed = false;
    state.allLog.lastTimestamp.clear();
    state.allLog.lastSequence = 0;
    state.errorLog.initFailed = false;
    state.errorLog.lastTimestamp.clear();
    state.errorLog.lastSequence = 0;

    state.settings = settings;

#if !defined(DEBUG_LOG_INTERNAL_FILE_DISABLED)
    ClearLogs(state.settings.rootPath / "logs" / "all", state.settings, {});
    ClearLogs(state.settings.rootPath / "logs" / "errors", state.settings, {});
#endif
}

Debug::Settings Debug::GetSettings() {
    LoggerState& state = GetState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.settings;
}

void Debug::Flush() {
    LoggerState& state = GetState();
    std::lock_guard<std::mutex> lock(state.mutex);

    if (state.allLog.stream.is_open()) {
        state.allLog.stream.flush();
    }
    if (state.errorLog.stream.is_open()) {
        state.errorLog.stream.flush();
    }
#if !defined(DEBUG_LOG_INTERNAL_ALL_DISABLED) && !defined(DEBUG_LOG_INTERNAL_CONSOLE_DISABLED) && !defined(__ANDROID__)
    std::fflush(stdout);
    std::fflush(stderr);
#endif
}

void Debug::Shutdown() {
    LoggerState& state = GetState();
    std::lock_guard<std::mutex> lock(state.mutex);

    CloseStream(state.allLog);
    CloseStream(state.errorLog);
    state.allLog.initFailed   = false;
    state.errorLog.initFailed = false;
}
