#include "idms/app/TestExecutionEngine.h"

#include <chrono>
#include <memory>

#include "idms/app/AuthService.h"
#include "idms/core/TimeUtils.h"

namespace idms {
namespace app {

using idms::core::CorrelationIdGenerator;
using idms::core::ErrorCode;
using idms::core::LogLevel;
using idms::core::NowEpochMs;
using idms::core::Result;
using namespace idms::domain;
using namespace idms::domain::Permissions;

class TestExecutionEngine::EngineExecutionContext : public ITestExecutionContext {
public:
    EngineExecutionContext(TestExecutionEngine& engine,
                           std::string deviceId,
                           std::string runId,
                           std::string correlationId)
        : engine_(engine),
          deviceId_(std::move(deviceId)),
          runId_(std::move(runId)),
          correlationId_(std::move(correlationId)) {}

    const std::string& GetDeviceId() const noexcept override { return deviceId_; }
    const std::string& GetRunId() const noexcept override { return runId_; }
    const std::string& GetCorrelationId() const noexcept override { return correlationId_; }

    Result<double> ReadMetric(const std::string& metricKey) override {
        auto pollRes = engine_.deviceService_.PollOnce(deviceId_);
        if (pollRes.IsError()) {
            return Result<double>::Err(pollRes.GetError());
        }
        const std::vector<TelemetrySample>& samples = pollRes.Value();
        for (std::size_t i = 0U; i < samples.size(); ++i) {
            if (samples[i].metricKey == metricKey) {
                return Result<double>::Ok(samples[i].value);
            }
        }
        return Result<double>::Err(ErrorCode::NotFound,
                                   "Metric not present in device frame: " + metricKey,
                                   deviceId_);
    }

    Result<void> WriteSetpoint(const std::string& metricKey, double value) override {
        return engine_.deviceService_.WriteSetpoint(deviceId_, metricKey, value);
    }

    Result<void> PowerCycleDevice() override {
        return engine_.deviceService_.PowerCycle(deviceId_);
    }

    bool CancellableWait(int durationMs) override {
        if (durationMs <= 0) {
            return !IsAbortRequested();
        }
        const std::chrono::steady_clock::time_point deadline =
            std::chrono::steady_clock::now() + std::chrono::milliseconds(durationMs);

        while (true) {
            if (IsAbortRequested()) {
                return false;
            }
            if (!engine_.WaitIfPausedOrAborted()) {
                return false;
            }
            const auto now = std::chrono::steady_clock::now();
            if (now >= deadline) {
                return true;
            }
            std::unique_lock<std::mutex> lock(engine_.mutex_);
            engine_.controlCv_.wait_until(lock, deadline, [this]() {
                return engine_.abortRequested_.load(std::memory_order_acquire) ||
                       engine_.paused_.load(std::memory_order_acquire);
            });
        }
    }

