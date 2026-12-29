#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "idms/infra/sqlite/SchemaMigrator.h"
#include "idms/infra/sqlite/SqliteDb.h"
#include "idms/infra/sqlite/SqliteRepositories.h"
#include "idms/infra/sqlite/TelemetryBatchWriter.h"

namespace {

using namespace idms::domain;
using namespace idms::infra;

class SqliteRepoFixture : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_TRUE(db_.Open(":memory:").IsOk());
        auto ver = SchemaMigrator::ApplyMigrations(db_);
        ASSERT_TRUE(ver.IsOk());
        EXPECT_EQ(ver.Value(), 1);
        ASSERT_TRUE(SchemaMigrator::SeedDefaultMetadata(db_).IsOk());
    }

    SqliteDatabase db_;
};

TEST_F(SqliteRepoFixture, MigrationsAndSeedingAreIdempotent) {
    auto ver = SchemaMigrator::ApplyMigrations(db_);
    ASSERT_TRUE(ver.IsOk());
    EXPECT_EQ(ver.Value(), 1);
    ASSERT_TRUE(SchemaMigrator::SeedDefaultMetadata(db_).IsOk());

    SqliteUserRepository userRepo(db_);
    auto roles = userRepo.FindAllRoles();
    ASSERT_TRUE(roles.IsOk());
    EXPECT_EQ(roles.Value().size(), 4U);
}

TEST_F(SqliteRepoFixture, DeviceCrudAndMetricsRoundTrip) {
    SqliteDeviceRepository repo(db_);
    Device dev;
    dev.deviceId = "DEV-PLC-001";
    dev.name = "Thermal Chamber PLC";
    dev.protocolType = ProtocolType::AnalogPlc;
    dev.endpoint = "sim://thermal-01";

    DeviceMetricDef m;
    m.metricKey = "temperature_c";
    m.displayName = "Chamber Temp";
    m.unit = "C";
    m.minRange = -40.0;
    m.maxRange = 180.0;
    dev.metrics.push_back(m);

    ASSERT_TRUE(repo.Save(dev).IsOk());

    auto loaded = repo.FindById("DEV-PLC-001");
    ASSERT_TRUE(loaded.IsOk());
    EXPECT_EQ(loaded.Value().name, "Thermal Chamber PLC");
    ASSERT_EQ(loaded.Value().metrics.size(), 1U);
    EXPECT_EQ(loaded.Value().metrics[0].metricKey, "temperature_c");

    ASSERT_TRUE(repo.Delete("DEV-PLC-001").IsOk());
    EXPECT_TRUE(repo.FindById("DEV-PLC-001").IsError());
}

TEST_F(SqliteRepoFixture, TelemetryBatchWriterFlushesAndComputesAnalytics) {
    SqliteDeviceRepository devRepo(db_);
    Device dev;
    dev.deviceId = "DEV-PSU-001";
    dev.name = "DC Power Supply";
    dev.protocolType = ProtocolType::ScpiTcp;
    dev.endpoint = "sim://psu-01";
    ASSERT_TRUE(devRepo.Save(dev).IsOk());

    SqliteTelemetryRepository telRepo(db_);
    BatchWriterConfig cfg;
    cfg.maxBatchSize = 50U;
    cfg.flushIntervalMs = 50;
    TelemetryBatchWriter writer(telRepo, cfg);
    writer.Start();

    for (int i = 0; i < 120; ++i) {
        ASSERT_TRUE(writer.Enqueue(
            TelemetrySample("DEV-PSU-001", "voltage_v", 10.0 + i, 1000 + i)));
    }
    writer.Stop();
    EXPECT_EQ(writer.WrittenCount(), 120U);

    auto stats = telRepo.ComputeStats("DEV-PSU-001", "voltage_v", 0, 5000);
    ASSERT_TRUE(stats.IsOk());
    EXPECT_EQ(stats.Value().sampleCount, 120);
    EXPECT_DOUBLE_EQ(stats.Value().minVal, 10.0);
    EXPECT_DOUBLE_EQ(stats.Value().maxVal, 129.0);

    auto pruned = telRepo.PruneOlderThan(1050);
    ASSERT_TRUE(pruned.IsOk());
    EXPECT_EQ(pruned.Value(), 50);
}

