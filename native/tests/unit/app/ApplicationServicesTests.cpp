#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <thread>

#include "idms/app/AlarmEvaluationService.h"
#include "idms/app/AuditTrailService.h"
#include "idms/app/AuthService.h"
#include "idms/app/ConfigurationService.h"
#include "idms/app/DeviceManagementService.h"
#include "idms/app/MonitoringOrchestrator.h"
#include "idms/core/ThreadPool.h"
#include "idms/infra/protocols/DeviceStackRegistry.h"
#include "idms/infra/security/WindowsPasswordHasher.h"
#include "idms/infra/sqlite/SchemaMigrator.h"
#include "idms/infra/sqlite/SqliteDb.h"
#include "idms/infra/sqlite/SqliteRepositories.h"
#include "idms/infra/sqlite/TelemetryBatchWriter.h"

namespace {

using namespace idms::app;
using namespace idms::core;
using namespace idms::domain;
using namespace idms::infra;

class AppServicesFixture : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_TRUE(db_.Open(":memory:").IsOk());
        ASSERT_TRUE(SchemaMigrator::ApplyMigrations(db_).IsOk());
        ASSERT_TRUE(SchemaMigrator::SeedDefaultMetadata(db_).IsOk());

        deviceRepo_ = MakeUnique<SqliteDeviceRepository>(db_);
        telemetryRepo_ = MakeUnique<SqliteTelemetryRepository>(db_);
        alarmRepo_ = MakeUnique<SqliteAlarmRepository>(db_);
        userRepo_ = MakeUnique<SqliteUserRepository>(db_);
        configRepo_ = MakeUnique<SqliteConfigRepository>(db_);
        auditRepo_ = MakeUnique<SqliteAuditLogRepository>(db_);

        audit_ = MakeUnique<AuditTrailService>(*auditRepo_);
        auth_ = MakeUnique<AuthService>(*userRepo_, hasher_, bus_, *audit_);
        config_ = MakeUnique<ConfigurationService>(*configRepo_, bus_, *audit_);
        config_->ReloadCache();
        ASSERT_TRUE(auth_->EnsureDefaultUsersSeeded().IsOk());

        deviceFactory_ = MakeUnique<DeviceFactory>(DeviceStackRegistry::CreateDefault());
        devices_ = MakeUnique<DeviceManagementService>(
            *deviceRepo_, *alarmRepo_, *deviceFactory_, bus_, *audit_);
        alarms_ = MakeUnique<AlarmEvaluationService>(*alarmRepo_, bus_, *audit_);
        ASSERT_TRUE(devices_->SeedDemoDevicesIfEmpty().IsOk());
    }

    SqliteDatabase db_;
    EventBus bus_;
    WindowsPasswordHasher hasher_;
    std::unique_ptr<SqliteDeviceRepository> deviceRepo_;
    std::unique_ptr<SqliteTelemetryRepository> telemetryRepo_;
    std::unique_ptr<SqliteAlarmRepository> alarmRepo_;
    std::unique_ptr<SqliteUserRepository> userRepo_;
    std::unique_ptr<SqliteConfigRepository> configRepo_;
    std::unique_ptr<SqliteAuditLogRepository> auditRepo_;
    std::unique_ptr<AuditTrailService> audit_;
    std::unique_ptr<AuthService> auth_;
    std::unique_ptr<ConfigurationService> config_;
    std::unique_ptr<DeviceFactory> deviceFactory_;
    std::unique_ptr<DeviceManagementService> devices_;
    std::unique_ptr<AlarmEvaluationService> alarms_;
};

TEST_F(AppServicesFixture, AuthEnforcesRbacAndAccountLockout) {
    auth_->ConfigureLockoutPolicy(3, 15);

    auto viewerLogin = auth_->Login("viewer", "View@123");
    ASSERT_TRUE(viewerLogin.IsOk());
    EXPECT_TRUE(auth_->HasPermission(Permissions::kDeviceRead));
    EXPECT_FALSE(auth_->HasPermission(Permissions::kConfigWrite));
    EXPECT_EQ(config_->UpdateSetting(*auth_, "logging.min_level", "DEBUG").GetError().code,
              ErrorCode::Forbidden);
    auth_->Logout();

    // Brute-force lockout on engineer account after 3 invalid attempts.
    EXPECT_EQ(auth_->Login("engineer", "wrong1").GetError().code, ErrorCode::Unauthorized);
    EXPECT_EQ(auth_->Login("engineer", "wrong2").GetError().code, ErrorCode::Unauthorized);
    EXPECT_EQ(auth_->Login("engineer", "wrong3").GetError().code, ErrorCode::AccountLocked);
    EXPECT_EQ(auth_->Login("engineer", "Eng@123").GetError().code, ErrorCode::AccountLocked);

    // Admin can update settings.
    ASSERT_TRUE(auth_->Login("admin", "Admin@123").IsOk());
    ASSERT_TRUE(config_->UpdateSetting(*auth_, "logging.min_level", "DEBUG").IsOk());
    EXPECT_EQ(config_->GetString("logging.min_level"), "DEBUG");
}

TEST_F(AppServicesFixture, LivePollingTriggersFaultAlarmAndAcknowledgement) {
    ASSERT_TRUE(auth_->Login("engineer", "Eng@123").IsOk());

    std::atomic<int> alarmsRaised(0);
    bus_.Subscribe(DomainEventType::AlarmRaised, [&alarmsRaised](const DomainEvent&) {
        alarmsRaised.fetch_add(1);
    });

    alarms_->StartListening();
    devices_->ConnectAllEnabled();

    FaultInjectionSpec spike;
    spike.type = FaultInjectionType::Spike;
    spike.metricKey = "temperature_c";
    spike.magnitude = 120.0;
    spike.remainingPolls = 2;
    ASSERT_TRUE(devices_->InjectFault(*auth_, "DEV-CNC-001", spike).IsOk());

    BatchWriterConfig bwCfg;
    bwCfg.maxBatchSize = 20U;
    bwCfg.flushIntervalMs = 50;
    TelemetryBatchWriter writer(*telemetryRepo_, bwCfg);
    writer.Start();

    ThreadPool pool(4U, 128U);
    MonitoringOrchestrator orch(*devices_, writer, bus_, pool);
    orch.Start();
    std::this_thread::sleep_for(std::chrono::milliseconds(650));
    orch.Stop();
    pool.Shutdown();
    writer.Stop();
    alarms_->StopListening();
    devices_->DisconnectAll();

    EXPECT_GT(orch.TotalSamplesIngested(), 0U);
    EXPECT_GT(writer.WrittenCount(), 0U);
    EXPECT_GE(alarmsRaised.load(), 1);

    auto samples = orch.GetLatestSamples("DEV-CNC-001", "temperature_c", 20U);
    EXPECT_FALSE(samples.empty());

    auto activeAlarms = alarms_->ListAlarms(false, 50U);
    ASSERT_TRUE(activeAlarms.IsOk());
    ASSERT_FALSE(activeAlarms.Value().empty());
    ASSERT_TRUE(alarms_->AcknowledgeAlarm(*auth_, activeAlarms.Value()[0].alarmId, "Reviewed").IsOk());
}

}  // namespace
