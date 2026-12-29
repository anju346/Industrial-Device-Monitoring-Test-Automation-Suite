#ifndef IDMS_INFRA_SQLITE_REPOSITORIES_H_
#define IDMS_INFRA_SQLITE_REPOSITORIES_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "idms/domain/IRepositories.h"
#include "idms/infra/sqlite/SqliteDb.h"

namespace idms {
namespace infra {

class SqliteDeviceRepository : public idms::domain::IDeviceRepository {
public:
    explicit SqliteDeviceRepository(SqliteDatabase& db);

    idms::core::Result<void> Save(const idms::domain::Device& device) override;
    idms::core::Result<void> Delete(const std::string& deviceId) override;
    idms::core::Result<idms::domain::Device> FindById(const std::string& deviceId) const override;
    idms::core::Result<std::vector<idms::domain::Device>> FindAll() const override;
    idms::core::Result<void> SaveMetricDefs(
        const std::string& deviceId,
        const std::vector<idms::domain::DeviceMetricDef>& metrics) override;

private:
    std::vector<idms::domain::DeviceMetricDef> LoadMetricsLocked(
        const std::string& deviceId) const;
    SqliteDatabase& db_;
};

class SqliteTelemetryRepository : public idms::domain::ITelemetryRepository {
public:
    explicit SqliteTelemetryRepository(SqliteDatabase& db);

    idms::core::Result<void> InsertBatch(
        const std::vector<idms::domain::TelemetrySample>& batch) override;
    idms::core::Result<std::vector<idms::domain::TelemetrySample>> QueryRange(
        const std::string& deviceId,
        const std::string& metricKey,
        std::int64_t fromEpochMs,
        std::int64_t toEpochMs,
        std::size_t maxRows) const override;
    idms::core::Result<idms::domain::MetricStatsSummary> ComputeStats(
        const std::string& deviceId,
        const std::string& metricKey,
        std::int64_t fromEpochMs,
        std::int64_t toEpochMs) const override;
    idms::core::Result<std::int64_t> PruneOlderThan(std::int64_t cutoffEpochMs) override;

private:
    SqliteDatabase& db_;
};

class SqliteAlarmRepository : public idms::domain::IAlarmRepository {
public:
    explicit SqliteAlarmRepository(SqliteDatabase& db);

    idms::core::Result<std::int64_t> SaveRule(const idms::domain::AlarmRule& rule) override;
    idms::core::Result<void> DeleteRule(std::int64_t ruleId) override;
    idms::core::Result<std::vector<idms::domain::AlarmRule>> FindRulesByDevice(
        const std::string& deviceId) const override;
    idms::core::Result<std::vector<idms::domain::AlarmRule>> FindAllEnabledRules() const override;

    idms::core::Result<std::int64_t> RaiseAlarm(const idms::domain::Alarm& alarm) override;
    idms::core::Result<void> AcknowledgeAlarm(std::int64_t alarmId,
                                              std::int64_t userId,
                                              std::int64_t ackAtMs,
                                              const std::string& note) override;
    idms::core::Result<void> ClearAlarm(std::int64_t alarmId,
                                        std::int64_t clearedAtMs) override;
    idms::core::Result<std::vector<idms::domain::Alarm>> FindAlarms(
        bool includeCleared,
        std::size_t limit) const override;
    idms::core::Result<idms::domain::AlarmCountBySeverity> CountBySeverity(
        std::int64_t fromEpochMs,
        std::int64_t toEpochMs) const override;

private:
    SqliteDatabase& db_;
};

class SqliteTestSequenceRepository : public idms::domain::ITestSequenceRepository {
public:
    explicit SqliteTestSequenceRepository(SqliteDatabase& db);