TEST_F(SqliteRepoFixture, AlarmsTestRunsUsersConfigAndAuditWorkEndToEnd) {
    SqliteDeviceRepository devRepo(db_);
    Device dev;
    dev.deviceId = "DEV-CNC-001";
    dev.name = "CNC Spindle";
    dev.protocolType = ProtocolType::ModbusTcp;
    dev.endpoint = "sim://cnc-01";
    ASSERT_TRUE(devRepo.Save(dev).IsOk());

    // User & role lookup
    SqliteUserRepository userRepo(db_);
    auto roles = userRepo.FindAllRoles();
    ASSERT_TRUE(roles.IsOk());
    UserAccount u;
    u.username = "alice";
    u.displayName = "Alice Engineer";
    u.passwordHash = std::vector<std::uint8_t>(32U, 0xAB);
    u.passwordSalt = std::vector<std::uint8_t>(16U, 0xCD);
    u.roleId = roles.Value()[0].roleId;
    auto userId = userRepo.CreateUser(u);
    ASSERT_TRUE(userId.IsOk());
    auto loadedUser = userRepo.FindByUsername("alice");
    ASSERT_TRUE(loadedUser.IsOk());
    EXPECT_TRUE(loadedUser.Value().HasPermission(Permissions::kUserAdmin));

    // Alarm rule + raise + ack + clear
    SqliteAlarmRepository alarmRepo(db_);
    AlarmRule rule;
    rule.deviceId = "DEV-CNC-001";
    rule.metricKey = "rpm";
    rule.strategyType = AlarmStrategyType::High;
    rule.severity = AlarmSeverity::Critical;
    rule.thresholdVal = 12000.0;
    rule.messageTemplate = "Overspeed";
    auto ruleId = alarmRepo.SaveRule(rule);
    ASSERT_TRUE(ruleId.IsOk());

    Alarm alarm;
    alarm.ruleId = ruleId.Value();
    alarm.deviceId = "DEV-CNC-001";
    alarm.metricKey = "rpm";
    alarm.severity = AlarmSeverity::Critical;
    alarm.triggeredValue = 13500.0;
    alarm.message = "Overspeed detected";
    alarm.raisedAtMs = 5000;
    auto alarmId = alarmRepo.RaiseAlarm(alarm);
    ASSERT_TRUE(alarmId.IsOk());
    ASSERT_TRUE(alarmRepo.AcknowledgeAlarm(alarmId.Value(), userId.Value(), 5100, "Checking").IsOk());
    ASSERT_TRUE(alarmRepo.ClearAlarm(alarmId.Value(), 5500).IsOk());

    // Test sequence + run + step result
    SqliteTestSequenceRepository seqRepo(db_);
    TestSequence seq;
    seq.sequenceId = "SEQ-001";
    seq.name = "Spindle Check";
    seq.deviceProtocol = ProtocolType::ModbusTcp;
    TestStepDef step;
    step.stepOrder = 1;
    step.stepName = "Ramp to 6000 RPM";
    step.commandType = "SET_SETPOINT";
    seq.steps.push_back(step);
    ASSERT_TRUE(seqRepo.SaveSequence(seq).IsOk());

    SqliteTestResultRepository resRepo(db_);
    TestRun run;
    run.runId = "RUN-001";
    run.sequenceId = "SEQ-001";
    run.deviceId = "DEV-CNC-001";
    run.triggeredByUserId = userId.Value();
    run.status = TestRunStatus::Queued;
    run.startedAtMs = 6000;
    run.correlationId = "CID-RUN-1";
    ASSERT_TRUE(resRepo.CreateRun(run).IsOk());
    ASSERT_TRUE(resRepo.UpdateRunStatus("RUN-001", TestRunStatus::Passed, 6500, "OK").IsOk());

    TestStepResult sr;
    sr.runId = "RUN-001";
    sr.stepOrder = 1;
    sr.stepName = "Ramp to 6000 RPM";
    sr.passed = true;
    sr.measuredVal = "5998";
    sr.expectedExpr = "5900..6100";
    sr.durationMs = 500;
    sr.executedAtMs = 6500;
    ASSERT_TRUE(resRepo.SaveStepResult(sr).IsOk());

    auto summary = resRepo.ComputeSummary(0, 10000);
    ASSERT_TRUE(summary.IsOk());
    EXPECT_EQ(summary.Value().passedRuns, 1);

    // Config & Audit
    SqliteConfigRepository cfgRepo(db_);
    auto setting = cfgRepo.Get("retention.telemetry_days");
    ASSERT_TRUE(setting.IsOk());
    EXPECT_EQ(setting.Value().value, "30");

    SqliteAuditLogRepository auditRepo(db_);
    AuditLogEntry entry;
    entry.userId = userId.Value();
    entry.username = "alice";
    entry.category = "TEST";
    entry.action = "RUN_COMPLETED";
    entry.targetId = "RUN-001";
    ASSERT_TRUE(auditRepo.Append(entry).IsOk());
    auto logs = auditRepo.QueryRecent("TEST", 10U);
    ASSERT_TRUE(logs.IsOk());
    EXPECT_EQ(logs.Value().size(), 1U);
}

}  // namespace
