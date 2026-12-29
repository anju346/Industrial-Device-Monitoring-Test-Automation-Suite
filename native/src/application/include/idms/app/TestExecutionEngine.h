#ifndef IDMS_APP_TEST_EXECUTION_ENGINE_H_
#define IDMS_APP_TEST_EXECUTION_ENGINE_H_

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "idms/app/AuditTrailService.h"
#include "idms/app/DeviceManagementService.h"
#include "idms/app/TestStepCommands.h"
#include "idms/core/Compat.h"
#include "idms/core/Error.h"
#include "idms/core/ILogger.h"
#include "idms/core/ThreadPool.h"
#include "idms/domain/DomainEvents.h"
#include "idms/domain/Entities.h"
#include "idms/domain/IRepositories.h"
#include "idms/domain/TestRunStateMachine.h"

namespace idms {
namespace app {

class AuthService;

struct ActiveRunSnapshot {
    bool hasRun;
    std::string runId;
    std::string sequenceId;
    std::string sequenceName;
    std::string deviceId;
    idms::domain::TestRunStatus status;
    int currentStepIndex;
    int totalSteps;
    int passedSteps;
    int failedSteps;
    std::string correlationId;
    std::string summary;

    ActiveRunSnapshot()
        : hasRun(false),
          status(idms::domain::TestRunStatus::Idle),
          currentStepIndex(0),
          totalSteps(0),
          passedSteps(0),
          failedSteps(0) {}
};

// Orchestrates automated test execution using Command, State, Factory, and
// Observer patterns over the managed ThreadPool with LIFO rollback safety.
class TestExecutionEngine : public idms::core::NonMovable {
public:
    TestExecutionEngine(idms::domain::ITestSequenceRepository& seqRepo,
                        idms::domain::ITestResultRepository& resultRepo,
                        DeviceManagementService& deviceService,
                        TestStepFactory stepFactory,
                        idms::domain::EventBus& eventBus,
                        AuditTrailService& auditService,
                        idms::core::ThreadPool& threadPool,
                        idms::core::ILogger* logger = nullptr);

    idms::core::Result<void> SeedDemoSequencesIfEmpty();

    idms::core::Result<void> SaveSequence(const AuthService& auth,
                                          const idms::domain::TestSequence& seq);
    idms::core::Result<void> DeleteSequence(const AuthService& auth,
                                            const std::string& sequenceId);
    idms::core::Result<std::vector<idms::domain::TestSequence>> ListSequences() const;

    idms::core::Result<std::string> StartRun(const AuthService& auth,
                                             const std::string& sequenceId,
                                             const std::string& deviceId);
    idms::core::Result<void> PauseRun(const AuthService& auth);
    idms::core::Result<void> ResumeRun(const AuthService& auth);
    idms::core::Result<void> AbortRun(const AuthService& auth);

    ActiveRunSnapshot GetActiveRunSnapshot() const;
    idms::core::Result<std::vector<idms::domain::TestRun>> GetRecentRuns(
        const std::string& deviceIdFilter = std::string(),
        std::size_t limit = 50U) const;
    idms::core::Result<std::vector<idms::domain::TestStepResult>> GetStepResults(
        const std::string& runId) const;

private:
    class EngineExecutionContext;

    void ExecuteSequenceJob(idms::domain::TestSequence sequence,
                            idms::domain::TestRun run,
                            std::string operatorUsername);
    bool WaitIfPausedOrAborted();
    void RollbackExecuted(std::vector<std::unique_ptr<idms::domain::ITestStepCommand>>& executed,
                          EngineExecutionContext& ctx);
    void EmitRunSnapshot(const ActiveRunSnapshot& snap);

    idms::domain::ITestSequenceRepository& seqRepo_;
    idms::domain::ITestResultRepository& resultRepo_;
    DeviceManagementService& deviceService_;
    TestStepFactory stepFactory_;
    idms::domain::EventBus& eventBus_;
    AuditTrailService& auditService_;
    idms::core::ThreadPool& threadPool_;
    idms::core::ILogger* logger_;

    mutable std::mutex mutex_;
    std::condition_variable controlCv_;
    idms::domain::TestRunStateMachine stateMachine_;
    ActiveRunSnapshot activeSnapshot_;
    std::atomic<bool> abortRequested_;
    std::atomic<bool> paused_;
};

}  // namespace app
}  // namespace idms

#endif  // IDMS_APP_TEST_EXECUTION_ENGINE_H_