    bool IsAbortRequested() const noexcept override {
        return engine_.abortRequested_.load(std::memory_order_acquire);
    }

private:
    TestExecutionEngine& engine_;
    std::string deviceId_;
    std::string runId_;
    std::string correlationId_;
};

namespace {

TestStepDef MakeStep(int order,
                     const std::string& name,
                     const std::string& cmdType,
                     const std::string& paramsJson,
                     int timeoutMs = 5000,
                     int retryCount = 0) {
    TestStepDef s;
    s.stepOrder = order;
    s.stepName = name;
    s.commandType = cmdType;
    s.paramsJson = paramsJson;
    s.timeoutMs = timeoutMs;
    s.retryCount = retryCount;
    return s;
}

}  // namespace

TestExecutionEngine::TestExecutionEngine(ITestSequenceRepository& seqRepo,
                                         ITestResultRepository& resultRepo,
                                         DeviceManagementService& deviceService,
                                         TestStepFactory stepFactory,
                                         EventBus& eventBus,
                                         AuditTrailService& auditService,
                                         idms::core::ThreadPool& threadPool,
                                         idms::core::ILogger* logger)
    : seqRepo_(seqRepo),
      resultRepo_(resultRepo),
      deviceService_(deviceService),
      stepFactory_(std::move(stepFactory)),
      eventBus_(eventBus),
      auditService_(auditService),
      threadPool_(threadPool),
      logger_(logger),
      stateMachine_(TestRunStatus::Idle),
      abortRequested_(false),
      paused_(false) {}

Result<void> TestExecutionEngine::SeedDemoSequencesIfEmpty() {
    auto existing = seqRepo_.FindAll();
    if (existing.IsError()) {
        return Result<void>::Err(existing.GetError());
    }
    if (!existing.Value().empty()) {
        return Result<void>::Ok();
    }

    TestSequence thermal;
    thermal.sequenceId = "SEQ-THERMAL-01";
    thermal.name = "Thermal Chamber Ramp Validation";
    thermal.description = "Ramps chamber setpoint, stabilizes, verifies temperature band, and restores nominal.";
    thermal.deviceProtocol = ProtocolType::AnalogPlc;
    thermal.stopOnFail = true;
    thermal.steps.push_back(MakeStep(1, "Set Initial Temp 55C", "SET_SETPOINT",
                                     "{\"metric\":\"temperature_c\",\"value\":55.0}"));
    thermal.steps.push_back(MakeStep(2, "Ramp Temp 55->70C", "RAMP_SWEEP",
                                     "{\"metric\":\"temperature_c\",\"start\":55.0,\"end\":70.0,\"steps\":4,\"stepDelayMs\":100}"));
    thermal.steps.push_back(MakeStep(3, "Stabilize Dwell", "WAIT_DELAY", "{\"ms\":250}"));
    thermal.steps.push_back(MakeStep(4, "Verify Chamber Range", "READ_ASSERT",
                                     "{\"metric\":\"temperature_c\",\"min\":45.0,\"max\":95.0}", 5000, 1));
    thermal.steps.push_back(MakeStep(5, "Restore Nominal 55C", "SET_SETPOINT",
                                     "{\"metric\":\"temperature_c\",\"value\":55.0}"));

    TestSequence spindle;
    spindle.sequenceId = "SEQ-CNC-01";
    spindle.name = "Spindle Overspeed Safety Check";
    spindle.description = "Steps spindle RPM, validates vibration limits, and performs clean power-cycle reset.";
    spindle.deviceProtocol = ProtocolType::ModbusTcp;
    spindle.stopOnFail = true;
    spindle.steps.push_back(MakeStep(1, "Command 7500 RPM", "SET_SETPOINT",
                                     "{\"metric\":\"rpm\",\"value\":7500.0}"));
    spindle.steps.push_back(MakeStep(2, "Settle Spindle", "WAIT_DELAY", "{\"ms\":200}"));
    spindle.steps.push_back(MakeStep(3, "Assert Vibration Nominal", "READ_ASSERT",
                                     "{\"metric\":\"vibration_g\",\"min\":0.0,\"max\":2.5}"));
    spindle.steps.push_back(MakeStep(4, "Reset Controller", "POWER_CYCLE", "{\"settleMs\":150}"));

    TestSequence psu;
    psu.sequenceId = "SEQ-PSU-01";
    psu.name = "PSU Load Regulation Test";
    psu.description = "Verifies DC output voltage stays within tolerance after setpoint command.";
    psu.deviceProtocol = ProtocolType::ScpiTcp;
    psu.stopOnFail = true;
    psu.steps.push_back(MakeStep(1, "Set Output 24V", "SET_SETPOINT",
                                 "{\"metric\":\"voltage_v\",\"value\":24.0}"));
    psu.steps.push_back(MakeStep(2, "Dwell 150ms", "WAIT_DELAY", "{\"ms\":150}"));
    psu.steps.push_back(MakeStep(3, "Assert 24V Band", "READ_ASSERT",
                                 "{\"metric\":\"voltage_v\",\"min\":20.0,\"max\":28.0}", 5000, 1));

    const TestSequence list[] = { thermal, spindle, psu };
    for (std::size_t i = 0U; i < sizeof(list) / sizeof(list[0]); ++i) {
        auto res = seqRepo_.SaveSequence(list[i]);
        if (res.IsError()) {
            return res;
        }
    }
    return Result<void>::Ok();
}

Result<void> TestExecutionEngine::SaveSequence(const AuthService& auth,
                                               const TestSequence& seq) {
    auto perm = auth.RequirePermission(kTestEdit);
    if (perm.IsError()) {
        return perm;
    }
    auto res = seqRepo_.SaveSequence(seq);
    if (res.IsOk()) {
        const AuthSession s = auth.GetCurrentSession();
        auditService_.Record(s.userId, s.username, "TEST", "SAVE_SEQUENCE", seq.sequenceId);
    }
    return res;
}

Result<void> TestExecutionEngine::DeleteSequence(const AuthService& auth,
                                                 const std::string& sequenceId) {
    auto perm = auth.RequirePermission(kTestEdit);
    if (perm.IsError()) {
        return perm;
    }
    auto res = seqRepo_.DeleteSequence(sequenceId);
    if (res.IsOk()) {
        const AuthSession s = auth.GetCurrentSession();
        auditService_.Record(s.userId, s.username, "TEST", "DELETE_SEQUENCE", sequenceId);
    }
    return res;
}

Result<std::vector<TestSequence>> TestExecutionEngine::ListSequences() const {
    return seqRepo_.FindAll();
}

Result<std::string> TestExecutionEngine::StartRun(const AuthService& auth,
                                                  const std::string& sequenceId,
                                                  const std::string& deviceId) {
    auto perm = auth.RequirePermission(kTestRun);
    if (perm.IsError()) {
        return Result<std::string>::Err(perm.GetError());
    }

    auto seqRes = seqRepo_.FindById(sequenceId);
    if (seqRes.IsError()) {
        return Result<std::string>::Err(seqRes.GetError());
    }
    auto devSnapRes = deviceService_.GetSnapshot(deviceId);
    if (devSnapRes.IsError()) {
        return Result<std::string>::Err(devSnapRes.GetError());
    }
    if (!devSnapRes.Value().canRunTests) {
        return Result<std::string>::Err(
            ErrorCode::InvalidState,
            "Target device cannot run tests in state " +
                std::string(DeviceStatusToString(devSnapRes.Value().status)),
            deviceId);
    }

    const TestSequence sequence = seqRes.TakeValue();
    const AuthSession session = auth.GetCurrentSession();
    const std::string runId = CorrelationIdGenerator::Next("RUN");
    const std::string corrId = CorrelationIdGenerator::Next("CID");

    ActiveRunSnapshot snap;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stateMachine_.IsTerminal()) {
            stateMachine_.ApplyEvent(TestRunEvent::Reset);
        }
        auto tr = stateMachine_.ApplyEvent(TestRunEvent::Enqueue);
        if (tr.IsError()) {
            return Result<std::string>::Err(
                ErrorCode::InvalidState,
                "Another test run is already active.");
        }
        abortRequested_.store(false, std::memory_order_release);
        paused_.store(false, std::memory_order_release);

