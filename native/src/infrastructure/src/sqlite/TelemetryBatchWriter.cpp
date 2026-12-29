#include "idms/infra/sqlite/TelemetryBatchWriter.h"

#include <chrono>
#include <vector>

namespace idms {
namespace infra {

using idms::core::BackpressurePolicy;
using idms::core::LogLevel;
using idms::domain::TelemetrySample;

TelemetryBatchWriter::TelemetryBatchWriter(idms::domain::ITelemetryRepository& repository,
                                           const BatchWriterConfig& config,
                                           idms::core::ILogger* logger)
    : repository_(repository),
      config_(config),
      logger_(logger),
      queue_(config.queueCapacity == 0U ? 1024U : config.queueCapacity,
             BackpressurePolicy::DropOldest),
      running_(false),
      writtenCount_(0U),
      flushCount_(0U) {}

TelemetryBatchWriter::~TelemetryBatchWriter() noexcept {
    Stop();
}

void TelemetryBatchWriter::Start() {
    bool expected = false;
    if (!running_.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
        return;
    }
    worker_ = std::thread(&TelemetryBatchWriter::WriterLoop, this);
}

void TelemetryBatchWriter::Stop() noexcept {
    bool expected = true;
    if (!running_.compare_exchange_strong(expected, false, std::memory_order_acq_rel)) {
        return;
    }
    queue_.Close();
    if (worker_.joinable()) {
        try {
            worker_.join();
        } catch (...) {
            // Suppress during noexcept shutdown.
        }
    }
}

bool TelemetryBatchWriter::Enqueue(TelemetrySample sample) {
    if (!running_.load(std::memory_order_acquire)) {
        return false;
    }
    return queue_.Push(std::move(sample));
}

std::uint64_t TelemetryBatchWriter::WrittenCount() const noexcept {
    return writtenCount_.load(std::memory_order_acquire);
}

std::uint64_t TelemetryBatchWriter::DroppedCount() const {
    return queue_.DroppedCount();
}

std::uint64_t TelemetryBatchWriter::FlushCount() const noexcept {
    return flushCount_.load(std::memory_order_acquire);
}

std::size_t TelemetryBatchWriter::QueueDepth() const {
    return queue_.Size();
}

bool TelemetryBatchWriter::IsRunning() const noexcept {
    return running_.load(std::memory_order_acquire);
}

void TelemetryBatchWriter::WriterLoop() {
    const std::size_t batchCap = config_.maxBatchSize == 0U ? 100U : config_.maxBatchSize;
    const std::chrono::milliseconds waitWindow(
        config_.flushIntervalMs <= 0 ? 100 : config_.flushIntervalMs);

    std::vector<TelemetrySample> batch;
    batch.reserve(batchCap);

    while (true) {
        TelemetrySample sample;
        const bool got = queue_.TryPopFor(sample, waitWindow);
        if (got) {
            batch.push_back(std::move(sample));
            // Drain additional immediately available items up to batchCap.
            while (batch.size() < batchCap && queue_.TryPop(sample)) {
                batch.push_back(std::move(sample));
            }
        }

        if (!batch.empty()) {
            FlushBatch(batch);
        }

        if (!got && queue_.IsClosed() && queue_.Size() == 0U) {
            break;
        }
    }
}

void TelemetryBatchWriter::FlushBatch(std::vector<TelemetrySample>& batch) {
    auto res = repository_.InsertBatch(batch);
    if (res.IsOk()) {
        writtenCount_.fetch_add(static_cast<std::uint64_t>(batch.size()),
                                std::memory_order_release);
        flushCount_.fetch_add(1U, std::memory_order_release);
    } else if (logger_ != nullptr) {
        logger_->Log(LogLevel::Error,
                     "TelemetryBatchWriter",
                     "Batch insert failed: " + res.GetError().Format());
    }
    batch.clear();
}

}  // namespace infra
}  // namespace idms
