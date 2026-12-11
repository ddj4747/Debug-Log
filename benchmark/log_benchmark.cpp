#include <benchmark/benchmark.h>
#include <DebugLog.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>
#include <thread>

namespace {

int MaxBenchThreads() {
    return static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
}

} // namespace

static void BM_Log_StringView(benchmark::State& state) {
    for (auto _ : state) {
        Debug::Log("Test message");
    }
}
BENCHMARK(BM_Log_StringView);

static void BM_Log_String(benchmark::State& state) {
    const std::string msg = "Test message";
    for (auto _ : state) {
        Debug::Log(msg);
    }
}
BENCHMARK(BM_Log_String);

static void BM_Log_Integer(benchmark::State& state) {
    constexpr int value = 42;
    for (auto _ : state) {
        Debug::Log(value);
    }
}
BENCHMARK(BM_Log_Integer);

static void BM_Log_Formatted(benchmark::State& state) {
    for (auto _ : state) {
        Debug::Log("Value: {}", 42);
    }
}
BENCHMARK(BM_Log_Formatted);

static void BM_LogWarning_String(benchmark::State& state) {
    for (auto _ : state) {
        Debug::LogWarning("Warning message");
    }
}
BENCHMARK(BM_LogWarning_String);

static void BM_LogError_String(benchmark::State& state) {
    for (auto _ : state) {
        Debug::LogError("Error message");
    }
}
BENCHMARK(BM_LogError_String);

// ===============================
// Multi-threaded benchmarks
// ===============================

static void BM_Log_MultiThread(benchmark::State& state) {
    for (auto _ : state) {
        Debug::Log("Multi-thread log test");
    }
}
BENCHMARK(BM_Log_MultiThread)->ThreadRange(1, MaxBenchThreads());

static void BM_Log_Formatted_MultiThread(benchmark::State& state) {
    const std::string threadId = std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id()));
    for (auto _ : state) {
        Debug::Log("Thread {} logging value {}", threadId, 42);
    }
}
BENCHMARK(BM_Log_Formatted_MultiThread)->ThreadRange(1, MaxBenchThreads());

int main(int argc, char** argv) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const std::filesystem::path benchRoot =
        std::filesystem::temp_directory_path() / ("debug_log_bench_" + std::to_string(stamp));

    Debug::Settings settings;
    settings.rootPath          = benchRoot;
    settings.maxFileSize       = 16 * 1024 * 1024;
    settings.maxLogFilesAmount = 4;
    settings.autoFlush         = false;
    Debug::SetSettings(settings);

    benchmark::Initialize(&argc, argv);
    if (benchmark::ReportUnrecognizedArguments(argc, argv)) {
        Debug::Shutdown();
        std::error_code ec;
        std::filesystem::remove_all(benchRoot, ec);
        return 1;
    }

    benchmark::RunSpecifiedBenchmarks();
    benchmark::Shutdown();

    Debug::Shutdown();
    std::error_code ec;
    std::filesystem::remove_all(benchRoot, ec);
    return 0;
}