        snap.hasRun = true;
        snap.runId = runId;
        snap.sequenceId = sequence.sequenceId;
        snap.sequenceName = sequence.name;
        snap.deviceId = deviceId;
        snap.status = TestRunStatus::Queued;
        snap.totalSteps = static_cast<int>(sequence.steps.size());
        snap.correlationId = corrId;
        snap.summary = "Queued";
        activeSnapshot_ = snap;
    }

    TestRun run;
    run.runId = runId;
    run.sequenceId = sequence.sequenceId;
    run.deviceId = deviceId;
    run.triggeredByUserId = session.userId;
    run.status = TestRunStatus::Queued;
    run.startedAtMs = NowEpochMs();
    run.correlationId = corrId;
    run.summaryText = "Queued";

    auto createRes = resultRepo_.CreateRun(run);
    if (createRes.IsError()) {
        std::lock_guard<std::mutex> lock(mutex_);
        stateMachine_.ForceReset(TestRunStatus::Idle);
        activeSnapshot_ = ActiveRunSnapshot();
        return Result<std::string>::Err(createRes.GetError());
    }

    auditService_.Record(session.userId, session.username, "TEST", "RUN_STARTED",
                         runId, "{\"sequence\":\"" + sequence.sequenceId + "\"}", corrId);
    EmitRunSnapshot(snap);

    const std::string opName = session.username;
    const bool queued = threadPool_.TryEnqueue([this, sequence, run, opName]() {
        ExecuteSequenceJob(sequence, run, opName);
    });
    if (!queued) {
        std::lock_guard<std::mutex> lock(mutex_);
        stateMachine_.ForceReset(TestRunStatus::Idle);
        return Result<std::string>::Err(ErrorCode::QueueClosed, "ThreadPool rejected test job.");
    }
    return Result<std::string>::Ok(runId);
}

Result<void> TestExecutionEngine::PauseRun(const AuthService& auth) {
    auto perm = auth.RequirePermission(kTestRun);
    if (perm.IsError()) {
        return perm;
    }
    ActiveRunSnapshot snap;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto tr = stateMachine_.ApplyEvent(TestRunEvent::Pause);
        if (tr.IsError()) {
            return Result<void>::Err(tr.GetError());
        }
        paused_.store(true, std::memory_order_release);
        activeSnapshot_.status = TestRunStatus::Paused;
        activeSnapshot_.summary = "Paused by operator";
        snap = activeSnapshot_;
    }
    resultRepo_.UpdateRunStatus(snap.runId, TestRunStatus::Paused, 0, snap.summary);
    EmitRunSnapshot(snap);
    return Result<void>::Ok();
}

