#include "idms/app/MonitoringOrchestrator.h"

#include <chrono>
#include <memory>

#include "idms/core/TimeUtils.h"

namespace idms {
namespace app {

using idms::core::LogLevel;
using idms::core::NowEpochMs;
using idms::domain::DomainEvent;
using idms::domain::DomainEventType;
using idms::domain::TelemetrySample;

MonitoringOrchestrator::MonitoringOrchestrator(DeviceManagementService& deviceService,
                                               idms::infra::TelemetryBatchWriter& batchWriter,
                                               idms::domain::EventBus& eventBus,
                                               idms::core::ThreadPool& threadPool,
                                               idms::core::ILogger* logger,
                                               std::size_t ringCapacityPerMetric)
    : deviceService_(deviceService),
      batchWriter_(batchWriter),
      eventBus_(eventBus),
      threadPool_(threadPool),
      logger_(logger),
      ringCapacity_(ringCapacityPerMetric == 0U ? 120U : ringCapacityPerMetric),
      running_(false),
      totalIngested_(0U),
      startTimeMs_(0) {}

MonitoringOrchestrator::~MonitoringOrchestrator() noexcept {
    Stop();
}

void MonitoringOrchestrator::Start() {
    bool expected = false;
    if (!running_.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
        return;
    }
    startTimeMs_ = NowEpochMs();
    totalIngested_.store(0U, std::memory_order_release);

    {
        std::lock_guard<std::mutex> lock(scheduleMutex_);
        nextPollDueMs_.clear();
        inFlight_.clear();
    }

    schedulerThread_ = std::thread(&MonitoringOrchestrator::SchedulerLoop, this);
    if (logger_ != nullptr) {
        logger_->Log(LogLevel::Info, "Monitoring", "MonitoringOrchestrator started.");
    }
}

void MonitoringOrchestrator::Stop() noexcept {
    bool expected = true;
    if (!running_.compare_exchange_strong(expected, false, std::memory_order_acq_rel)) {
        return;
    }

    wakeCv_.notify_all();
    if (schedulerThread_.joinable()) {
        try {
            schedulerThread_.join();
        } catch (...) {
            // Suppress during noexcept shutdown.
        }
    }
    if (logger_ != nullptr) {
        logger_->Log(LogLevel::Info, "Monitoring", "MonitoringOrchestrator stopped.");
    }
}

bool MonitoringOrchestrator::IsRunning() const noexcept {
    return running_.load(std::memory_order_acquire);
}

std::string MonitoringOrchestrator::MakeSeriesKey(const std::string& deviceId,
                                                  const std::string& metricKey) {
    return deviceId + "::" + metricKey;
}

std::vector<TelemetrySample> MonitoringOrchestrator::GetLatestSamples(
    const std::string& deviceId,
    const std::string& metricKey,
    std::size_t maxCount) const {
    const std::string key = MakeSeriesKey(deviceId, metricKey);
    std::lock_guard<std::mutex> lock(ringMutex_);
    const auto it = seriesBuffers_.find(key);
    if (it == seriesBuffers_.end()) {
        return std::vector<TelemetrySample>();
    }
    const std::deque<TelemetrySample>& buf = it->second;
    const std::size_t avail = buf.size();
    const std::size_t count = (maxCount == 0U || maxCount > avail) ? avail : maxCount;
    const std::size_t startIdx = avail - count;

    std::vector<TelemetrySample> snapshot;
    snapshot.reserve(count);
    for (std::size_t i = startIdx; i < avail; ++i) {
        snapshot.push_back(buf[i]);
    }
    return snapshot;
}

std::uint64_t MonitoringOrchestrator::TotalSamplesIngested() const noexcept {
    return totalIngested_.load(std::memory_order_acquire);
}

double MonitoringOrchestrator::SamplesPerSecond() const noexcept {
    const std::int64_t now = NowEpochMs();
    if (startTimeMs_ <= 0 || now <= startTimeMs_) {
        return 0.0;
    }
    const double elapsedSec = static_cast<double>(now - startTimeMs_) / 1000.0;
    return static_cast<double>(totalIngested_.load(std::memory_order_acquire)) / elapsedSec;
}

void MonitoringOrchestrator::SchedulerLoop() {
    while (running_.load(std::memory_order_acquire)) {
        const std::int64_t now = NowEpochMs();
        const std::vector<DeviceSnapshot> snapshots = deviceService_.GetSnapshots();

        for (std::size_t i = 0U; i < snapshots.size(); ++i) {
            const DeviceSnapshot& snap = snapshots[i];
            if (!snap.config.enabled || !snap.canPoll) {
                continue;
            }
            const std::string& devId = snap.config.deviceId;
            bool shouldDispatch = false;
            {
                std::lock_guard<std::mutex> lock(scheduleMutex_);
                if (!inFlight_[devId] && now >= nextPollDueMs_[devId]) {
                    inFlight_[devId] = true;
                    shouldDispatch = true;
                }
            }
            if (shouldDispatch) {
                const bool queued = threadPool_.TryEnqueue([this, devId]() {
                    PollDeviceTask(devId);
                });
                if (!queued) {
                    std::lock_guard<std::mutex> lock(scheduleMutex_);
                    inFlight_[devId] = false;
                }
            }
        }

        std::unique_lock<std::mutex> wakeLock(wakeMutex_);
        wakeCv_.wait_for(wakeLock, std::chrono::milliseconds(50), [this]() {
            return !running_.load(std::memory_order_acquire);
        });
    }
}

void MonitoringOrchestrator::PollDeviceTask(const std::string& deviceId) {
    auto res = deviceService_.PollOnce(deviceId);
    if (res.IsOk()) {
        std::vector<TelemetrySample> samples = res.TakeValue();
        RecordInRingBuffer(samples);

        for (std::size_t i = 0U; i < samples.size(); ++i) {
            batchWriter_.Enqueue(samples[i]);
        }
        totalIngested_.fetch_add(static_cast<std::uint64_t>(samples.size()),
                                 std::memory_order_release);

        // Publish immutable batch snapshot to AlarmEvaluationService & UI bridge.
        auto payload = std::make_shared<std::vector<TelemetrySample>>(std::move(samples));
        eventBus_.Publish(DomainEvent::Create(
            DomainEventType::TelemetryReceived, payload, NowEpochMs()));
    }

    const int nextInterval = deviceService_.ComputeNextPollIntervalMs(deviceId);
    const std::int64_t nextDue = NowEpochMs() + static_cast<std::int64_t>(nextInterval);
    {
        std::lock_guard<std::mutex> lock(scheduleMutex_);
        inFlight_[deviceId] = false;
        nextPollDueMs_[deviceId] = nextDue;
    }
}

void MonitoringOrchestrator::RecordInRingBuffer(const std::vector<TelemetrySample>& samples) {
    std::lock_guard<std::mutex> lock(ringMutex_);
    for (std::size_t i = 0U; i < samples.size(); ++i) {
        const std::string key = MakeSeriesKey(samples[i].deviceId, samples[i].metricKey);
        std::deque<TelemetrySample>& buf = seriesBuffers_[key];
        if (buf.size() >= ringCapacity_) {
            buf.pop_front();
        }
        buf.push_back(samples[i]);
    }
}

}  // namespace app
}  // namespace idms
