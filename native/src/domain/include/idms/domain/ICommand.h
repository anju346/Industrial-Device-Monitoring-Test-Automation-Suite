#ifndef IDMS_DOMAIN_ICOMMAND_H_
#define IDMS_DOMAIN_ICOMMAND_H_

#include <cstdint>
#include <string>

#include "idms/core/Error.h"

namespace idms {
namespace domain {

// Pure execution port passed to automated test step commands (DIP).
class ITestExecutionContext {
public:
    virtual ~ITestExecutionContext() = default;

    virtual const std::string& GetDeviceId() const noexcept = 0;
    virtual const std::string& GetRunId() const noexcept = 0;
    virtual const std::string& GetCorrelationId() const noexcept = 0;

    virtual idms::core::Result<double> ReadMetric(const std::string& metricKey) = 0;
    virtual idms::core::Result<void> WriteSetpoint(const std::string& metricKey, double value) = 0;
    virtual idms::core::Result<void> PowerCycleDevice() = 0;

    // Sleeps up to durationMs, returning false immediately if abort was requested.
    virtual bool CancellableWait(int durationMs) = 0;
    virtual bool IsAbortRequested() const noexcept = 0;
};

struct TestStepOutcome {
    bool passed;
    std::string measuredValue;
    std::string expectedExpression;
    std::int64_t durationMs;
    std::string errorMessage;

    TestStepOutcome() : passed(false), durationMs(0) {}
};

// Command pattern interface for automated test sequence steps.
class ITestStepCommand {
public:
    virtual ~ITestStepCommand() = default;

    virtual idms::core::Result<void> Validate() const = 0;
    virtual TestStepOutcome Execute(ITestExecutionContext& context) = 0;
    virtual idms::core::Result<void> Rollback(ITestExecutionContext& context) = 0;
    virtual std::string Describe() const = 0;
    virtual const char* GetTypeName() const noexcept = 0;
};

// Command pattern interface for discrete auditable device control actions.
class IDeviceControlCommand {
public:
    virtual ~IDeviceControlCommand() = default;

    virtual idms::core::Result<void> Validate() const = 0;
    virtual idms::core::Result<void> Execute() = 0;
    virtual idms::core::Result<void> Rollback() = 0;
    virtual std::string Describe() const = 0;
};

}  // namespace domain
}  // namespace idms

#endif  // IDMS_DOMAIN_ICOMMAND_H_
