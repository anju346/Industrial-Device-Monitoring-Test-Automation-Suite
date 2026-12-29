#ifndef IDMS_APP_TEST_STEP_COMMANDS_H_
#define IDMS_APP_TEST_STEP_COMMANDS_H_

#include <functional>
#include <map>
#include <memory>
#include <string>

#include "idms/core/Error.h"
#include "idms/domain/Entities.h"
#include "idms/domain/ICommand.h"

namespace idms {
namespace app {

// 5 Concrete Command Pattern implementations for automated test execution:
//   - SetSetpointCommand ("SET_SETPOINT")
//   - WaitDelayCommand   ("WAIT_DELAY")
//   - ReadAssertCommand  ("READ_ASSERT")
//   - RampSweepCommand   ("RAMP_SWEEP")
//   - PowerCycleCommand  ("POWER_CYCLE")

class SetSetpointCommand : public idms::domain::ITestStepCommand {
public:
    SetSetpointCommand(std::string metricKey, double targetValue);

    idms::core::Result<void> Validate() const override;
    idms::domain::TestStepOutcome Execute(idms::domain::ITestExecutionContext& ctx) override;
    idms::core::Result<void> Rollback(idms::domain::ITestExecutionContext& ctx) override;
    std::string Describe() const override;
    const char* GetTypeName() const noexcept override { return "SET_SETPOINT"; }

private:
    std::string metricKey_;
    double targetValue_;
    bool hasPrevious_;
    double previousValue_;
};

class WaitDelayCommand : public idms::domain::ITestStepCommand {
public:
    explicit WaitDelayCommand(int delayMs);

    idms::core::Result<void> Validate() const override;
    idms::domain::TestStepOutcome Execute(idms::domain::ITestExecutionContext& ctx) override;
    idms::core::Result<void> Rollback(idms::domain::ITestExecutionContext& ctx) override;
    std::string Describe() const override;
    const char* GetTypeName() const noexcept override { return "WAIT_DELAY"; }

private:
    int delayMs_;
};

class ReadAssertCommand : public idms::domain::ITestStepCommand {
public:
    ReadAssertCommand(std::string metricKey, double minExpected, double maxExpected);

    idms::core::Result<void> Validate() const override;
    idms::domain::TestStepOutcome Execute(idms::domain::ITestExecutionContext& ctx) override;
    idms::core::Result<void> Rollback(idms::domain::ITestExecutionContext& ctx) override;
    std::string Describe() const override;
    const char* GetTypeName() const noexcept override { return "READ_ASSERT"; }

private:
    std::string metricKey_;
    double minExpected_;
    double maxExpected_;
};

class RampSweepCommand : public idms::domain::ITestStepCommand {
public:
    RampSweepCommand(std::string metricKey,
                     double startValue,
                     double endValue,
                     int steps,
                     int stepDelayMs);

    idms::core::Result<void> Validate() const override;
    idms::domain::TestStepOutcome Execute(idms::domain::ITestExecutionContext& ctx) override;
    idms::core::Result<void> Rollback(idms::domain::ITestExecutionContext& ctx) override;
    std::string Describe() const override;
    const char* GetTypeName() const noexcept override { return "RAMP_SWEEP"; }

private:
    std::string metricKey_;
    double startValue_;
    double endValue_;
    int steps_;
    int stepDelayMs_;
};

class PowerCycleCommand : public idms::domain::ITestStepCommand {
public:
    explicit PowerCycleCommand(int settleMs = 300);

    idms::core::Result<void> Validate() const override;
    idms::domain::TestStepOutcome Execute(idms::domain::ITestExecutionContext& ctx) override;
    idms::core::Result<void> Rollback(idms::domain::ITestExecutionContext& ctx) override;
    std::string Describe() const override;
    const char* GetTypeName() const noexcept override { return "POWER_CYCLE"; }

private:
    int settleMs_;
};

// Factory Pattern mapping command_type -> concrete ITestStepCommand creator.
class TestStepFactory {
public:
    typedef std::function<std::unique_ptr<idms::domain::ITestStepCommand>(
        const idms::domain::TestStepDef&)> CreatorFn;

    TestStepFactory();

    void Register(const std::string& commandType, CreatorFn creator);
    idms::core::Result<std::unique_ptr<idms::domain::ITestStepCommand>> Create(
        const idms::domain::TestStepDef& stepDef) const;

    static TestStepFactory CreateDefault();

private:
    std::map<std::string, CreatorFn> creators_;
};

}  // namespace app
}  // namespace idms

#endif  // IDMS_APP_TEST_STEP_COMMANDS_H_
