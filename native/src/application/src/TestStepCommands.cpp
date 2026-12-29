#include "idms/app/TestStepCommands.h"

#include <iomanip>
#include <sstream>

#include "idms/app/SimpleJsonParams.h"
#include "idms/core/Compat.h"
#include "idms/core/TimeUtils.h"

namespace idms {
namespace app {

using idms::core::ErrorCode;
using idms::core::MakeUnique;
using idms::core::NowEpochMs;
using idms::core::Result;
using idms::core::Unused;
using namespace idms::domain;

namespace {

std::string FormatDouble(double val) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(3) << val;
    return oss.str();
}

}  // namespace

// ---------------------------------------------------------------------------
// SetSetpointCommand
// ---------------------------------------------------------------------------
SetSetpointCommand::SetSetpointCommand(std::string metricKey, double targetValue)
    : metricKey_(std::move(metricKey)),
      targetValue_(targetValue),
      hasPrevious_(false),
      previousValue_(0.0) {}

Result<void> SetSetpointCommand::Validate() const {
    if (metricKey_.empty()) {
        return Result<void>::Err(ErrorCode::InvalidArgument, "SET_SETPOINT requires metric.");
    }
    return Result<void>::Ok();
}

TestStepOutcome SetSetpointCommand::Execute(ITestExecutionContext& ctx) {
    const std::int64_t t0 = NowEpochMs();
    TestStepOutcome out;
    out.expectedExpression = metricKey_ + " = " + FormatDouble(targetValue_);

    auto prev = ctx.ReadMetric(metricKey_);
    if (prev.IsOk()) {
        previousValue_ = prev.Value();
        hasPrevious_ = true;
    }

    auto writeRes = ctx.WriteSetpoint(metricKey_, targetValue_);
    out.durationMs = NowEpochMs() - t0;
    if (writeRes.IsError()) {
        out.passed = false;
        out.errorMessage = writeRes.GetError().message;
        return out;
    }
    out.passed = true;
    out.measuredValue = FormatDouble(targetValue_);
    return out;
}

Result<void> SetSetpointCommand::Rollback(ITestExecutionContext& ctx) {
    if (!hasPrevious_) {
        return Result<void>::Ok();
    }
    return ctx.WriteSetpoint(metricKey_, previousValue_);
}

std::string SetSetpointCommand::Describe() const {
    return "Set " + metricKey_ + " setpoint to " + FormatDouble(targetValue_);
}

// ---------------------------------------------------------------------------
// WaitDelayCommand
// ---------------------------------------------------------------------------
WaitDelayCommand::WaitDelayCommand(int delayMs) : delayMs_(delayMs) {}

Result<void> WaitDelayCommand::Validate() const {
    if (delayMs_ < 0 || delayMs_ > 600000) {
        return Result<void>::Err(ErrorCode::InvalidArgument, "WAIT_DELAY ms out of range.");
    }
    return Result<void>::Ok();
}

TestStepOutcome WaitDelayCommand::Execute(ITestExecutionContext& ctx) {
    const std::int64_t t0 = NowEpochMs();
    TestStepOutcome out;
    out.expectedExpression = "wait " + std::to_string(delayMs_) + " ms";
    const bool completed = ctx.CancellableWait(delayMs_);
    out.durationMs = NowEpochMs() - t0;
    out.measuredValue = std::to_string(out.durationMs) + " ms";
    out.passed = completed;
    if (!completed) {
        out.errorMessage = "Delay aborted by operator.";
    }
    return out;
}

Result<void> WaitDelayCommand::Rollback(ITestExecutionContext& ctx) {
    Unused(ctx);
    return Result<void>::Ok();
}

std::string WaitDelayCommand::Describe() const {
    return "Wait " + std::to_string(delayMs_) + " ms";
}

// ---------------------------------------------------------------------------
// ReadAssertCommand
// ---------------------------------------------------------------------------
ReadAssertCommand::ReadAssertCommand(std::string metricKey, double minExpected, double maxExpected)
    : metricKey_(std::move(metricKey)),
      minExpected_(minExpected),
      maxExpected_(maxExpected) {}

Result<void> ReadAssertCommand::Validate() const {
    if (metricKey_.empty()) {
        return Result<void>::Err(ErrorCode::InvalidArgument, "READ_ASSERT requires metric.");
    }
    if (minExpected_ > maxExpected_) {
        return Result<void>::Err(ErrorCode::InvalidArgument, "READ_ASSERT min > max.");
    }
    return Result<void>::Ok();
}

TestStepOutcome ReadAssertCommand::Execute(ITestExecutionContext& ctx) {
    const std::int64_t t0 = NowEpochMs();
    TestStepOutcome out;
    out.expectedExpression = metricKey_ + " in [" + FormatDouble(minExpected_) +
                             ", " + FormatDouble(maxExpected_) + "]";

    auto readRes = ctx.ReadMetric(metricKey_);
    out.durationMs = NowEpochMs() - t0;
    if (readRes.IsError()) {
        out.passed = false;
        out.errorMessage = readRes.GetError().message;
        return out;
    }

    const double val = readRes.Value();
    out.measuredValue = FormatDouble(val);
    out.passed = (val >= minExpected_ && val <= maxExpected_);
    if (!out.passed) {
        out.errorMessage = "Measured " + out.measuredValue + " outside expected range.";
    }
    return out;
}

Result<void> ReadAssertCommand::Rollback(ITestExecutionContext& ctx) {
    Unused(ctx);
    return Result<void>::Ok();
}

std::string ReadAssertCommand::Describe() const {
    return "Assert " + metricKey_ + " in [" + FormatDouble(minExpected_) +
           ", " + FormatDouble(maxExpected_) + "]";
}

// ---------------------------------------------------------------------------
// RampSweepCommand
// ---------------------------------------------------------------------------
RampSweepCommand::RampSweepCommand(std::string metricKey,
                                   double startValue,
                                   double endValue,
                                   int steps,
                                   int stepDelayMs)
    : metricKey_(std::move(metricKey)),
      startValue_(startValue),
      endValue_(endValue),
      steps_(steps),
      stepDelayMs_(stepDelayMs) {}

Result<void> RampSweepCommand::Validate() const {
    if (metricKey_.empty() || steps_ <= 0 || stepDelayMs_ < 0) {
        return Result<void>::Err(ErrorCode::InvalidArgument, "Invalid RAMP_SWEEP parameters.");
    }
    return Result<void>::Ok();
}

TestStepOutcome RampSweepCommand::Execute(ITestExecutionContext& ctx) {
    const std::int64_t t0 = NowEpochMs();
    TestStepOutcome out;
    out.expectedExpression = "ramp " + metricKey_ + " " + FormatDouble(startValue_) +
                             " -> " + FormatDouble(endValue_);

    double lastWritten = startValue_;
    for (int i = 1; i <= steps_; ++i) {
        if (ctx.IsAbortRequested()) {
            out.passed = false;
            out.errorMessage = "Ramp aborted.";
            break;
        }
        const double ratio = static_cast<double>(i) / static_cast<double>(steps_);
        lastWritten = startValue_ + (endValue_ - startValue_) * ratio;
        auto wr = ctx.WriteSetpoint(metricKey_, lastWritten);
        if (wr.IsError()) {
            out.passed = false;
            out.errorMessage = wr.GetError().message;
            out.durationMs = NowEpochMs() - t0;
            return out;
        }
        if (stepDelayMs_ > 0 && !ctx.CancellableWait(stepDelayMs_)) {
            out.passed = false;
            out.errorMessage = "Ramp aborted during wait.";
            break;
        }
    }

    out.durationMs = NowEpochMs() - t0;
    out.measuredValue = FormatDouble(lastWritten);
    if (out.errorMessage.empty()) {
        out.passed = true;
    }
    return out;
}

Result<void> RampSweepCommand::Rollback(ITestExecutionContext& ctx) {
    return ctx.WriteSetpoint(metricKey_, startValue_);
}

std::string RampSweepCommand::Describe() const {
    return "Ramp " + metricKey_ + " from " + FormatDouble(startValue_) +
           " to " + FormatDouble(endValue_) + " in " + std::to_string(steps_) + " steps";
}

// ---------------------------------------------------------------------------
// PowerCycleCommand
// ---------------------------------------------------------------------------
PowerCycleCommand::PowerCycleCommand(int settleMs) : settleMs_(settleMs) {}

Result<void> PowerCycleCommand::Validate() const {
    if (settleMs_ < 0 || settleMs_ > 60000) {
        return Result<void>::Err(ErrorCode::InvalidArgument, "POWER_CYCLE settleMs invalid.");
    }
    return Result<void>::Ok();
}

TestStepOutcome PowerCycleCommand::Execute(ITestExecutionContext& ctx) {
    const std::int64_t t0 = NowEpochMs();
    TestStepOutcome out;
    out.expectedExpression = "device power cycle & nominal recovery";
    auto res = ctx.PowerCycleDevice();
    if (res.IsError()) {
        out.passed = false;
        out.errorMessage = res.GetError().message;
        out.durationMs = NowEpochMs() - t0;
        return out;
    }
    const bool settled = (settleMs_ <= 0) ? true : ctx.CancellableWait(settleMs_);
    out.durationMs = NowEpochMs() - t0;
    out.passed = settled;
    out.measuredValue = settled ? "RESET_OK" : "ABORTED";
    if (!settled) {
        out.errorMessage = "Aborted while stabilizing after power cycle.";
    }
    return out;
}

Result<void> PowerCycleCommand::Rollback(ITestExecutionContext& ctx) {
    Unused(ctx);
    return Result<void>::Ok();
}

std::string PowerCycleCommand::Describe() const {
    return "Power-cycle device and settle " + std::to_string(settleMs_) + " ms";
}

// ---------------------------------------------------------------------------
// TestStepFactory
// ---------------------------------------------------------------------------
TestStepFactory::TestStepFactory() {}

void TestStepFactory::Register(const std::string& commandType, CreatorFn creator) {
    if (creator) {
        creators_[commandType] = std::move(creator);
    }
}

Result<std::unique_ptr<ITestStepCommand>> TestStepFactory::Create(const TestStepDef& stepDef) const {
    const auto it = creators_.find(stepDef.commandType);
    if (it == creators_.end()) {
        return Result<std::unique_ptr<ITestStepCommand>>::Err(
            ErrorCode::NotFound,
            "Unknown test step command type: " + stepDef.commandType,
            stepDef.stepName);
    }
    auto cmd = it->second(stepDef);
    auto valid = cmd->Validate();
    if (valid.IsError()) {
        return Result<std::unique_ptr<ITestStepCommand>>::Err(valid.GetError());
    }
    return Result<std::unique_ptr<ITestStepCommand>>::Ok(std::move(cmd));
}

TestStepFactory TestStepFactory::CreateDefault() {
    TestStepFactory factory;
    factory.Register("SET_SETPOINT", [](const TestStepDef& def) -> std::unique_ptr<ITestStepCommand> {
        return MakeUnique<SetSetpointCommand>(
            SimpleJsonParams::GetString(def.paramsJson, "metric"),
            SimpleJsonParams::GetDouble(def.paramsJson, "value", 0.0));
    });
    factory.Register("WAIT_DELAY", [](const TestStepDef& def) -> std::unique_ptr<ITestStepCommand> {
        return MakeUnique<WaitDelayCommand>(
            SimpleJsonParams::GetInt(def.paramsJson, "ms", 200));
    });
    factory.Register("READ_ASSERT", [](const TestStepDef& def) -> std::unique_ptr<ITestStepCommand> {
        return MakeUnique<ReadAssertCommand>(
            SimpleJsonParams::GetString(def.paramsJson, "metric"),
            SimpleJsonParams::GetDouble(def.paramsJson, "min", 0.0),
            SimpleJsonParams::GetDouble(def.paramsJson, "max", 100.0));
    });
    factory.Register("RAMP_SWEEP", [](const TestStepDef& def) -> std::unique_ptr<ITestStepCommand> {
        return MakeUnique<RampSweepCommand>(
            SimpleJsonParams::GetString(def.paramsJson, "metric"),
            SimpleJsonParams::GetDouble(def.paramsJson, "start", 0.0),
            SimpleJsonParams::GetDouble(def.paramsJson, "end", 10.0),
            SimpleJsonParams::GetInt(def.paramsJson, "steps", 5),
            SimpleJsonParams::GetInt(def.paramsJson, "stepDelayMs", 50));
    });
    factory.Register("POWER_CYCLE", [](const TestStepDef& def) -> std::unique_ptr<ITestStepCommand> {
        return MakeUnique<PowerCycleCommand>(
            SimpleJsonParams::GetInt(def.paramsJson, "settleMs", 250));
    });
    return factory;
}

}  // namespace app
}  // namespace idms
