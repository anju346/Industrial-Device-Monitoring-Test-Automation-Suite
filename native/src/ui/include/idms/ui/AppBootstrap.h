#ifndef IDMS_UI_APP_BOOTSTRAP_H_
#define IDMS_UI_APP_BOOTSTRAP_H_

#include <memory>
#include <string>

#include "idms/app/AlarmEvaluationService.h"
#include "idms/app/AuditTrailService.h"
#include "idms/app/AuthService.h"
#include "idms/app/ConfigurationService.h"
#include "idms/app/DeviceManagementService.h"
#include "idms/app/MonitoringOrchestrator.h"
#include "idms/app/ReportingService.h"
#include "idms/app/TestExecutionEngine.h"
#include "idms/core/AsyncLogger.h"
#include "idms/core/Compat.h"
#include "idms/core/Error.h"
#include "idms/core/ThreadPool.h"
#include "idms/domain/DomainEvents.h"
#include "idms/infra/protocols/DeviceStackRegistry.h"
#include "idms/infra/security/WindowsPasswordHasher.h"
#include "idms/infra/sqlite/SqliteDb.h"
#include "idms/infra/sqlite/SqliteRepositories.h"
#include "idms/infra/sqlite/TelemetryBatchWriter.h"

namespace idms {
namespace ui {

// ---------------------------------------------------------------------------
// Composition Root: wires every layer strictly via Dependency Inversion and
// guarantees deterministic reverse-order teardown in Shutdown().
// ---------------------------------------------------------------------------
class AppBootstrap : public idms::core::NonMovable {
public:
    AppBootstrap();
    ~AppBootstrap() noexcept;

    idms::core::Result<void> Initialize();
    void StartBackgroundWorkers();
    void Shutdown() noexcept;

    bool IsDbOpen() const noexcept { return db_.IsOpen(); }
    const std::string& GetDatabasePath() const noexcept { return dbPath_; }

    idms::core::AsyncLogger& Logger() { return idms::core::AsyncLogger::Instance(); }
    idms::domain::EventBus& Bus() { return eventBus_; }
    idms::app::AuthService& Auth() { return *authService_; }
    idms::app::ConfigurationService& Config() { return *configService_; }
    idms::app::AuditTrailService& Audit() { return *auditService_; }
    idms::app::DeviceManagementService& Devices() { return *deviceService_; }
    idms::app::AlarmEvaluationService& Alarms() { return *alarmService_; }
    idms::app::MonitoringOrchestrator& Monitoring() { return *monitoring_; }
    idms::app::TestExecutionEngine& TestEngine() { return *testEngine_; }
    idms::app::ReportingService& Reporting() { return *reportingService_; }
    idms::infra::TelemetryBatchWriter& BatchWriter() { return *batchWriter_; }

private:
    static std::string ResolveAppDataDirectory();

    std::string dbPath_;
    bool initialized_;
    bool workersStarted_;

    idms::infra::SqliteDatabase db_;
    idms::domain::EventBus eventBus_;
    idms::infra::WindowsPasswordHasher passwordHasher_;

    std::unique_ptr<idms::infra::SqliteDeviceRepository> deviceRepo_;
    std::unique_ptr<idms::infra::SqliteTelemetryRepository> telemetryRepo_;
    std::unique_ptr<idms::infra::SqliteAlarmRepository> alarmRepo_;
    std::unique_ptr<idms::infra::SqliteTestSequenceRepository> sequenceRepo_;
    std::unique_ptr<idms::infra::SqliteTestResultRepository> testResultRepo_;
    std::unique_ptr<idms::infra::SqliteUserRepository> userRepo_;
    std::unique_ptr<idms::infra::SqliteConfigRepository> configRepo_;
    std::unique_ptr<idms::infra::SqliteAuditLogRepository> auditRepo_;

    std::unique_ptr<idms::infra::DeviceFactory> deviceFactory_;
    std::unique_ptr<idms::infra::TelemetryBatchWriter> batchWriter_;
    std::unique_ptr<idms::core::ThreadPool> threadPool_;

    std::unique_ptr<idms::app::AuditTrailService> auditService_;
    std::unique_ptr<idms::app::AuthService> authService_;
    std::unique_ptr<idms::app::ConfigurationService> configService_;
    std::unique_ptr<idms::app::DeviceManagementService> deviceService_;
    std::unique_ptr<idms::app::AlarmEvaluationService> alarmService_;
    std::unique_ptr<idms::app::MonitoringOrchestrator> monitoring_;
    std::unique_ptr<idms::app::TestExecutionEngine> testEngine_;
    std::unique_ptr<idms::app::ReportingService> reportingService_;
};

}  // namespace ui
}  // namespace idms

#endif  // IDMS_UI_APP_BOOTSTRAP_H_
