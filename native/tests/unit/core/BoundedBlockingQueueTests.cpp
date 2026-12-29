#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

#include "idms/core/BoundedBlockingQueue.h"

namespace {

using idms::core::BackpressurePolicy;
using idms::core::BoundedBlockingQueue;

TEST(BoundedBlockingQueueTests, PreservesFifoOrdering) {
    BoundedBlockingQueue<int> queue(4U, BackpressurePolicy::Block);
    ASSERT_TRUE(queue.Push(10));
    ASSERT_TRUE(queue.Push(20));
    ASSERT_TRUE(queue.Push(30));
    EXPECT_EQ(queue.Size(), 3U);

    int out = 0;
    ASSERT_TRUE(queue.Pop(out));
    EXPECT_EQ(out, 10);
    ASSERT_TRUE(queue.Pop(out));
    EXPECT_EQ(out, 20);
    ASSERT_TRUE(queue.Pop(out));
    EXPECT_EQ(out, 30);
    EXPECT_EQ(queue.Size(), 0U);
}

TEST(BoundedBlockingQueueTests, DropOldestEvictsHeadWhenFull) {
    BoundedBlockingQueue<int> queue(2U, BackpressurePolicy::DropOldest);
    EXPECT_TRUE(queue.Push(1));
    EXPECT_TRUE(queue.Push(2));
    EXPECT_TRUE(queue.Push(3));

    EXPECT_EQ(queue.Size(), 2U);
    EXPECT_EQ(queue.DroppedCount(), 1U);

    int out = 0;
    ASSERT_TRUE(queue.TryPop(out));
    EXPECT_EQ(out, 2);
    ASSERT_TRUE(queue.TryPop(out));
    EXPECT_EQ(out, 3);
}

TEST(BoundedBlockingQueueTests, RejectPolicyDropsIncomingItem) {
    BoundedBlockingQueue<int> queue(2U, BackpressurePolicy::Reject);
    EXPECT_TRUE(queue.Push(1));
    EXPECT_TRUE(queue.Push(2));
    EXPECT_FALSE(queue.Push(3));

    EXPECT_EQ(queue.Size(), 2U);
    EXPECT_EQ(queue.DroppedCount(), 1U);
}

TEST(BoundedBlockingQueueTests, TryPopForTimesOutWhenEmpty) {
    BoundedBlockingQueue<int> queue(2U, BackpressurePolicy::Block);
    int out = -1;
    const bool popped = queue.TryPopFor(out, std::chrono::milliseconds(30));
    EXPECT_FALSE(popped);
    EXPECT_EQ(out, -1);
}

TEST(BoundedBlockingQueueTests, CloseUnblocksWaitingConsumer) {
    BoundedBlockingQueue<int> queue(2U, BackpressurePolicy::Block);
    std::atomic<bool> consumerReturned(false);
    std::atomic<bool> popResult(true);

    std::thread consumer([&]() {
        int out = 0;
        popResult.store(queue.Pop(out));
        consumerReturned.store(true);
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(25));
    queue.Close();
    consumer.join();

    EXPECT_TRUE(consumerReturned.load());
    EXPECT_FALSE(popResult.load());
    EXPECT_FALSE(queue.Push(42));
}

TEST(BoundedBlockingQueueTests, MultiProducerMultiConsumerCompletesWithoutLoss) {
    const int producers = 4;
    const int consumers = 4;
    const int itemsPerProducer = 250;
    const int expectedTotal = producers * itemsPerProducer;

    BoundedBlockingQueue<int> queue(64U, BackpressurePolicy::Block);
    std::atomic<int> consumedCount(0);
    std::atomic<int64_t> consumedSum(0);

    std::vector<std::thread> threads;
    for (int c = 0; c < consumers; ++c) {
        threads.emplace_back([&]() {
            int val = 0;
            while (queue.Pop(val)) {
                consumedSum.fetch_add(val, std::memory_order_relaxed);
                consumedCount.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }

    std::vector<std::thread> prodThreads;
    for (int p = 0; p < producers; ++p) {
        prodThreads.emplace_back([&queue, p, itemsPerProducer]() {
            for (int i = 1; i <= itemsPerProducer; ++i) {
                ASSERT_TRUE(queue.Push(p * 1000 + i));
            }
        });
    }

    for (std::size_t i = 0U; i < prodThreads.size(); ++i) {
        prodThreads[i].join();
    }
    queue.Close();
    for (std::size_t i = 0U; i < threads.size(); ++i) {
        threads[i].join();
    }

    EXPECT_EQ(consumedCount.load(), expectedTotal);

    int64_t expectedSum = 0;
    for (int p = 0; p < producers; ++p) {
        for (int i = 1; i <= itemsPerProducer; ++i) {
            expectedSum += (p * 1000 + i);
        }
    }
    EXPECT_EQ(consumedSum.load(), expectedSum);
}

}  // namespace
