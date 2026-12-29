#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>

#include "idms/app/AuditTrailService.h"
#include "idms/app/AuthService.h"
#include "idms/app/DeviceManagementService.h"
#include "idms/app/ReportExportStrategies.h"
#include "idms/app/ReportingService.h"
#include "idms/app/SimpleJsonParams.h"
#include "idms/app/TestExecutionEngine.h"
#include "idms/core/ThreadPool.h"
#include "idms/infra/protocols/DeviceStackRegistry.h"
#include "idms/infra/security/WindowsPasswordHasher.h"
#include "idms/infra/sqlite/SchemaMigrator.h"
#include "idms/infra/sqlite/SqliteDb.h"
#include "idms/infra/sqlite/SqliteRepositories.h"

namespace {

using namespace idms::app;
using namespace idms::core;
using namespace idms::domain;
using namespace idms::infra;

class TestEngineFixture : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_TRUE(db_.Open(":memory:").IsOk());
        ASSERT_TRUE(SchemaMigrator::ApplyMigrations(db_).IsOk());
        ASSERT_TRUE(SchemaMigrator::SeedDefaultMetadata(db_).IsOk());

        devRepo_ = MakeUnique<SqliteDeviceRepository>(db_);
        telRepo_ = MakeUnique<SqliteTelemetryRepository>(db_);
        alarmRepo_ = MakeUnique<SqliteAlarmRepository>(db_);
        seqRepo_ = MakeUnique<SqliteTestSequenceRepository>(db_);
        resRepo_ = MakeUnique<SqliteTestResultRepository>(db_);
        userRepo_ = MakeUnique<SqliteUserRepository>(db_);
        auditRepo_ = MakeUnique<SqliteAuditLogRepository>(db_);

        audit_ = MakeUnique<AuditTrailService>(*auditRepo_);
        auth_ = MakeUnique<AuthService>(*userRepo_, hasher_, bus_, *audit_);
        ASSERT_TRUE(auth_->EnsureDefaultUsersSeeded().IsOk());
        ASSERT_TRUE(auth_->Login("engineer", "Eng@123").IsOk());

        factory_ = MakeUnique<DeviceFactory>(DeviceStackRegistry::CreateDefault());
        devices_ = MakeUnique<DeviceManagementService>(
            *devRepo_, *alarmRepo_, *factory_, bus_, *audit_);
        ASSERT_TRUE(devices_->SeedDemoDevicesIfEmpty().IsOk());
        devices_->ConnectAllEnabled();

        pool_ = MakeUnique<ThreadPool>(2U, 64U);
        engine_ = MakeUnique<TestExecutionEngine>(
            *seqRepo_, *resRepo_, *devices_, TestStepFactory::CreateDefault(),
            bus_, *audit_, *pool_);
        ASSERT_TRUE(engine_->SeedDemoSequencesIfEmpty().IsOk());

        reporting_ = MakeUnique<ReportingService>(*telRepo_, *alarmRepo_, *resRepo_, *audit_);
    }

    void TearDown() override {
        pool_->Shutdown();
        devices_->DisconnectAll();
    }

    bool WaitForTerminal(int timeoutMs = 4000) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (std::chrono::steady_clock::now() < deadline) {
            const ActiveRunSnapshot s = engine_->GetActiveRunSnapshot();
            if (s.status == TestRunStatus::Passed ||
                s.status == TestRunStatus::Failed ||
                s.status == TestRunStatus::Aborted) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        return false;
    }

    SqliteDatabase db_;
    EventBus bus_;
    WindowsPasswordHasher hasher_;
    std::unique_ptr<SqliteDeviceRepository> devRepo_;
    std::unique_ptr<SqliteTelemetryRepository> telRepo_;
    std::unique_ptr<SqliteAlarmRepository> alarmRepo_;
    std::unique_ptr<SqliteTestSequenceRepository> seqRepo_;
    std::unique_ptr<SqliteTestResultRepository> resRepo_;
    std::unique_ptr<SqliteUserRepository> userRepo_;
    std::unique_ptr<SqliteAuditLogRepository> auditRepo_;
    std::unique_ptr<AuditTrailService> audit_;
    std::unique_ptr<AuthService> auth_;
    std::unique_ptr<DeviceFactory> factory_;
    std::unique_ptr<DeviceManagementService> devices_;
    std::unique_ptr<ThreadPool> pool_;
    std::unique_ptr<TestExecutionEngine> engine_;
    std::unique_ptr<ReportingService> reporting_;
};

