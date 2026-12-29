#ifndef IDMS_DOMAIN_IREPOSITORIES_H_
#define IDMS_DOMAIN_IREPOSITORIES_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "idms/core/Error.h"
#include "idms/domain/Entities.h"

namespace idms {
namespace domain {

// ---------------------------------------------------------------------------
// Analytics DTOs returned by repository aggregate queries
// ---------------------------------------------------------------------------
struct MetricStatsSummary {
    std::string deviceId;
    std::string metricKey;
    std::int64_t sampleCount;
    double minVal;
    double maxVal;
    double avgVal;

    MetricStatsSummary() : sampleCount(0), minVal(0.0), maxVal(0.0), avgVal(0.0) {}
};

struct TestRunSummaryStats {
    std::int64_t totalRuns;
    std::int64_t passedRuns;
    std::int64_t failedRuns;
    std::int64_t abortedRuns;

    TestRunSummaryStats() : totalRuns(0), passedRuns(0), failedRuns(0), abortedRuns(0) {}
};

struct AlarmCountBySeverity {
    std::int64_t infoCount;
    std::int64_t warningCount;
    std::int64_t criticalCount;

    AlarmCountBySeverity() : infoCount(0), warningCount(0), criticalCount(0) {}
};

// ---------------------------------------------------------------------------
// 8 Repository Pattern interfaces (Dependency Inversion Ports)
// ---------------------------------------------------------------------------
class IDeviceRepository {
public:
    virtual ~IDeviceRepository() = default;

    virtual idms::core::Result<void> Save(const Device& device) = 0;
    virtual idms::core::Result<void> Delete(const std::string& deviceId) = 0;
    virtual idms::core::Result<Device> FindById(const std::string& deviceId) const = 0;
    virtual idms::core::Result<std::vector<Device>> FindAll() const = 0;
    virtual idms::core::Result<void> SaveMetricDefs(
        const std::string& deviceId,
        const std::vector<DeviceMetricDef>& metrics) = 0;
};

class ITelemetryRepository {
public:
    virtual ~ITelemetryRepository() = default;

    virtual idms::core::Result<void> InsertBatch(const std::vector<TelemetrySample>& batch) = 0;
    virtual idms::core::Result<std::vector<TelemetrySample>> QueryRange(
        const std::string& deviceId,
        const std::string& metricKey,
        std::int64_t fromEpochMs,
        std::int64_t toEpochMs,
        std::size_t maxRows) const = 0;
    virtual idms::core::Result<MetricStatsSummary> ComputeStats(
        const std::string& deviceId,
        const std::string& metricKey,
        std::int64_t fromEpochMs,
        std::int64_t toEpochMs) const = 0;
    virtual idms::core::Result<std::int64_t> PruneOlderThan(std::int64_t cutoffEpochMs) = 0;
};

class IAlarmRepository {
public:
    virtual ~IAlarmRepository() = default;

    virtual idms::core::Result<std::int64_t> SaveRule(const AlarmRule& rule) = 0;
    virtual idms::core::Result<void> DeleteRule(std::int64_t ruleId) = 0;
    virtual idms::core::Result<std::vector<AlarmRule>> FindRulesByDevice(
        const std::string& deviceId) const = 0;
    virtual idms::core::Result<std::vector<AlarmRule>> FindAllEnabledRules() const = 0;

    virtual idms::core::Result<std::int64_t> RaiseAlarm(const Alarm& alarm) = 0;
    virtual idms::core::Result<void> AcknowledgeAlarm(std::int64_t alarmId,
                                                      std::int64_t userId,
                                                      std::int64_t ackAtMs,
                                                      const std::string& note) = 0;
    virtual idms::core::Result<void> ClearAlarm(std::int64_t alarmId,
                                                std::int64_t clearedAtMs) = 0;
    virtual idms::core::Result<std::vector<Alarm>> FindAlarms(
        bool includeCleared,
        std::size_t limit) const = 0;
    virtual idms::core::Result<AlarmCountBySeverity> CountBySeverity(
        std::int64_t fromEpochMs,
        std::int64_t toEpochMs) const = 0;
};

class ITestSequenceRepository {
public:
    virtual ~ITestSequenceRepository() = default;

    virtual idms::core::Result<void> SaveSequence(const TestSequence& sequence) = 0;
    virtual idms::core::Result<void> DeleteSequence(const std::string& sequenceId) = 0;
    virtual idms::core::Result<TestSequence> FindById(const std::string& sequenceId) const = 0;
    virtual idms::core::Result<std::vector<TestSequence>> FindAll() const = 0;
};

class ITestResultRepository {
public:
    virtual ~ITestResultRepository() = default;

    virtual idms::core::Result<void> CreateRun(const TestRun& run) = 0;
    virtual idms::core::Result<void> UpdateRunStatus(const std::string& runId,
                                                     TestRunStatus status,
                                                     std::int64_t finishedAtMs,
                                                     const std::string& summaryText) = 0;
    virtual idms::core::Result<std::int64_t> SaveStepResult(const TestStepResult& result) = 0;
    virtual idms::core::Result<std::vector<TestRun>> FindRecentRuns(
        const std::string& deviceIdFilter,
        std::size_t limit) const = 0;
    virtual idms::core::Result<std::vector<TestStepResult>> FindStepResults(
        const std::string& runId) const = 0;
    virtual idms::core::Result<TestRunSummaryStats> ComputeSummary(
        std::int64_t fromEpochMs,
        std::int64_t toEpochMs) const = 0;
};

class IUserRepository {
public:
    virtual ~IUserRepository() = default;

    virtual idms::core::Result<std::int64_t> CreateUser(const UserAccount& user) = 0;
    virtual idms::core::Result<void> UpdateUser(const UserAccount& user) = 0;
    virtual idms::core::Result<UserAccount> FindByUsername(const std::string& username) const = 0;
    virtual idms::core::Result<UserAccount> FindById(std::int64_t userId) const = 0;
    virtual idms::core::Result<std::vector<UserAccount>> FindAllUsers() const = 0;
    virtual idms::core::Result<std::vector<Role>> FindAllRoles() const = 0;
    virtual idms::core::Result<void> RecordLoginAttempt(std::int64_t userId,
                                                        bool success,
                                                        int failedAttempts,
                                                        const std::string& lockedUntilUtc,
                                                        const std::string& lastLoginUtc) = 0;
};

class IConfigRepository {
public:
    virtual ~IConfigRepository() = default;

    virtual idms::core::Result<AppSetting> Get(const std::string& key) const = 0;
    virtual idms::core::Result<std::vector<AppSetting>> GetAll() const = 0;
    virtual idms::core::Result<std::vector<AppSetting>> GetByCategory(
        const std::string& category) const = 0;
    virtual idms::core::Result<void> Upsert(const AppSetting& setting) = 0;
};

class IAuditLogRepository {
public:
    virtual ~IAuditLogRepository() = default;

    virtual idms::core::Result<std::int64_t> Append(const AuditLogEntry& entry) = 0;
    virtual idms::core::Result<std::vector<AuditLogEntry>> QueryRecent(
        const std::string& categoryFilter,
        std::size_t limit) const = 0;
    virtual idms::core::Result<std::int64_t> PruneOlderThan(std::int64_t cutoffEpochMs) = 0;
};

}  // namespace domain
}  // namespace idms

#endif  // IDMS_DOMAIN_IREPOSITORIES_H_
