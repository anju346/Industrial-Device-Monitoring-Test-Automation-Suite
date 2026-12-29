#ifndef IDMS_APP_MONITORING_ORCHESTRATOR_H_
#define IDMS_APP_MONITORING_ORCHESTRATOR_H_

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "idms/app/DeviceManagementService.h"
#include "idms/core/Compat.h"
#include "idms/core/ILogger.h"
#include "idms/core/ThreadPool.h"
#include "idms/domain/DomainEvents.h"
#include "idms/domain/Entities.h"
#include "idms/infra/sqlite/TelemetryBatchWriter.h"

namespace idms {
namespace app {

// ---------------------------------------------------------------------------
// Orchestrates multi-threaded device polling, in-memory chart ring buffers,
// batched SQLite persistence, and Observer event publishing.
// ---------------------------------------------------------------------------
class MonitoringOrchestrator : public idms::core::NonMovable {
public:
    MonitoringOrchestrator(DeviceManagementService& deviceService,
                           idms::infra::TelemetryBatchWriter& batchWriter,
                           idms::domain::EventBus& eventBus,
                           idms::core::ThreadPool& threadPool,
                           idms::core::ILogger* logger = nullptr,
                           std::size_t ringCapacityPerMetric = 600U);
    ~MonitoringOrchestrator() noexcept;

    void Start();
    void Stop() noexcept;
    bool IsRunning() const noexcept;

    // Fast lock-scoped snapshot for the MFC GDI+ LiveChartCtrl (zero DB access).
    std::vector<idms::domain::TelemetrySample> GetLatestSamples(
        const std::string& deviceId,
        const std::string& metricKey,
        std::size_t maxCount) const;

    std::uint64_t TotalSamplesIngested() const noexcept;
    double SamplesPerSecond() const noexcept;

private:
    void SchedulerLoop();
    void PollDeviceTask(const std::string& deviceId);
    void RecordInRingBuffer(const std::vector<idms::domain::TelemetrySample>& samples);

    static std::string MakeSeriesKey(const std::string& deviceId, const std::string& metricKey);

    DeviceManagementService& deviceService_;
    idms::infra::TelemetryBatchWriter& batchWriter_;
    idms::domain::EventBus& eventBus_;
    idms::core::ThreadPool& threadPool_;
    idms::core::ILogger* logger_;
    const std::size_t ringCapacity_;

    std::atomic<bool> running_;
    std::atomic<std::uint64_t> totalIngested_;
    std::int64_t startTimeMs_;

    std::mutex wakeMutex_;
    std::condition_variable wakeCv_;
    std::thread schedulerThread_;

    std::mutex scheduleMutex_;
    std::map<std::string, std::int64_t> nextPollDueMs_;
    std::map<std::string, bool> inFlight_;

    mutable std::mutex ringMutex_;
    std::map<std::string, std::deque<idms::domain::TelemetrySample>> seriesBuffers_;
};

}  // namespace app
}  // namespace idms

#endif  // IDMS_APP_MONITORING_ORCHESTRATOR_H_
