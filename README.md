# Debug Log

A lightweight, thread-safe C++17/C++20 logging utility with `{fmt}` formatting, colored terminal output, structured file logging, automatic log rotation/retention, optional Boost stack traces, and Android Logcat support.

## Build Instructions

```shell
git clone https://github.com/ddj4747/Debug-Log.git
cd Debug-Log
cmake -B build -S . -DDEBUG_LOG_TESTS_ENABLED=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

## Features

- Thread-safe logging with low lock contention (formatting, UTF-8 sanitization, and stacktrace capture happen outside the mutex)
- Accepts string literals, `const char*` (safely handling `nullptr`), `std::string`, `std::string_view`, arbitrary `{fmt}`-formattable types, and `{fmt}` format strings
- Terminal-aware colored console output (`stdout` for info logs, `stderr` for warnings and errors, with ANSI colors enabled only on TTYs)
- Structured file logging with lazy stream initialization and independent rotation:
  - All logs stored in `logs/all/`
  - Warnings and errors also stored in `logs/errors/` (created lazily when warnings/errors occur)
- Configurable root path, max file size rotation (including sub-second rotation), max retained files, age-based retention, and auto-flush via `Debug::SetSettings`
- Explicit `Debug::Flush()` and `Debug::Shutdown()` controls
- Android Logcat integration (`__android_log_print`) when targeting Android
- UTF-8 validation and invalid-sequence replacement (`U+FFFD`)

## Dependencies

- [fmt](https://github.com/fmtlib/fmt) (fetched automatically via `FetchContent` if not installed)
- [Boost.Stacktrace](https://github.com/boostorg/stacktrace) (optional; used for warning/error stack traces when available)
- [utfcpp](https://github.com/nemtrif/utfcpp) (vendored privately in `third_party/utfcpp`)

## Usage

### Basic Logging

```cpp
#include <DebugLog.h>
#include <string>

int main() {
    Debug::Log("This is a standard log message.");
    Debug::LogWarning("This is a warning.");
    Debug::LogError("This is an error message.");

    std::string message = "Log message with literal {braces}";
    Debug::Log(message);

    int playerScore = 128;
    Debug::Log("Player score: {}", playerScore);

    Debug::Shutdown();
    return 0;
}
```

### Configuration

```cpp
Debug::Settings settings;
settings.rootPath          = "my_app_data";
settings.applicationName   = "MyApp";
settings.maxFileSize       = 4 * 1024 * 1024; // 4 MiB (0 = unlimited)
settings.maxLogFilesAmount = 10;              // 0 = unlimited
settings.deleteLogsAfter   = 60 * 60 * 24 * 7; // 7 days in seconds (0 = unlimited)
settings.autoFlush         = false;

Debug::SetSettings(settings);
```

### Example Output

```text
[LOG     2025-06-24_12-34-56] This is a standard log message.
[WARNING 2025-06-24_12-34-56] This is a warning.
[ERROR   2025-06-24_12-34-56] This is an error message.
[LOG     2025-06-24_12-34-56] Log message with literal {braces}
[LOG     2025-06-24_12-34-56] Player score: 128
```

## Additional Documentation

- [FetchContent example](examples/cmake-fetchcontent.md)
- [Git Submodule example](examples/cmake-gitmodule.md)
- [Full documentation](examples/cmake-docs.md)
