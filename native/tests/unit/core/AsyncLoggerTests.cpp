#include <gtest/gtest.h>

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "idms/core/AsyncLogger.h"

namespace {

using idms::core::AsyncLogger;
using idms::core::LogFormat;
using idms::core::LogLevel;
using idms::core::LoggerConfig;

std::string ReadFileContents(const std::string& path) {
    std::ifstream ifs(path.c_str(), std::ios::binary);
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

bool FileExists(const std::string& path) {
    std::ifstream ifs(path.c_str(), std::ios::binary);
    return ifs.good();
}

TEST(AsyncLoggerTests, FiltersBelowMinimumLevelAndRetainsRecentSnapshot) {
    LoggerConfig cfg;
    cfg.minLevel = LogLevel::Warning;
    cfg.recentRingCapacity = 3U;

    AsyncLogger logger(cfg);
    logger.Log(LogLevel::Info, "Mod", "Ignored info");
    logger.Log(LogLevel::Warning, "Mod", "Warn 1");
    logger.Log(LogLevel::Error, "Mod", "Err 2");
    logger.Log(LogLevel::Critical, "Mod", "Crit 3");
    logger.Log(LogLevel::Warning, "Mod", "Warn 4");
    logger.Flush();

    const auto recent = logger.GetRecentRecords(10U);
    ASSERT_EQ(recent.size(), 3U);
    EXPECT_EQ(recent[0].message, "Err 2");
    EXPECT_EQ(recent[1].message, "Crit 3");
    EXPECT_EQ(recent[2].message, "Warn 4");
    logger.Shutdown();
}

TEST(AsyncLoggerTests, WritesJsonLinesAndRotatesFiles) {
    const std::string basePath = "idms_logger_rotation_test.log";
    const std::string backup1 = basePath + ".1";
    const std::string backup2 = basePath + ".2";
    std::remove(basePath.c_str());
    std::remove(backup1.c_str());
    std::remove(backup2.c_str());

    LoggerConfig cfg;
    cfg.filePath = basePath;
    cfg.minLevel = LogLevel::Info;
    cfg.format = LogFormat::JsonLines;
    cfg.maxFileBytes = 250U;
    cfg.maxBackupFiles = 2U;

    AsyncLogger logger(cfg);
    for (int i = 0; i < 12; ++i) {
        logger.Log(LogLevel::Info, "Telemetry",
                   "Sample \"quoted\" payload #" + std::to_string(i),
                   "CID-TEST");
    }
    logger.Flush();
    logger.Shutdown();

    EXPECT_TRUE(FileExists(basePath));
    EXPECT_TRUE(FileExists(backup1));
    EXPECT_TRUE(FileExists(backup2));

    const std::string content = ReadFileContents(basePath);
    EXPECT_NE(content.find("\\\"quoted\\\""), std::string::npos);
    EXPECT_NE(content.find("\"cid\":\"CID-TEST\""), std::string::npos);

    std::remove(basePath.c_str());
    std::remove(backup1.c_str());
    std::remove(backup2.c_str());
}

TEST(AsyncLoggerTests, HandlesConcurrentMultiThreadedWrites) {
    LoggerConfig cfg;
    cfg.minLevel = LogLevel::Info;
    cfg.recentRingCapacity = 1000U;

    AsyncLogger logger(cfg);
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&logger, t]() {
            for (int i = 0; i < 100; ++i) {
                logger.Log(LogLevel::Info, "Worker",
                           "T" + std::to_string(t) + "-" + std::to_string(i));
            }
        });
    }
    for (std::size_t i = 0U; i < threads.size(); ++i) {
        threads[i].join();
    }
    logger.Flush();

    const auto recent = logger.GetRecentRecords(1000U);
    EXPECT_EQ(recent.size(), 400U);
    logger.Shutdown();
}

}  // namespace
