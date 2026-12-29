#ifndef IDMS_CORE_BOUNDED_BLOCKING_QUEUE_H_
#define IDMS_CORE_BOUNDED_BLOCKING_QUEUE_H_

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <utility>

#include "idms/core/Compat.h"

namespace idms {
namespace core {

enum class BackpressurePolicy {
    Block,       // Producer waits until space becomes available or queue closes.
    DropOldest,  // Real-time telemetry mode: evicts oldest sample to keep newest fresh.
    Reject       // Non-blocking fail-fast mode: returns false immediately when full.
};

// ---------------------------------------------------------------------------
// Thread-safe bounded producer-consumer queue (strict C++11).
// Guarantees FIFO ordering, explicit backpressure handling, timed wait, and
// deterministic unblocking of all waiting threads on Close().
// ---------------------------------------------------------------------------
template <typename T>
class BoundedBlockingQueue : public NonMovable {
public:
    explicit BoundedBlockingQueue(std::size_t capacity,
                                  BackpressurePolicy policy = BackpressurePolicy::Block)
        : capacity_(capacity == 0 ? 1 : capacity),
          policy_(policy),
          closed_(false),
          droppedCount_(0) {}

    ~BoundedBlockingQueue() noexcept {
        Close();
    }

    // Returns true if item was enqueued; false if rejected or queue is closed.
    bool Push(T item) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (closed_) {
            return false;
        }

        if (queue_.size() >= capacity_) {
            switch (policy_) {
                case BackpressurePolicy::Block:
                    notFull_.wait(lock, [this]() {
                        return closed_ || queue_.size() < capacity_;
                    });
                    if (closed_) {
                        return false;
                    }
                    break;
                case BackpressurePolicy::DropOldest:
                    queue_.pop_front();
                    ++droppedCount_;
                    break;
                case BackpressurePolicy::Reject:
                    ++droppedCount_;
                    return false;
            }
        }

        queue_.push_back(std::move(item));
        lock.unlock();
        notEmpty_.notify_one();
        return true;
    }

    // Blocks until an item is available, or returns false if closed and drained.
    bool Pop(T& outItem) {
        std::unique_lock<std::mutex> lock(mutex_);
        notEmpty_.wait(lock, [this]() {
            return closed_ || !queue_.empty();
        });

        if (queue_.empty()) {
            return false;
        }

        outItem = std::move(queue_.front());
        queue_.pop_front();
        lock.unlock();
        notFull_.notify_one();
        return true;
    }

    // Waits up to timeoutMs for an item. Returns false on timeout or closed+empty.
    bool TryPopFor(T& outItem, std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mutex_);
        const bool ready = notEmpty_.wait_for(lock, timeout, [this]() {
            return closed_ || !queue_.empty();
        });

        if (!ready || queue_.empty()) {
            return false;
        }

        outItem = std::move(queue_.front());
        queue_.pop_front();
        lock.unlock();
        notFull_.notify_one();
        return true;
    }

    // Non-blocking pop. Returns false immediately if empty.
    bool TryPop(T& outItem) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (queue_.empty()) {
            return false;
        }

        outItem = std::move(queue_.front());
        queue_.pop_front();
        lock.unlock();
        notFull_.notify_one();
        return true;
    }

    // Closes queue and wakes all blocked producers and consumers.
    void Close() noexcept {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (closed_) {
                return;
            }
            closed_ = true;
        }
        notEmpty_.notify_all();
        notFull_.notify_all();
    }

    std::size_t Size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return queue_.size();
    }

    std::size_t Capacity() const noexcept {
        return capacity_;
    }

    std::uint64_t DroppedCount() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return droppedCount_;
    }

    bool IsClosed() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return closed_;
    }

private:
    const std::size_t capacity_;
    const BackpressurePolicy policy_;

    mutable std::mutex mutex_;
    std::condition_variable notEmpty_;
    std::condition_variable notFull_;
    std::deque<T> queue_;
    bool closed_;
    std::uint64_t droppedCount_;
};

}  // namespace core
}  // namespace idms

#endif  // IDMS_CORE_BOUNDED_BLOCKING_QUEUE_H_
