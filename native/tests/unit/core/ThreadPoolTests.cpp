#include <gtest/gtest.h>

#include <atomic>
#include <future>
#include <stdexcept>
#include <vector>

#include "idms/core/AsyncLogger.h"
#include "idms/core/Error.h"
#include "idms/core/ThreadPool.h"

namespace {

using idms::core::AsyncLogger;
using idms::core::IdmsException;
using idms::core::LogLevel;
using idms::core::LoggerConfig;
using idms::core::ThreadPool;

TEST(ThreadPoolTests, ExecutesTasksAndReturnsFutureValues) {
    ThreadPool pool(4U, 128U);
    std::vector<std::future<int>> futures;

    for (int i = 0; i < 32; ++i) {
        futures.push_back(pool.Submit([i]() {
            return i * i;
        }));
    }

    for (int i = 0; i < 32; ++i) {
        EXPECT_EQ(futures[static_cast<std::size_t>(i)].get(), i * i);
    }
}

TEST(ThreadPoolTests, IsolatesExceptionsInEnqueueAndFuturePaths) {
    LoggerConfig cfg;
    cfg.minLevel = LogLevel::Debug;
    AsyncLogger logger(cfg);

    ThreadPool pool(2U, 64U, &logger);

    // Fire-and-forget throwing task must not terminate worker thread.
    ASSERT_TRUE(pool.TryEnqueue([]() {
        throw std::runtime_error("Simulated worker failure");
    }));

    // Submit future captures exception cleanly on the caller side.
    auto failingFuture = pool.Submit([]() -> int {
        throw std::runtime_error("Future error");
    });
    EXPECT_THROW(failingFuture.get(), std::runtime_error);

    // Pool must remain healthy and execute subsequent work.
    auto okFuture = pool.Submit([]() { return 123; });
    EXPECT_EQ(okFuture.get(), 123);

    pool.Shutdown();
    logger.Flush();

    const auto records = logger.GetRecentRecords(10U);
    bool sawError = false;
    for (std::size_t i = 0U; i < records.size(); ++i) {
        if (records[i].level == LogLevel::Error &&
            records[i].message.find("Simulated worker failure") != std::string::npos) {
            sawError = true;
            break;
        }
    }
    EXPECT_TRUE(sawError);
    logger.Shutdown();
}

TEST(ThreadPoolTests, RejectsTasksAfterShutdown) {
    ThreadPool pool(2U, 16U);
    std::atomic<int> completed(0);

    for (int i = 0; i < 8; ++i) {
        ASSERT_TRUE(pool.TryEnqueue([&completed]() {
            completed.fetch_add(1, std::memory_order_relaxed);
        }));
    }

    pool.Shutdown();
    EXPECT_TRUE(pool.IsStopping());
    EXPECT_EQ(completed.load(), 8);
    EXPECT_FALSE(pool.TryEnqueue([]() {}));
    EXPECT_THROW(pool.Submit([]() { return 1; }), IdmsException);
}

}  // namespace