    idms::core::Result<void> SaveSequence(const idms::domain::TestSequence& sequence) override;
    idms::core::Result<void> DeleteSequence(const std::string& sequenceId) override;
    idms::core::Result<idms::domain::TestSequence> FindById(
        const std::string& sequenceId) const override;
    idms::core::Result<std::vector<idms::domain::TestSequence>> FindAll() const override;

private:
    std::vector<idms::domain::TestStepDef> LoadStepsLocked(const std::string& sequenceId) const;
    SqliteDatabase& db_;
};

class SqliteTestResultRepository : public idms::domain::ITestResultRepository {
public:
    explicit SqliteTestResultRepository(SqliteDatabase& db);

    idms::core::Result<void> CreateRun(const idms::domain::TestRun& run) override;
    idms::core::Result<void> UpdateRunStatus(const std::string& runId,
                                             idms::domain::TestRunStatus status,
                                             std::int64_t finishedAtMs,
                                             const std::string& summaryText) override;
    idms::core::Result<std::int64_t> SaveStepResult(
        const idms::domain::TestStepResult& result) override;
    idms::core::Result<std::vector<idms::domain::TestRun>> FindRecentRuns(
        const std::string& deviceIdFilter,
        std::size_t limit) const override;
    idms::core::Result<std::vector<idms::domain::TestStepResult>> FindStepResults(
        const std::string& runId) const override;
    idms::core::Result<idms::domain::TestRunSummaryStats> ComputeSummary(
        std::int64_t fromEpochMs,
        std::int64_t toEpochMs) const override;

private:
    SqliteDatabase& db_;
};

class SqliteUserRepository : public idms::domain::IUserRepository {
public:
    explicit SqliteUserRepository(SqliteDatabase& db);

    idms::core::Result<std::int64_t> CreateUser(const idms::domain::UserAccount& user) override;
    idms::core::Result<void> UpdateUser(const idms::domain::UserAccount& user) override;
    idms::core::Result<idms::domain::UserAccount> FindByUsername(
        const std::string& username) const override;
    idms::core::Result<idms::domain::UserAccount> FindById(std::int64_t userId) const override;
    idms::core::Result<std::vector<idms::domain::UserAccount>> FindAllUsers() const override;
    idms::core::Result<std::vector<idms::domain::Role>> FindAllRoles() const override;
    idms::core::Result<void> RecordLoginAttempt(std::int64_t userId,
                                                bool success,
                                                int failedAttempts,
                                                const std::string& lockedUntilUtc,
                                                const std::string& lastLoginUtc) override;

private:
    void LoadRolePermissionsLocked(std::int64_t roleId,
                                   std::unordered_set<std::string>& outPerms) const;
    idms::domain::UserAccount MapUserRow(SqliteStatement& stmt) const;
    SqliteDatabase& db_;
};

class SqliteConfigRepository : public idms::domain::IConfigRepository {
public:
    explicit SqliteConfigRepository(SqliteDatabase& db);

    idms::core::Result<idms::domain::AppSetting> Get(const std::string& key) const override;
    idms::core::Result<std::vector<idms::domain::AppSetting>> GetAll() const override;
    idms::core::Result<std::vector<idms::domain::AppSetting>> GetByCategory(
        const std::string& category) const override;
    idms::core::Result<void> Upsert(const idms::domain::AppSetting& setting) override;

private:
    SqliteDatabase& db_;
};

class SqliteAuditLogRepository : public idms::domain::IAuditLogRepository {
public:
    explicit SqliteAuditLogRepository(SqliteDatabase& db);

    idms::core::Result<std::int64_t> Append(const idms::domain::AuditLogEntry& entry) override;
    idms::core::Result<std::vector<idms::domain::AuditLogEntry>> QueryRecent(
        const std::string& categoryFilter,
        std::size_t limit) const override;
    idms::core::Result<std::int64_t> PruneOlderThan(std::int64_t cutoffEpochMs) override;

private:
    SqliteDatabase& db_;
};

}  // namespace infra
}  // namespace idms

#endif  // IDMS_INFRA_SQLITE_REPOSITORIES_H_