Result<void> TestExecutionEngine::ResumeRun(const AuthService& auth) {
    auto perm = auth.RequirePermission(kTestRun);
    if (perm.IsError()) {
        return perm;
    }
    ActiveRunSnapshot snap;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto tr = stateMachine_.ApplyEvent(TestRunEvent::Resume);
        if (tr.IsError()) {
            return Result<void>::Err(tr.GetError());
        }
        paused_.store(false, std::memory_order_release);
        activeSnapshot_.status = TestRunStatus::Running;
        activeSnapshot_.summary = "Running";
        snap = activeSnapshot_;
    }
    controlCv_.notify_all();
    resultRepo_.UpdateRunStatus(snap.runId, TestRunStatus::Running, 0, snap.summary);
    EmitRunSnapshot(snap);
    return Result<void>::Ok();
}

Result<void> TestExecutionEngine::AbortRun(const AuthService& auth) {
    auto perm = auth.RequirePermission(kTestRun);
    if (perm.IsError()) {
        return perm;
    }
    ActiveRunSnapshot snap;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto tr = stateMachine_.ApplyEvent(TestRunEvent::AbortRequested);
        if (tr.IsError()) {
            return Result<void>::Err(tr.GetError());
        }
        abortRequested_.store(true, std::memory_order_release);
        paused_.store(false, std::memory_order_release);
        activeSnapshot_.status = tr.Value();
        activeSnapshot_.summary = "Abort requested";
        snap = activeSnapshot_;
    }
    controlCv_.notify_all();
    EmitRunSnapshot(snap);
    return Result<void>::Ok();
}

ActiveRunSnapshot TestExecutionEngine::GetActiveRunSnapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return activeSnapshot_;
}

Result<std::vector<TestRun>> TestExecutionEngine::GetRecentRuns(
    const std::string& deviceIdFilter,
    std::size_t limit) const {
    return resultRepo_.FindRecentRuns(deviceIdFilter, limit);
}

Result<std::vector<TestStepResult>> TestExecutionEngine::GetStepResults(
    const std::string& runId) const {
    return resultRepo_.FindStepResults(runId);
}

bool TestExecutionEngine::WaitIfPausedOrAborted() {
    std::unique_lock<std::mutex> lock(mutex_);
    controlCv_.wait(lock, [this]() {
        return !paused_.load(std::memory_order_acquire) ||
               abortRequested_.load(std::memory_order_acquire);
    });
    return !abortRequested_.load(std::memory_order_acquire);
}

void TestExecutionEngine::RollbackExecuted(
    std::vector<std::unique_ptr<ITestStepCommand>>& executed,
    EngineExecutionContext& ctx) {
    for (std::size_t i = executed.size(); i > 0U; --i) {
        auto rb = executed[i - 1U]->Rollback(ctx);
        if (rb.IsError() && logger_ != nullptr) {
            logger_->Log(LogLevel::Warning, "TestEngine",
                         "Rollback failed for step '" + executed[i - 1U]->Describe() +
                             "': " + rb.GetError().Format(),
                         ctx.GetCorrelationId());
        }
    }
}

void TestExecutionEngine::EmitRunSnapshot(const ActiveRunSnapshot& snap) {
    auto payload = std::make_shared<ActiveRunSnapshot>(snap);
    eventBus_.Publish(DomainEvent::Create(
        DomainEventType::TestRunUpdated, payload, NowEpochMs(), snap.correlationId));
}

