#include <afxwin.h>

#include "idms/ui/AppBootstrap.h"

#include <ShlObj.h>

#include "idms/infra/sqlite/SchemaMigrator.h"
#include "idms/ui/StringConvert.h"

namespace idms {
namespace ui {

using idms::core::AsyncLogger;
using idms::core::LoggerConfig;
using idms::core::LogFormat;
using idms::core::LogLevel;
using idms::core::MakeUnique;
using idms::core::Result;
using namespace idms::infra;
using namespace idms::app;

AppBootstrap::AppBootstrap()
    : initialized_(false),
      workersStarted_(false),
      eventBus_(&AsyncLogger::Instance()) {}

AppBootstrap::~AppBootstrap() noexcept {
    Shutdown();
}

std::string AppBootstrap::ResolveAppDataDirectory() {
    PWSTR localAppData = nullptr;
    std::wstring dir;
    if (SUCCEEDED(::SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localAppData)) &&
        localAppData != nullptr) {
        dir = localAppData;
        ::CoTaskMemFree(localAppData);
    } else {
        dir = L".";
    }
    dir += L"\\IDMS";
    ::CreateDirectoryW(dir.c_str(), nullptr);
    return WideToUtf8(dir.c_str());
}

Result<void> AppBootstrap::Initialize() {
    if (initialized_) {
        return Result<void>::Ok();
    }

    const std::string dataDir = ResolveAppDataDirectory();
    LoggerConfig logCfg;
    logCfg.filePath = dataDir + "\\idms.log";
    logCfg.minLevel = LogLevel::Info;
    logCfg.format = LogFormat::StructuredText;
    logCfg.maxFileBytes = 5U * 1024U * 1024U;
    logCfg.maxBackupFiles = 5U;
    AsyncLogger::Instance().Configure(logCfg);
    AsyncLogger::Instance().Log(LogLevel::Info, "Bootstrap", "Starting IDMS application.");

    dbPath_ = dataDir + "\\idms.db";
    auto openRes = db_.Open(dbPath_);
    if (openRes.IsError()) {
        return openRes;
    }

    auto migRes = SchemaMigrator::ApplyMigrations(db_);
    if (migRes.IsError()) {
        return Result<void>::Err(migRes.GetError());
    }
    auto seedMetaRes = SchemaMigrator::SeedDefaultMetadata(db_);
    if (seedMetaRes.IsError()) {
        return seedMetaRes;
    }

    // Repositories
    deviceRepo_ = MakeUnique<SqliteDeviceRepository>(db_);
    telemetryRepo_ = MakeUnique<SqliteTelemetryRepository>(db_);
    alarmRepo_ = MakeUnique<SqliteAlarmRepository>(db_);
    sequenceRepo_ = MakeUnique<SqliteTestSequenceRepository>(db_);
    testResultRepo_ = MakeUnique<SqliteTestResultRepository>(db_);
    userRepo_ = MakeUnique<SqliteUserRepository>(db_);
    configRepo_ = MakeUnique<SqliteConfigRepository>(db_);
    auditRepo_ = MakeUnique<SqliteAuditLogRepository>(db_);

    // Core infrastructure workers
    deviceFactory_ = MakeUnique<DeviceFactory>(DeviceStackRegistry::CreateDefault());
    BatchWriterConfig bwCfg;
    bwCfg.maxBatchSize = 200U;
    bwCfg.flushIntervalMs = 250;
    batchWriter_ = MakeUnique<TelemetryBatchWriter>(
        *telemetryRepo_, bwCfg, &AsyncLogger::Instance());
    threadPool_ = MakeUnique<idms::core::ThreadPool>(
        0U, 4096U, &AsyncLogger::Instance());

    // Application services
    auditService_ = MakeUnique<AuditTrailService>(*auditRepo_, &AsyncLogger::Instance());
    authService_ = MakeUnique<AuthService>(
        *userRepo_, passwordHasher_, eventBus_, *auditService_);
    configService_ = MakeUnique<ConfigurationService>(
        *configRepo_, eventBus_, *auditService_);
    configService_->ReloadCache();

    authService_->ConfigureLockoutPolicy(
        configService_->GetInt("security.max_failed_logins", 5),
        configService_->GetInt("security.lockout_minutes", 15));

    auto userSeedRes = authService_->EnsureDefaultUsersSeeded();
    if (userSeedRes.IsError()) {
        return userSeedRes;
    }

    deviceService_ = MakeUnique<DeviceManagementService>(
        *deviceRepo_, *alarmRepo_, *deviceFactory_, eventBus_, *auditService_);
    auto devSeedRes = deviceService_->SeedDemoDevicesIfEmpty();
    if (devSeedRes.IsError()) {
        return devSeedRes;
    }

    alarmService_ = MakeUnique<AlarmEvaluationService>(
        *alarmRepo_, eventBus_, *auditService_);
    monitoring_ = MakeUnique<MonitoringOrchestrator>(
        *deviceService_, *batchWriter_, eventBus_, *threadPool_, &AsyncLogger::Instance());
    testEngine_ = MakeUnique<TestExecutionEngine>(
        *sequenceRepo_, *testResultRepo_, *deviceService_,
        TestStepFactory::CreateDefault(), eventBus_, *auditService_,
        *threadPool_, &AsyncLogger::Instance());
    auto seqSeedRes = testEngine_->SeedDemoSequencesIfEmpty();
    if (seqSeedRes.IsError()) {
        return seqSeedRes;
    }

    reportingService_ = MakeUnique<ReportingService>(
        *telemetryRepo_, *alarmRepo_, *testResultRepo_, *auditService_);

    initialized_ = true;
    return Result<void>::Ok();
}

void AppBootstrap::StartBackgroundWorkers() {
    if (!initialized_ || workersStarted_) {
        return;
    }
    alarmService_->StartListening();
    batchWriter_->Start();
    deviceService_->ConnectAllEnabled();
    monitoring_->Start();
    workersStarted_ = true;
}

void AppBootstrap::Shutdown() noexcept {
    if (!initialized_) {
        return;
    }
    // Strict reverse shutdown order guarantees zero use-after-free across threads.
    if (monitoring_) monitoring_->Stop();
    if (threadPool_) threadPool_->Shutdown();
    if (batchWriter_) batchWriter_->Stop();
    if (alarmService_) alarmService_->StopListening();
    if (deviceService_) deviceService_->DisconnectAll();

    testEngine_.reset();
    reportingService_.reset();
    monitoring_.reset();
    alarmService_.reset();
    deviceService_.reset();
    configService_.reset();
    authService_.reset();
    auditService_.reset();

    threadPool_.reset();
    batchWriter_.reset();
    deviceFactory_.reset();

    auditRepo_.reset();
    configRepo_.reset();
    userRepo_.reset();
    testResultRepo_.reset();
    sequenceRepo_.reset();
    alarmRepo_.reset();
    telemetryRepo_.reset();
    deviceRepo_.reset();

    db_.Close();
    AsyncLogger::Instance().Log(LogLevel::Info, "Bootstrap", "IDMS shutdown complete.");
    AsyncLogger::Instance().Flush();
    AsyncLogger::Instance().Shutdown();

    workersStarted_ = false;
    initialized_ = false;
}

}  // namespace ui
}  // namespace idms
