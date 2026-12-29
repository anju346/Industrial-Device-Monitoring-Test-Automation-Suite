#include "idms/domain/TestRunStateMachine.h"

#include <string>

namespace idms {
namespace domain {

using idms::core::ErrorCode;
using idms::core::MakeUnique;
using idms::core::Result;

const char* TestRunEventToString(TestRunEvent event) noexcept {
    switch (event) {
        case TestRunEvent::Enqueue:        return "ENQUEUE";
        case TestRunEvent::Start:          return "START";
        case TestRunEvent::Pause:          return "PAUSE";
        case TestRunEvent::Resume:         return "RESUME";
        case TestRunEvent::AbortRequested: return "ABORT_REQUESTED";
        case TestRunEvent::Succeed:        return "SUCCEED";
        case TestRunEvent::Fail:           return "FAIL";
        case TestRunEvent::AbortCompleted: return "ABORT_COMPLETED";
        case TestRunEvent::Reset:          return "RESET";
        default:                           return "UNKNOWN";
    }
}

namespace {

Result<TestRunStatus> IllegalTestTransition(TestRunStatus from, TestRunEvent event) {
    std::string msg("Illegal test run state transition from ");
    msg.append(TestRunStatusToString(from));
    msg.append(" on event ");
    msg.append(TestRunEventToString(event));
    return Result<TestRunStatus>::Err(ErrorCode::InvalidState, msg);
}

class IdleRunState : public ITestRunState {
public:
    TestRunStatus GetStatus() const noexcept override { return TestRunStatus::Idle; }
    bool IsTerminal() const noexcept override { return false; }
    bool IsActive() const noexcept override { return false; }
    Result<TestRunStatus> Transition(TestRunEvent event) const override {
        if (event == TestRunEvent::Enqueue) {
            return Result<TestRunStatus>::Ok(TestRunStatus::Queued);
        }
        return IllegalTestTransition(GetStatus(), event);
    }
};

class QueuedRunState : public ITestRunState {
public:
    TestRunStatus GetStatus() const noexcept override { return TestRunStatus::Queued; }
    bool IsTerminal() const noexcept override { return false; }
    bool IsActive() const noexcept override { return true; }
    Result<TestRunStatus> Transition(TestRunEvent event) const override {
        switch (event) {
            case TestRunEvent::Start:          return Result<TestRunStatus>::Ok(TestRunStatus::Running);
            case TestRunEvent::AbortRequested: return Result<TestRunStatus>::Ok(TestRunStatus::Aborted);
            default: return IllegalTestTransition(GetStatus(), event);
        }
    }
};

class RunningRunState : public ITestRunState {
public:
    TestRunStatus GetStatus() const noexcept override { return TestRunStatus::Running; }
    bool IsTerminal() const noexcept override { return false; }
    bool IsActive() const noexcept override { return true; }
    Result<TestRunStatus> Transition(TestRunEvent event) const override {
        switch (event) {
            case TestRunEvent::Pause:          return Result<TestRunStatus>::Ok(TestRunStatus::Paused);
            case TestRunEvent::AbortRequested: return Result<TestRunStatus>::Ok(TestRunStatus::Aborting);
            case TestRunEvent::Succeed:        return Result<TestRunStatus>::Ok(TestRunStatus::Passed);
            case TestRunEvent::Fail:           return Result<TestRunStatus>::Ok(TestRunStatus::Failed);
            default: return IllegalTestTransition(GetStatus(), event);
        }
    }
};

class PausedRunState : public ITestRunState {
public:
    TestRunStatus GetStatus() const noexcept override { return TestRunStatus::Paused; }
    bool IsTerminal() const noexcept override { return false; }
    bool IsActive() const noexcept override { return true; }
    Result<TestRunStatus> Transition(TestRunEvent event) const override {
        switch (event) {
            case TestRunEvent::Resume:         return Result<TestRunStatus>::Ok(TestRunStatus::Running);
            case TestRunEvent::AbortRequested: return Result<TestRunStatus>::Ok(TestRunStatus::Aborting);
            default: return IllegalTestTransition(GetStatus(), event);
        }
    }
};

class AbortingRunState : public ITestRunState {
public:
    TestRunStatus GetStatus() const noexcept override { return TestRunStatus::Aborting; }
    bool IsTerminal() const noexcept override { return false; }
    bool IsActive() const noexcept override { return true; }
    Result<TestRunStatus> Transition(TestRunEvent event) const override {
        if (event == TestRunEvent::AbortCompleted) {
            return Result<TestRunStatus>::Ok(TestRunStatus::Aborted);
        }
        return IllegalTestTransition(GetStatus(), event);
    }
};

class TerminalRunState : public ITestRunState {
public:
    explicit TerminalRunState(TestRunStatus status) : status_(status) {}
    TestRunStatus GetStatus() const noexcept override { return status_; }
    bool IsTerminal() const noexcept override { return true; }
    bool IsActive() const noexcept override { return false; }
    Result<TestRunStatus> Transition(TestRunEvent event) const override {
        if (event == TestRunEvent::Reset) {
            return Result<TestRunStatus>::Ok(TestRunStatus::Idle);
        }
        return IllegalTestTransition(GetStatus(), event);
    }

private:
    TestRunStatus status_;
};

}  // namespace

TestRunStateMachine::TestRunStateMachine(TestRunStatus initial)
    : current_(CreateState(initial)) {}

TestRunStatus TestRunStateMachine::GetStatus() const noexcept {
    return current_->GetStatus();
}

bool TestRunStateMachine::IsTerminal() const noexcept {
    return current_->IsTerminal();
}

bool TestRunStateMachine::IsActive() const noexcept {
    return current_->IsActive();
}

Result<TestRunStatus> TestRunStateMachine::ApplyEvent(TestRunEvent event) {
    Result<TestRunStatus> next = current_->Transition(event);
    if (next.IsError()) {
        return next;
    }
    const TestRunStatus nextStatus = next.Value();
    if (nextStatus != current_->GetStatus()) {
        current_ = CreateState(nextStatus);
    }
    return Result<TestRunStatus>::Ok(nextStatus);
}

void TestRunStateMachine::ForceReset(TestRunStatus status) {
    current_ = CreateState(status);
}

std::unique_ptr<ITestRunState> TestRunStateMachine::CreateState(TestRunStatus status) {
    switch (status) {
        case TestRunStatus::Idle:     return MakeUnique<IdleRunState>();
        case TestRunStatus::Queued:   return MakeUnique<QueuedRunState>();
        case TestRunStatus::Running:  return MakeUnique<RunningRunState>();
        case TestRunStatus::Paused:   return MakeUnique<PausedRunState>();
        case TestRunStatus::Aborting: return MakeUnique<AbortingRunState>();
        case TestRunStatus::Passed:   return MakeUnique<TerminalRunState>(TestRunStatus::Passed);
        case TestRunStatus::Failed:   return MakeUnique<TerminalRunState>(TestRunStatus::Failed);
        case TestRunStatus::Aborted:  return MakeUnique<TerminalRunState>(TestRunStatus::Aborted);
        default:                      return MakeUnique<IdleRunState>();
    }
}

}  // namespace domain
}  // namespace idms