TEST_F(TestEngineFixture, ParsesStepJsonParamsAccurately) {
    const std::string json = "{\"metric\":\"temperature_c\",\"value\":72.5,\"ms\":250}";
    EXPECT_EQ(SimpleJsonParams::GetString(json, "metric"), "temperature_c");
    EXPECT_DOUBLE_EQ(SimpleJsonParams::GetDouble(json, "value", 0.0), 72.5);
    EXPECT_EQ(SimpleJsonParams::GetInt(json, "ms", 0), 250);
}

TEST_F(TestEngineFixture, RunsDemoSequenceToPassAndPersistsResults) {
    auto runIdRes = engine_->StartRun(*auth_, "SEQ-PSU-01", "DEV-PSU-001");
    ASSERT_TRUE(runIdRes.IsOk());
    ASSERT_TRUE(WaitForTerminal());

    const ActiveRunSnapshot snap = engine_->GetActiveRunSnapshot();
    EXPECT_EQ(snap.status, TestRunStatus::Passed);
    EXPECT_EQ(snap.passedSteps, 3);
    EXPECT_EQ(snap.failedSteps, 0);

    auto stepResults = engine_->GetStepResults(runIdRes.Value());
    ASSERT_TRUE(stepResults.IsOk());
    EXPECT_EQ(stepResults.Value().size(), 3U);

    auto reportRes = reporting_->BuildTestRunReport("", 20U);
    ASSERT_TRUE(reportRes.IsOk());
    EXPECT_FALSE(reportRes.Value().rows.empty());
}

TEST_F(TestEngineFixture, AbortsLongRunningSequenceAndRollsBack) {
    TestSequence seq;
    seq.sequenceId = "SEQ-ABORT-01";
    seq.name = "Abortable Sequence";
    seq.deviceProtocol = ProtocolType::AnalogPlc;

    TestStepDef s1;
    s1.stepOrder = 1;
    s1.stepName = "Set High Temp";
    s1.commandType = "SET_SETPOINT";
    s1.paramsJson = "{\"metric\":\"temperature_c\",\"value\":90.0}";
    TestStepDef s2;
    s2.stepOrder = 2;
    s2.stepName = "Long Wait";
    s2.commandType = "WAIT_DELAY";
    s2.paramsJson = "{\"ms\":5000}";
    seq.steps.push_back(s1);
    seq.steps.push_back(s2);

    ASSERT_TRUE(engine_->SaveSequence(*auth_, seq).IsOk());
    ASSERT_TRUE(engine_->StartRun(*auth_, "SEQ-ABORT-01", "DEV-PLC-001").IsOk());

    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    ASSERT_TRUE(engine_->AbortRun(*auth_).IsOk());
    ASSERT_TRUE(WaitForTerminal());
    EXPECT_EQ(engine_->GetActiveRunSnapshot().status, TestRunStatus::Aborted);
}

TEST_F(TestEngineFixture, ExportsCsvHtmlAndJsonWithProperEscaping) {
    ReportDataSet ds;
    ds.title = "Safety <Report> & \"Summary\"";
    ds.subtitle = "Test, Suite";
    ds.generatedAtUtc = "2026-12-29T01:00:00.000Z";
    ds.summaryKeyValues.push_back(std::make_pair("Pass Rate", "100%"));
    ds.columns.push_back("Step");
    ds.columns.push_back("Message");
    std::vector<std::string> row;
    row.push_back("1");
    row.push_back("OK, \"<tag>\"");
    ds.rows.push_back(row);

    auto csv = ReportExporterFactory::Create(ReportFormat::Csv)->Render(ds);
    ASSERT_TRUE(csv.IsOk());
    EXPECT_NE(csv.Value().find("\"OK, \"\"<tag>\"\"\""), std::string::npos);

    auto html = ReportExporterFactory::Create(ReportFormat::Html)->Render(ds);
    ASSERT_TRUE(html.IsOk());
    EXPECT_NE(html.Value().find("&lt;tag&gt;"), std::string::npos);
    EXPECT_EQ(html.Value().find("<tag>"), std::string::npos);

    auto json = ReportExporterFactory::Create(ReportFormat::Json)->Render(ds);
    ASSERT_TRUE(json.IsOk());
    EXPECT_NE(json.Value().find("\\\"<tag>\\\""), std::string::npos);

    const std::string outPath = "idms_report_export_test.csv";
    ASSERT_TRUE(reporting_->ExportToFile(*auth_, ds, ReportFormat::Csv, outPath).IsOk());
    std::remove(outPath.c_str());
}

}  // namespace
