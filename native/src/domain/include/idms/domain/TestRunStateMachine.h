#ifndef IDMS_DOMAIN_TEST_RUN_STATE_MACHINE_H_
#define IDMS_DOMAIN_TEST_RUN_STATE_MACHINE_H_

#include <memory>

#include "idms/core/Compat.h"
#include "idms/core/Error.h"
#include "idms/domain/Entities.h"

namespace idms {
namespace domain {

enum class TestRunEvent {
    Enqueue = 0,
    Start = 1,
    Pause = 2,
    Resume = 3,
    AbortRequested = 4,
    Succeed = 5,
    Fail = 6,
    AbortCompleted = 7,
    Reset = 8
};

const char* TestRunEventToString(TestRunEvent event) noexcept;

class ITestRunState {
public:
    virtual ~ITestRunState() = default;

    virtual TestRunStatus GetStatus() const noexcept = 0;
    virtual bool IsTerminal() const noexcept = 0;
    virtual bool IsActive() const noexcept = 0;
    virtual idms::core::Result<TestRunStatus> Transition(TestRunEvent event) const = 0;
};

class TestRunStateMachine : public idms::core::NonCopyable {
public:
    explicit TestRunStateMachine(TestRunStatus initial = TestRunStatus::Idle);

    TestRunStateMachine(TestRunStateMachine&& other) noexcept = default;
    TestRunStateMachine& operator=(TestRunStateMachine&& other) noexcept = default;

    TestRunStatus GetStatus() const noexcept;
    bool IsTerminal() const noexcept;
    bool IsActive() const noexcept;

    idms::core::Result<TestRunStatus> ApplyEvent(TestRunEvent event);
    void ForceReset(TestRunStatus status = TestRunStatus::Idle);

private:
    static std::unique_ptr<ITestRunState> CreateState(TestRunStatus status);
    std::unique_ptr<ITestRunState> current_;
};

}  // namespace domain
}  // namespace idms

#endif  // IDMS_DOMAIN_TEST_RUN_STATE_MACHINE_H_
