# Debug-Log Documentation

Debug-Log is a lightweight C++17/C++20 logging utility with `{fmt}` brace-style formatting, automatic file logging with rotation and retention, Android Logcat support, and optional stack traces via Boost.Stacktrace.

---

## Getting Started

Include the header and link against `Debug-Log::Debug-Log` (or `Debug-Log`):

```cpp
#include <DebugLog.h>
```

---

## Directory Structure

Logs are saved under `<rootPath>/logs/`:

```text
logs/
├── all/     # All log messages
└── errors/  # Warning and error messages (created lazily on first warning/error)
```

Each log file is named using the local timestamp `YYYY-MM-DD_HH-MM-SS.log`. If rotation occurs multiple times within the same second, a monotonic suffix is appended (e.g., `2025-06-24_12-34-56_1.log`, `2025-06-24_12-34-56_2.log`).

---

## Logging Functions

Debug-Log uses `{fmt}` brace-style (`{}`) formatting when format arguments are provided. Single-argument string calls are logged verbatim without format-string parsing, so literal `{` and `}` characters are safe.

### `Debug::Log()`

Logs a standard informational message to `stdout` and `logs/all/<timestamp>.log`.

```cpp
#include <DebugLog.h>
#include <string>

int main() {
    const char* message1 = "Message1";
    std::string message2 = "Message2";
    int value = 42;

    Debug::Log("This is a standard log message.");
    Debug::Log("This is message1: {}", message1);
    Debug::Log("This is message2: {}, and a number: {}", message2, value);
    Debug::Log(value);

    return 0;
}
```

Output:
```text
[LOG     2025-06-24_12-34-56] This is a standard log message.
[LOG     2025-06-24_12-34-56] This is message1: Message1
[LOG     2025-06-24_12-34-56] This is message2: Message2, and a number: 42
[LOG     2025-06-24_12-34-56] 42
```

---

### `Debug::LogWarning()`

Logs a warning to `stderr` (colored yellow when attached to a TTY), `logs/all/<timestamp>.log`, and `logs/errors/<timestamp>.log`. Includes a stack trace when Boost.Stacktrace is enabled.

```cpp
#include <DebugLog.h>

void someFunction() {
    Debug::LogWarning("Something unexpected happened here.");
}

int main() {
    someFunction();
    return 0;
}
```

---

### `Debug::LogError()`

Logs an error to `stderr` (colored red when attached to a TTY), `logs/all/<timestamp>.log`, and `logs/errors/<timestamp>.log`. Automatically flushes file streams and includes a stack trace when Boost.Stacktrace is enabled.

```cpp
#include <DebugLog.h>

void criticalOperation() {
    Debug::LogError("A critical error occurred!");
}

int main() {
    criticalOperation();
    return 0;
}
```

---

## Logger Configuration & Lifecycle

```cpp
Debug::SetSettings(const Debug::Settings& settings);
Debug::Settings current = Debug::GetSettings();
Debug::Flush();
Debug::Shutdown();
```

### `Debug::Settings` Fields

All fields have default member initializers so you only need to override the options you want to customize:

| Option | Default | Description |
|---|---|---|
| `rootPath` | `""` (current working directory) | Root directory under which `logs/all` and `logs/errors` are created. |
| `applicationName` | `"DebugLog"` | Log tag used for Android Logcat (`__android_log_print`). |
| `maxFileSize` | `2 * 1024 * 1024` (2 MiB) | Maximum size (in bytes) of a single `.log` file before rotating. Set to `0` to disable size-based rotation. |
| `maxLogFilesAmount` | `10` | Maximum number of `.log` files retained per log directory (`all` and `errors` independently). Set to `0` to disable count-based pruning. |
| `deleteLogsAfter` | `604800` (7 days) | Maximum lifetime (in seconds) of a `.log` file before automatic deletion. Set to `0` to disable age-based pruning. |
| `autoFlush` | `false` | When `true`, flushes file streams after every log call. Error logs always flush regardless of this setting. |

---

## CMake Configuration

Debug-Log provides the following CMake options:

| Option | Default | Description |
|---|---|---|
| `DEBUG_LOG_DISABLE_LOGGING` | `OFF` | Disables all logging functionality at compile time (including formatting overhead). |
| `DEBUG_LOG_DISABLE_CONSOLE_LOGGING` | `OFF` | Disables console / Android Logcat output. |
| `DEBUG_LOG_DISABLE_FILE_LOGGING` | `OFF` | Disables writing log files to disk. |
| `DEBUG_LOG_DISABLE_STACKTRACE` | `OFF` | Disables Boost stack trace capture for warnings and errors. |
| `DEBUG_LOG_TESTS_ENABLED` | `OFF` | Builds the GoogleTest unit test suite (`DebugLogTests`). |
| `DEBUG_LOG_BENCHMARKS_ENABLED` | `OFF` | Builds the Google Benchmark suite (`DebugLogBenchmark`). |

Example in a consumer `CMakeLists.txt`:

```cmake
set(DEBUG_LOG_DISABLE_CONSOLE_LOGGING ON CACHE BOOL "" FORCE)
```

---

## Notes

- Stack traces for `Debug::LogWarning()` and `Debug::LogError()` require Boost. If Boost is not found, stack trace capture is disabled automatically.
- Timestamps follow `YYYY-MM-DD_HH-MM-SS` (local time), with optional `_<n>` suffixes for same-second rotation.
- Log file creation is deferred until the first log entry for each stream (`all` opens on any log; `errors` opens lazily on the first warning/error). Calling `Debug::SetSettings()` closes active streams and prunes existing log directories if they already exist, without eagerly creating empty log files.
- Filesystem failures (such as an unwritable `rootPath`) are handled gracefully without throwing exceptions; logging to disk can resume after updating settings with a valid `rootPath` or calling `Debug::Shutdown()`.
