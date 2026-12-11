#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <DebugLog.h>

namespace fs = std::filesystem;

namespace {

std::atomic<unsigned long long> g_dirCounter{0};

fs::path MakeUniqueTempDir() {
    const auto id = g_dirCounter.fetch_add(1, std::memory_order_relaxed);
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    fs::path dir = fs::temp_directory_path() /
                   ("debug_log_test_" + std::to_string(stamp) + "_" + std::to_string(id));
    fs::create_directories(dir);
    return dir;
}

std::string ReadFile(const fs::path& file) {
    std::ifstream in(file, std::ios::in | std::ios::binary);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

std::vector<fs::path> ListLogFiles(const fs::path& dir) {
    std::vector<fs::path> files;
    if (!fs::exists(dir)) {
        return files;
    }
    for (const auto& entry : fs::directory_iterator(dir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".log") {
            files.push_back(entry.path());
        }
    }
    return files;
}

void CreateDummyLog(const fs::path& directory, int secondsOffset, const std::string& content = "") {
    const auto time = std::chrono::system_clock::now() + std::chrono::seconds(secondsOffset);
    const std::time_t tt = std::chrono::system_clock::to_time_t(time);
    std::tm tm{};

#if defined(_WIN32)
    localtime_s(&tm, &tt);
#else
    localtime_r(&tt, &tm);
#endif

    std::ostringstream ss;
    ss << std::put_time(&tm, "%Y-%m-%d_%H-%M-%S") << ".log";

    fs::create_directories(directory);
    std::ofstream ofs(directory / ss.str(), std::ios::out | std::ios::binary);
    ofs << (content.empty() ? "Dummy content" : content);
}

} // namespace

class DebugLogTest : public ::testing::Test {
protected:
    fs::path tempRoot;

    void SetUp() override {
        tempRoot = MakeUniqueTempDir();
        Debug::Settings settings;
        settings.rootPath  = tempRoot;
        settings.autoFlush = true;
        Debug::SetSettings(settings);
    }

