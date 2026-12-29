#ifndef IDMS_CORE_THREAD_POOL_H_
#define IDMS_CORE_THREAD_POOL_H_

#include <atomic>
#include <cstddef>
#include <functional>
#include <future>
#include <memory>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include "idms/core/BoundedBlockingQueue.h"
#include "idms/core/Compat.h"
#include "idms/core/Error.h"
#include "idms/core/ILogger.h"

namespace idms {
namespace core {

// ---------------------------------------------------------------------------
// Managed C++11 Worker Thread Pool.
// - Reuses BoundedBlockingQueue for task dispatch with clean backpressure.
// - Isolates exceptions inside worker loop (never calls std::terminate()).
// - Supports deterministic draining Shutdown() and noexcept destruction.
// ---------------------------------------------------------------------------
class ThreadPool : public NonMovable {
public:
    explicit ThreadPool(std::size_t workerCount = 0U,
                        std::size_t queueCapacity = 4096U,
                        ILogger* logger = nullptr);

    ~ThreadPool() noexcept;

    // Submits a callable returning R and returns a std::future<R>.
    // Throws IdmsException(ErrorCode::QueueClosed) if pool is shutting down.
    template <typename F, typename... Args>
    auto Submit(F&& fn, Args&&... args)
        -> std::future<typename std::result_of<F(Args...)>::type> {
        typedef typename std::result_of<F(Args...)>::type ReturnType;

        if (stopping_.load(std::memory_order_acquire)) {
            throw IdmsException(ErrorCode::QueueClosed,
                                "Cannot submit task: ThreadPool is shutting down.");
        }

        // C++11 std::function requires CopyConstructible callables, so wrap
        // move-only std::packaged_task inside std::shared_ptr.
        auto task = std::make_shared<std::packaged_task<ReturnType()>>(
            std::bind(std::forward<F>(fn), std::forward<Args>(args)...));

        std::future<ReturnType> future = task->get_future();

        const bool enqueued = taskQueue_.Push([task]() {
            (*task)();
        });

        if (!enqueued) {
            throw IdmsException(ErrorCode::QueueClosed,
                                "Task rejected because ThreadPool queue is closed.");
        }
        return future;
    }

    // Attempts to enqueue a fire-and-forget job; returns false if shutting down.
    bool TryEnqueue(std::function<void()> task);

    // Drains all queued tasks and joins every worker thread.
    void Shutdown() noexcept;

    std::size_t WorkerCount() const noexcept;
    std::size_t PendingTaskCount() const;
    bool IsStopping() const noexcept;

private:
    void WorkerLoop(std::size_t workerIndex);

    BoundedBlockingQueue<std::function<void()>> taskQueue_;
    std::vector<std::thread> workers_;
    std::atomic<bool> stopping_;
    ILogger* logger_;
};

}  // namespace core
}  // namespace idms

#endif  // IDMS_CORE_THREAD_POOL_H_
