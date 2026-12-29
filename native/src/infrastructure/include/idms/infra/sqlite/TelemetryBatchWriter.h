#ifndef IDMS_INFRA_TELEMETRY_BATCH_WRITER_H_
#define IDMS_INFRA_TELEMETRY_BATCH_WRITER_H_

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <thread>
#include <vector>

#include "idms/core/BoundedBlockingQueue.h"
#include "idms/core/Compat.h"
#include "idms/core/ILogger.h"
#include "idms/domain/Entities.h"
#include "idms/domain/IRepositories.h"

namespace idms {
namespace infra {

struct BatchWriterConfig {
    std::size_t maxBatchSize;
    int flushIntervalMs;
    std::size_t queueCapacity;

    BatchWriterConfig()
        : maxBatchSize(200U), flushIntervalMs(250), queueCapacity(16384U) {}
};

// ---------------------------------------------------------------------------
// Dedicated producer-consumer background writer flushing telemetry samples
// into SQLite inside batched transactions so polling never stalls on disk I/O.
// ---------------------------------------------------------------------------
class TelemetryBatchWriter : public idms::core::NonMovable {
public:
    TelemetryBatchWriter(idms::domain::ITelemetryRepository& repository,
                         const BatchWriterConfig& config = BatchWriterConfig(),
                         idms::core::ILogger* logger = nullptr);
    ~TelemetryBatchWriter() noexcept;

    void Start();
    void Stop() noexcept;

    bool Enqueue(idms::domain::TelemetrySample sample);

    std::uint64_t WrittenCount() const noexcept;
    std::uint64_t DroppedCount() const;
    std::uint64_t FlushCount() const noexcept;
    std::size_t QueueDepth() const;
    bool IsRunning() const noexcept;

private:
    void WriterLoop();
    void FlushBatch(std::vector<idms::domain::TelemetrySample>& batch);

    idms::domain::ITelemetryRepository& repository_;
    const BatchWriterConfig config_;
    idms::core::ILogger* logger_;

    idms::core::BoundedBlockingQueue<idms::domain::TelemetrySample> queue_;
    std::atomic<bool> running_;
    std::atomic<std::uint64_t> writtenCount_;
    std::atomic<std::uint64_t> flushCount_;
    std::thread worker_;
};

}  // namespace infra
}  // namespace idms

#endif  // IDMS_INFRA_TELEMETRY_BATCH_WRITER_H_