    void TearDown() override {
        Debug::Shutdown();
        Debug::SetSettings(Debug::Settings{});
        std::error_code ec;
        fs::remove_all(tempRoot, ec);
    }
};

TEST_F(DebugLogTest, CreatesAllLogLazilyAndDoesNotCreateEmptyErrorLog) {
    Debug::Log("Hello log system");

    const fs::path allDir = tempRoot / "logs" / "all";
    const fs::path errDir = tempRoot / "logs" / "errors";

    ASSERT_TRUE(fs::exists(allDir));
    EXPECT_EQ(ListLogFiles(allDir).size(), 1u);
    EXPECT_EQ(ListLogFiles(errDir).size(), 0u) << "Info logs should not create empty error log files";

    Debug::LogWarning("First warning");
    ASSERT_TRUE(fs::exists(errDir));
    EXPECT_EQ(ListLogFiles(errDir).size(), 1u);
}

TEST_F(DebugLogTest, WritesToAllLog) {
    Debug::Log("Message A");

    const auto allFiles = ListLogFiles(tempRoot / "logs" / "all");
    ASSERT_EQ(allFiles.size(), 1u);

    const std::string content = ReadFile(allFiles[0]);
    EXPECT_NE(content.find("[LOG"), std::string::npos);
    EXPECT_NE(content.find("Message A"), std::string::npos);
}

TEST_F(DebugLogTest, WritesWarningToAllAndErrorLogs) {
    Debug::LogWarning("Warning message");

    const auto allFiles = ListLogFiles(tempRoot / "logs" / "all");
    const auto errFiles = ListLogFiles(tempRoot / "logs" / "errors");
    ASSERT_EQ(allFiles.size(), 1u);
    ASSERT_EQ(errFiles.size(), 1u);

    EXPECT_NE(ReadFile(allFiles[0]).find("Warning message"), std::string::npos);
    EXPECT_NE(ReadFile(errFiles[0]).find("Warning message"), std::string::npos);
}

TEST_F(DebugLogTest, WritesErrorToAllAndErrorLogs) {
    Debug::LogError("Error message");

    const auto allFiles = ListLogFiles(tempRoot / "logs" / "all");
    const auto errFiles = ListLogFiles(tempRoot / "logs" / "errors");
    ASSERT_EQ(allFiles.size(), 1u);
    ASSERT_EQ(errFiles.size(), 1u);

    EXPECT_NE(ReadFile(allFiles[0]).find("Error message"), std::string::npos);
    EXPECT_NE(ReadFile(errFiles[0]).find("Error message"), std::string::npos);
}

TEST_F(DebugLogTest, LogsPlainStringsWithBracesWithoutFormatError) {
    const std::string runtimeBraces = "unmatched { brace";
    const std::string_view svBraces = "closing } brace";

    EXPECT_NO_THROW(Debug::Log("JSON: {\"key\": 1}"));
    EXPECT_NO_THROW(Debug::Log(runtimeBraces));
    EXPECT_NO_THROW(Debug::Log(svBraces));
    EXPECT_NO_THROW(Debug::LogWarning("warning {} literal"));
    EXPECT_NO_THROW(Debug::LogError("error {0} literal"));

    const auto allFiles = ListLogFiles(tempRoot / "logs" / "all");
    ASSERT_EQ(allFiles.size(), 1u);
    const std::string content = ReadFile(allFiles[0]);

    EXPECT_NE(content.find("JSON: {\"key\": 1}"), std::string::npos);
    EXPECT_NE(content.find("unmatched { brace"), std::string::npos);
    EXPECT_NE(content.find("closing } brace"), std::string::npos);
    EXPECT_NE(content.find("warning {} literal"), std::string::npos);
    EXPECT_NE(content.find("error {0} literal"), std::string::npos);
}

TEST_F(DebugLogTest, LogsFormattedNonStringAndNullValues) {
    const char* nullPtr = nullptr;

    Debug::Log("Formatted: {} + {} = {}", 2, 3, 5);
    Debug::Log(12345);
    Debug::Log(0);
    Debug::Log(nullptr);
    Debug::Log(nullPtr);
    Debug::LogWarning("Warn code: {}", 404);
    Debug::LogError("Err code: {}", 500);

    const auto allFiles = ListLogFiles(tempRoot / "logs" / "all");
    ASSERT_EQ(allFiles.size(), 1u);
    const std::string content = ReadFile(allFiles[0]);

    EXPECT_NE(content.find("Formatted: 2 + 3 = 5"), std::string::npos);
    EXPECT_NE(content.find("12345"), std::string::npos);
    EXPECT_NE(content.find("] 0\n"), std::string::npos);
    EXPECT_NE(content.find("(null)"), std::string::npos);
    EXPECT_NE(content.find("Warn code: 404"), std::string::npos);
    EXPECT_NE(content.find("Err code: 500"), std::string::npos);
}

TEST_F(DebugLogTest, SanitizesInvalidUtf8) {
    const std::string invalidUtf8 = std::string("prefix ") + "\xFF\xFE" + " suffix";
    Debug::Log(invalidUtf8);

    const auto allFiles = ListLogFiles(tempRoot / "logs" / "all");
    ASSERT_EQ(allFiles.size(), 1u);
    const std::string content = ReadFile(allFiles[0]);

    EXPECT_NE(content.find("prefix "), std::string::npos);
    EXPECT_NE(content.find("\xEF\xBF\xBD"), std::string::npos);
    EXPECT_NE(content.find(" suffix"), std::string::npos);
    EXPECT_EQ(content.find('\xFF'), std::string::npos);
}

TEST_F(DebugLogTest, ThreadSafetyTest) {
    constexpr int kThreads = 8;
    constexpr int kMessagesPerThread = 50;

    auto worker = [&](int threadId) {
        for (int i = 0; i < kMessagesPerThread; ++i) {
            Debug::Log("Threaded message t={} i={}", threadId, i);
        }
    };

    std::vector<std::thread> threads;
    threads.reserve(kThreads);
    for (int i = 0; i < kThreads; ++i) {
        threads.emplace_back(worker, i);
    }
    for (auto& t : threads) {
        t.join();
    }

    const auto allFiles = ListLogFiles(tempRoot / "logs" / "all");
    ASSERT_EQ(allFiles.size(), 1u);
    const std::string content = ReadFile(allFiles[0]);

    int count = 0;
    size_t pos = content.find("Threaded message");
    while (pos != std::string::npos) {
        ++count;
        pos = content.find("Threaded message", pos + 1);
    }

    EXPECT_EQ(count, kThreads * kMessagesPerThread);
}

TEST_F(DebugLogTest, RespectsCustomRootPathAndDefaultSettings) {
    const fs::path customRoot = tempRoot / "custom_root";
    Debug::Settings settings;
    settings.rootPath = customRoot;

    EXPECT_EQ(settings.applicationName, "DebugLog");
    EXPECT_GT(settings.maxFileSize, 0u);
    EXPECT_GT(settings.maxLogFilesAmount, 0u);
    EXPECT_GT(settings.deleteLogsAfter, 0u);

    Debug::SetSettings(settings);
    EXPECT_EQ(Debug::GetSettings().rootPath, customRoot);

    Debug::Log("Message in custom root");
    Debug::Flush();

    const auto allFiles = ListLogFiles(customRoot / "logs" / "all");
    ASSERT_EQ(allFiles.size(), 1u);
    EXPECT_NE(ReadFile(allFiles[0]).find("Message in custom root"), std::string::npos);
}

TEST_F(DebugLogTest, RotatesWithinSameSecondWithoutSleeping) {
    Debug::Settings settings;
    settings.rootPath          = tempRoot;
    settings.maxFileSize       = 50;
    settings.maxLogFilesAmount = 10;
    settings.deleteLogsAfter   = 3600;
    settings.autoFlush         = true;
    Debug::SetSettings(settings);

    const std::vector<std::string> messages = {
        "First message long enough to exceed fifty bytes limit!",
        "Second message long enough to exceed fifty bytes limit!",
        "Third message long enough to exceed fifty bytes limit!",
        "Fourth message long enough to exceed fifty bytes limit!"
    };

    for (const auto& msg : messages) {
        Debug::Log(msg);
    }

    const auto allFiles = ListLogFiles(tempRoot / "logs" / "all");
    ASSERT_EQ(allFiles.size(), messages.size());

    for (const auto& msg : messages) {
        int foundInFiles = 0;
        for (const auto& file : allFiles) {
            if (ReadFile(file).find(msg) != std::string::npos) {
                ++foundInFiles;
            }
        }
        EXPECT_EQ(foundInFiles, 1) << "Expected message in exactly one rotated file: " << msg;
    }
}

TEST_F(DebugLogTest, NormalLogRotationDoesNotWipeErrorLogs) {
    Debug::Settings settings;
    settings.rootPath          = tempRoot;
    settings.maxFileSize       = 40;
    settings.maxLogFilesAmount = 2;
    settings.deleteLogsAfter   = 3600;
    settings.autoFlush         = true;
    Debug::SetSettings(settings);

    Debug::LogError("Critical error to preserve");

    for (int i = 0; i < 6; ++i) {
        Debug::Log("Info log rotation filler message number {}", i);
    }

    const auto allFiles = ListLogFiles(tempRoot / "logs" / "all");
    const auto errFiles = ListLogFiles(tempRoot / "logs" / "errors");

    EXPECT_LE(allFiles.size(), 2u);
    ASSERT_EQ(errFiles.size(), 1u);
    EXPECT_NE(ReadFile(errFiles[0]).find("Critical error to preserve"), std::string::npos);
}

TEST_F(DebugLogTest, DeletesOldLogsBasedOnTime) {
    const fs::path logDir = tempRoot / "logs" / "all";

    CreateDummyLog(logDir, -7200, "Old Log");
    CreateDummyLog(logDir, -60, "Fresh Log");

    Debug::Settings settings;
    settings.rootPath          = tempRoot;
    settings.maxFileSize       = 1024 * 1024;
    settings.maxLogFilesAmount = 100;
    settings.deleteLogsAfter   = 3600;
    Debug::SetSettings(settings);

    const auto files = ListLogFiles(logDir);
    EXPECT_EQ(files.size(), 1u);

    bool foundFresh = false;
    bool foundOld = false;
    for (const auto& file : files) {
        const std::string content = ReadFile(file);
        if (content.find("Old Log") != std::string::npos) foundOld = true;
        if (content.find("Fresh Log") != std::string::npos) foundFresh = true;
    }

    EXPECT_FALSE(foundOld) << "File older than retention period should be deleted";
    EXPECT_TRUE(foundFresh) << "File within retention period should remain";
}

TEST_F(DebugLogTest, EnforcesMaxLogFilesAmount) {
    const fs::path logDir = tempRoot / "logs" / "all";

    CreateDummyLog(logDir, -500, "File 1");
    CreateDummyLog(logDir, -400, "File 2");
    CreateDummyLog(logDir, -300, "File 3");
    CreateDummyLog(logDir, -200, "File 4");
    CreateDummyLog(logDir, -100, "File 5");

    Debug::Settings settings;
    settings.rootPath          = tempRoot;
    settings.maxFileSize       = 1024 * 1024;
    settings.maxLogFilesAmount = 3;
    settings.deleteLogsAfter   = 99999;
    settings.autoFlush         = true;
    Debug::SetSettings(settings);

    auto files = ListLogFiles(logDir);
    ASSERT_EQ(files.size(), 3u) << "SetSettings should prune existing logs to maxLogFilesAmount";

    bool keptOldest = false;
    bool keptNewestDummy = false;
    for (const auto& file : files) {
        const std::string content = ReadFile(file);
        if (content.find("File 1") != std::string::npos) keptOldest = true;
        if (content.find("File 5") != std::string::npos) keptNewestDummy = true;
    }
    EXPECT_FALSE(keptOldest);
    EXPECT_TRUE(keptNewestDummy);

    // Opening a new active file should still keep total files <= maxLogFilesAmount
    Debug::Log("Active log entry");
    files = ListLogFiles(logDir);
    ASSERT_EQ(files.size(), 3u);

    bool foundActive = false;
    for (const auto& file : files) {
        if (ReadFile(file).find("Active log entry") != std::string::npos) {
            foundActive = true;
        }
    }
    EXPECT_TRUE(foundActive) << "Active log file must never be pruned";
}

TEST_F(DebugLogTest, TreatsZeroLimitsAsUnlimited) {
    const fs::path logDir = tempRoot / "logs" / "all";
    CreateDummyLog(logDir, -100000, "Very Old Log");

    Debug::Settings settings;
    settings.rootPath          = tempRoot;
    settings.maxFileSize       = 0;
    settings.maxLogFilesAmount = 0;
    settings.deleteLogsAfter   = 0;
    settings.autoFlush         = true;
    Debug::SetSettings(settings);

    Debug::Log("First entry");
    Debug::Log("Second entry");

    const auto files = ListLogFiles(logDir);
    EXPECT_EQ(files.size(), 2u);
}

TEST_F(DebugLogTest, HandlesUnwritableRootPathGracefully) {
    const fs::path blockingFile = tempRoot / "not_a_directory";
    {
        std::ofstream ofs(blockingFile);
        ofs << "block";
    }

    Debug::Settings badSettings;
    badSettings.rootPath = blockingFile;
    Debug::SetSettings(badSettings);

    EXPECT_NO_THROW(Debug::Log("Should not throw on unwritable path"));
    EXPECT_NO_THROW(Debug::LogError("Should still not throw"));

    // Recover after restoring a valid rootPath
    Debug::Settings goodSettings;
    goodSettings.rootPath  = tempRoot / "recovered";
    goodSettings.autoFlush = true;
    Debug::SetSettings(goodSettings);

    Debug::Log("Recovered log");
    const auto allFiles = ListLogFiles(tempRoot / "recovered" / "logs" / "all");
    ASSERT_EQ(allFiles.size(), 1u);
    EXPECT_NE(ReadFile(allFiles[0]).find("Recovered log"), std::string::npos);
}

TEST_F(DebugLogTest, CanLogAgainAfterShutdownAndFlushWritesBufferedData) {
    Debug::Settings settings;
    settings.rootPath  = tempRoot;
    settings.autoFlush = false;
    Debug::SetSettings(settings);

    Debug::Log("Before flush");
    Debug::Flush();

    auto files = ListLogFiles(tempRoot / "logs" / "all");
    ASSERT_EQ(files.size(), 1u);
    EXPECT_NE(ReadFile(files[0]).find("Before flush"), std::string::npos);

    Debug::Shutdown();

    Debug::Log("After shutdown");
    Debug::Flush();

    files = ListLogFiles(tempRoot / "logs" / "all");
    ASSERT_EQ(files.size(), 2u);

    bool foundAfter = false;
    for (const auto& file : files) {
        if (ReadFile(file).find("After shutdown") != std::string::npos) {
            foundAfter = true;
        }
    }
    EXPECT_TRUE(foundAfter);
}
