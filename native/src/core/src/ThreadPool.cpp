#include "idms/core/ThreadPool.h"

#include <sstream>

namespace idms {
namespace core {

namespace {

std::size_t ResolveWorkerCount(std::size_t requested) noexcept {
    if (requested > 0U) {
        return requested;
    }
    const unsigned int hw = std::thread::hardware_concurrency();
    return (hw == 0U) ? 4U : static_cast<std::size_t>(hw);
}

}  // namespace

ThreadPool::ThreadPool(std::size_t workerCount,
                       std::size_t queueCapacity,
                       ILogger* logger)
    : taskQueue_(queueCapacity, BackpressurePolicy::Block),
      stopping_(false),
      logger_(logger) {
    const std::size_t count = ResolveWorkerCount(workerCount);
    workers_.reserve(count);

    try {
        for (std::size_t i = 0U; i < count; ++i) {
            workers_.emplace_back(&ThreadPool::WorkerLoop, this, i);
        }
    } catch (...) {
        Shutdown();
        throw;
    }
}

ThreadPool::~ThreadPool() noexcept {
    Shutdown();
}

bool ThreadPool::TryEnqueue(std::function<void()> task) {
    if (stopping_.load(std::memory_order_acquire) || !task) {
        return false;
    }
    return taskQueue_.Push(std::move(task));
}

void ThreadPool::Shutdown() noexcept {
    bool expected = false;
    if (!stopping_.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
        // Another caller already triggered shutdown; still wait for joinable workers.
    }

    taskQueue_.Close();

    for (std::size_t i = 0U; i < workers_.size(); ++i) {
        if (workers_[i].joinable()) {
            try {
                workers_[i].join();
            } catch (...) {
                // Keep Shutdown() noexcept.
            }
        }
    }
}

std::size_t ThreadPool::WorkerCount() const noexcept {
    return workers_.size();
}

std::size_t ThreadPool::PendingTaskCount() const {
    return taskQueue_.Size();
}

bool ThreadPool::IsStopping() const noexcept {
    return stopping_.load(std::memory_order_acquire);
}

void ThreadPool::WorkerLoop(std::size_t workerIndex) {
    std::function<void()> task;
    while (taskQueue_.Pop(task)) {
        if (!task) {
            continue;
        }
        try {
            task();
        } catch (const IdmsException& ex) {
            if (logger_ != nullptr) {
                std::ostringstream oss;
                oss << "Worker #" << workerIndex << " caught IdmsException: "
                    << ex.GetError().Format();
                logger_->Log(LogLevel::Error, "ThreadPool", oss.str());
            }
        } catch (const std::exception& ex) {
            if (logger_ != nullptr) {
                std::ostringstream oss;
                oss << "Worker #" << workerIndex << " caught std::exception: "
                    << ex.what();
                logger_->Log(LogLevel::Error, "ThreadPool", oss.str());
            }
        } catch (...) {
            if (logger_ != nullptr) {
                std::ostringstream oss;
                oss << "Worker #" << workerIndex << " caught unknown exception.";
                logger_->Log(LogLevel::Critical, "ThreadPool", oss.str());
            }
        }
        task = nullptr;
    }
}

}  // namespace core
}  // namespace idms