void TestExecutionEngine::ExecuteSequenceJob(TestSequence sequence,
                                             TestRun run,
                                             std::string operatorUsername) {
    ActiveRunSnapshot snap;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (abortRequested_.load(std::memory_order_acquire)) {
            stateMachine_.ForceReset(TestRunStatus::Aborted);
            activeSnapshot_.status = TestRunStatus::Aborted;
            activeSnapshot_.summary = "Aborted before start";
            snap = activeSnapshot_;
        } else {
            stateMachine_.ApplyEvent(TestRunEvent::Start);
            activeSnapshot_.status = TestRunStatus::Running;
            activeSnapshot_.summary = "Running";
            snap = activeSnapshot_;
        }
    }
    if (snap.status == TestRunStatus::Aborted) {
        resultRepo_.UpdateRunStatus(run.runId, TestRunStatus::Aborted, NowEpochMs(), snap.summary);
        EmitRunSnapshot(snap);
        return;
    }

    resultRepo_.UpdateRunStatus(run.runId, TestRunStatus::Running, 0, "Running");
    EmitRunSnapshot(snap);

    EngineExecutionContext ctx(*this, run.deviceId, run.runId, run.correlationId);
    std::vector<std::unique_ptr<ITestStepCommand>> executedCommands;
    bool anyFailed = false;
    bool aborted = false;

    for (std::size_t i = 0U; i < sequence.steps.size(); ++i) {
        if (!WaitIfPausedOrAborted()) {
            aborted = true;
            break;
        }

        const TestStepDef& stepDef = sequence.steps[i];
        {
            std::lock_guard<std::mutex> lock(mutex_);
            activeSnapshot_.currentStepIndex = static_cast<int>(i + 1U);
            snap = activeSnapshot_;
        }
        EmitRunSnapshot(snap);

        TestStepOutcome outcome;
        std::unique_ptr<ITestStepCommand> cmd;
        auto createRes = stepFactory_.Create(stepDef);
        if (createRes.IsError()) {
            outcome.passed = false;
            outcome.errorMessage = createRes.GetError().Format();
        } else {
            cmd = createRes.TakeValue();
            const int attempts = 1 + (stepDef.retryCount > 0 ? stepDef.retryCount : 0);
            for (int attempt = 0; attempt < attempts; ++attempt) {
                outcome = cmd->Execute(ctx);
                if (outcome.passed || abortRequested_.load(std::memory_order_acquire)) {
                    break;
                }
            }
            executedCommands.push_back(std::move(cmd));
        }

        TestStepResult stepResult;
        stepResult.runId = run.runId;
        stepResult.stepId = stepDef.stepId;
        stepResult.stepOrder = stepDef.stepOrder;
        stepResult.stepName = stepDef.stepName;
        stepResult.passed = outcome.passed;
        stepResult.measuredVal = outcome.measuredValue;
        stepResult.expectedExpr = outcome.expectedExpression;
        stepResult.durationMs = outcome.durationMs;
        stepResult.errorMessage = outcome.errorMessage;
        stepResult.executedAtMs = NowEpochMs();
        resultRepo_.SaveStepResult(stepResult);

        auto stepPayload = std::make_shared<TestStepResult>(stepResult);
        eventBus_.Publish(DomainEvent::Create(
            DomainEventType::TestStepCompleted, stepPayload, stepResult.executedAtMs, run.correlationId));

        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (outcome.passed) {
                ++activeSnapshot_.passedSteps;
            } else {
                ++activeSnapshot_.failedSteps;
            }
            snap = activeSnapshot_;
        }

        if (abortRequested_.load(std::memory_order_acquire)) {
            aborted = true;
            break;
        }
        if (!outcome.passed) {
            anyFailed = true;
            if (sequence.stopOnFail) {
                break;
            }
        }
    }

    if (aborted || anyFailed) {
        RollbackExecuted(executedCommands, ctx);
    }

    TestRunStatus finalStatus = TestRunStatus::Passed;
    std::string summary;
    if (aborted) {
        finalStatus = TestRunStatus::Aborted;
        summary = "Aborted; executed steps rolled back.";
    } else if (anyFailed) {
        finalStatus = TestRunStatus::Failed;
        summary = "Failed; " + std::to_string(snap.failedSteps) + " step(s) failed.";
    } else {
        finalStatus = TestRunStatus::Passed;
        summary = "Passed " + std::to_string(snap.passedSteps) + "/" +
                  std::to_string(snap.totalSteps) + " step(s).";
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (aborted) {
            if (stateMachine_.GetStatus() != TestRunStatus::Aborting) {
                stateMachine_.ApplyEvent(TestRunEvent::AbortRequested);
            }
            stateMachine_.ApplyEvent(TestRunEvent::AbortCompleted);
        } else if (anyFailed) {
            stateMachine_.ApplyEvent(TestRunEvent::Fail);
        } else {
            stateMachine_.ApplyEvent(TestRunEvent::Succeed);
        }
        activeSnapshot_.status = finalStatus;
        activeSnapshot_.summary = summary;
        snap = activeSnapshot_;
    }

    resultRepo_.UpdateRunStatus(run.runId, finalStatus, NowEpochMs(), summary);
    auditService_.Record(run.triggeredByUserId, operatorUsername, "TEST", "RUN_FINISHED",
                         run.runId, "{\"status\":\"" + std::string(TestRunStatusToString(finalStatus)) + "\"}",
                         run.correlationId);
    EmitRunSnapshot(snap);
}

}  // namespace app
}  // namespace idms
