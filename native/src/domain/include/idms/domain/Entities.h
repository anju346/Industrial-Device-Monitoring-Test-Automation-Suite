#ifndef IDMS_DOMAIN_ENTITIES_H_
#define IDMS_DOMAIN_ENTITIES_H_

#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

namespace idms {
namespace domain {

// ---------------------------------------------------------------------------
// Core domain enumerations & string converters
// ---------------------------------------------------------------------------
enum class ProtocolType {
    ModbusTcp = 0,
    ScpiTcp = 1,
    AnalogPlc = 2
};

inline const char* ProtocolTypeToString(ProtocolType type) noexcept {
    switch (type) {
        case ProtocolType::ModbusTcp: return "MODBUS_TCP";
        case ProtocolType::ScpiTcp:   return "SCPI_TCP";
        case ProtocolType::AnalogPlc: return "ANALOG_PLC";
        default:                      return "UNKNOWN";
    }
}

inline bool ParseProtocolType(const std::string& text, ProtocolType& out) noexcept {
    if (text == "MODBUS_TCP") { out = ProtocolType::ModbusTcp; return true; }
    if (text == "SCPI_TCP")   { out = ProtocolType::ScpiTcp;   return true; }
    if (text == "ANALOG_PLC") { out = ProtocolType::AnalogPlc; return true; }
    return false;
}

enum class SampleQuality {
    Bad = 0,
    Good = 1,
    Uncertain = 2
};

enum class DeviceStatus {
    Disconnected = 0,
    Connecting = 1,
    Online = 2,
    Warning = 3,
    Fault = 4,
    Maintenance = 5,
    Disconnecting = 6
};

inline const char* DeviceStatusToString(DeviceStatus status) noexcept {
    switch (status) {
        case DeviceStatus::Disconnected:  return "DISCONNECTED";
        case DeviceStatus::Connecting:    return "CONNECTING";
        case DeviceStatus::Online:        return "ONLINE";
        case DeviceStatus::Warning:       return "WARNING";
        case DeviceStatus::Fault:         return "FAULT";
        case DeviceStatus::Maintenance:   return "MAINTENANCE";
        case DeviceStatus::Disconnecting: return "DISCONNECTING";
        default:                          return "UNKNOWN";
    }
}

enum class AlarmStrategyType {
    High = 0,
    Low = 1,
    RateOfChange = 2,
    Deadband = 3,
    Flatline = 4
};

inline const char* AlarmStrategyTypeToString(AlarmStrategyType type) noexcept {
    switch (type) {
        case AlarmStrategyType::High:         return "HIGH";
        case AlarmStrategyType::Low:          return "LOW";
        case AlarmStrategyType::RateOfChange: return "RATE_OF_CHANGE";
        case AlarmStrategyType::Deadband:     return "DEADBAND";
        case AlarmStrategyType::Flatline:     return "FLATLINE";
        default:                              return "UNKNOWN";
    }
}

inline bool ParseAlarmStrategyType(const std::string& text, AlarmStrategyType& out) noexcept {
    if (text == "HIGH")           { out = AlarmStrategyType::High;         return true; }
    if (text == "LOW")            { out = AlarmStrategyType::Low;          return true; }
    if (text == "RATE_OF_CHANGE") { out = AlarmStrategyType::RateOfChange; return true; }
    if (text == "DEADBAND")       { out = AlarmStrategyType::Deadband;     return true; }
    if (text == "FLATLINE")       { out = AlarmStrategyType::Flatline;     return true; }
    return false;
}

enum class AlarmSeverity {
    Info = 0,
    Warning = 1,
    Critical = 2
};

inline const char* AlarmSeverityToString(AlarmSeverity severity) noexcept {
    switch (severity) {
        case AlarmSeverity::Info:     return "INFO";
        case AlarmSeverity::Warning:  return "WARNING";
        case AlarmSeverity::Critical: return "CRITICAL";
        default:                      return "UNKNOWN";
    }
}

inline bool ParseAlarmSeverity(const std::string& text, AlarmSeverity& out) noexcept {
    if (text == "INFO")     { out = AlarmSeverity::Info;     return true; }
    if (text == "WARNING")  { out = AlarmSeverity::Warning;  return true; }
    if (text == "CRITICAL") { out = AlarmSeverity::Critical; return true; }
    return false;
}

enum class AlarmState {
    Active = 0,
    Acknowledged = 1,
    Cleared = 2
};

inline const char* AlarmStateToString(AlarmState state) noexcept {
    switch (state) {
        case AlarmState::Active:       return "ACTIVE";
        case AlarmState::Acknowledged: return "ACKNOWLEDGED";
        case AlarmState::Cleared:      return "CLEARED";
        default:                       return "UNKNOWN";
    }
}

inline bool ParseAlarmState(const std::string& text, AlarmState& out) noexcept {
    if (text == "ACTIVE")       { out = AlarmState::Active;       return true; }
    if (text == "ACKNOWLEDGED") { out = AlarmState::Acknowledged; return true; }
    if (text == "CLEARED")      { out = AlarmState::Cleared;      return true; }
    return false;
}

enum class TestRunStatus {
    Idle = 0,
    Queued = 1,
    Running = 2,
    Paused = 3,
    Aborting = 4,
    Passed = 5,
    Failed = 6,
    Aborted = 7
};

inline const char* TestRunStatusToString(TestRunStatus status) noexcept {
    switch (status) {
        case TestRunStatus::Idle:     return "IDLE";
        case TestRunStatus::Queued:   return "QUEUED";
        case TestRunStatus::Running:  return "RUNNING";
        case TestRunStatus::Paused:   return "PAUSED";
        case TestRunStatus::Aborting: return "ABORTING";
        case TestRunStatus::Passed:   return "PASSED";
        case TestRunStatus::Failed:   return "FAILED";
        case TestRunStatus::Aborted:  return "ABORTED";
        default:                      return "UNKNOWN";
    }
}

inline bool ParseTestRunStatus(const std::string& text, TestRunStatus& out) noexcept {
    if (text == "IDLE")     { out = TestRunStatus::Idle;     return true; }
    if (text == "QUEUED")   { out = TestRunStatus::Queued;   return true; }
    if (text == "RUNNING")  { out = TestRunStatus::Running;  return true; }
    if (text == "PAUSED")   { out = TestRunStatus::Paused;   return true; }
    if (text == "ABORTING") { out = TestRunStatus::Aborting; return true; }
    if (text == "PASSED")   { out = TestRunStatus::Passed;   return true; }
    if (text == "FAILED")   { out = TestRunStatus::Failed;   return true; }
    if (text == "ABORTED")  { out = TestRunStatus::Aborted;  return true; }
    return false;
}

// ---------------------------------------------------------------------------
// RBAC Permission keys (mirrors SQLite role_permissions table)
// ---------------------------------------------------------------------------
namespace Permissions {
static const char* const kDeviceRead    = "DEVICE_READ";
static const char* const kDeviceWrite   = "DEVICE_WRITE";
static const char* const kDeviceControl = "DEVICE_CONTROL";
static const char* const kFaultInject   = "FAULT_INJECT";
static const char* const kAlarmAck      = "ALARM_ACK";
static const char* const kAlarmConfig   = "ALARM_CONFIG";
static const char* const kTestRun       = "TEST_RUN";
static const char* const kTestEdit      = "TEST_EDIT";
static const char* const kReportExport  = "REPORT_EXPORT";
static const char* const kConfigWrite   = "CONFIG_WRITE";
static const char* const kUserAdmin     = "USER_ADMIN";
}  // namespace Permissions

// ---------------------------------------------------------------------------
// Domain entities
// ---------------------------------------------------------------------------
struct Role {
    std::int64_t roleId;
    std::string name;
    std::string description;
    std::unordered_set<std::string> permissions;

    Role() : roleId(0) {}

    bool HasPermission(const std::string& key) const {
        return permissions.find(key) != permissions.end();
    }
};

struct UserAccount {
    std::int64_t userId;
    std::string username;
    std::string displayName;
    std::vector<std::uint8_t> passwordHash;
    std::vector<std::uint8_t> passwordSalt;
    int hashIterations;
    std::int64_t roleId;
    std::string roleName;
    std::unordered_set<std::string> permissions;
    bool isActive;
    int failedAttempts;
    std::string lockedUntilUtc;
    std::string lastLoginUtc;
    std::string createdAtUtc;

    UserAccount()
        : userId(0),
          hashIterations(100000),
          roleId(0),
          isActive(true),
          failedAttempts(0) {}

    bool HasPermission(const std::string& key) const {
        return isActive && (permissions.find(key) != permissions.end());
    }
};

struct DeviceMetricDef {
    std::int64_t metricId;
    std::string deviceId;
    std::string metricKey;
    std::string displayName;
    std::string unit;
    double minRange;
    double maxRange;

    DeviceMetricDef() : metricId(0), minRange(0.0), maxRange(100.0) {}
};

struct Device {
    std::string deviceId;
    std::string name;
    ProtocolType protocolType;
    std::string endpoint;
    bool isSimulated;
    int pollIntervalMs;
    std::string pollStrategy;
    bool enabled;
    std::string location;
    std::string firmwareVersion;
    std::string metadataJson;
    std::string createdAtUtc;
    std::string updatedAtUtc;
    std::vector<DeviceMetricDef> metrics;

    Device()
        : protocolType(ProtocolType::ModbusTcp),
          isSimulated(true),
          pollIntervalMs(500),
          pollStrategy("FIXED"),
          enabled(true),
          metadataJson("{}") {}
};

struct TelemetrySample {
    std::int64_t sampleId;
    std::string deviceId;
    std::string metricKey;
    double value;
    SampleQuality quality;
    std::int64_t timestampMs;

    TelemetrySample()
        : sampleId(0),
          value(0.0),
          quality(SampleQuality::Good),
          timestampMs(0) {}

    TelemetrySample(std::string devId,
                    std::string key,
                    double val,
                    std::int64_t tsMs,
                    SampleQuality q = SampleQuality::Good)
        : sampleId(0),
          deviceId(std::move(devId)),
          metricKey(std::move(key)),
          value(val),
          quality(q),
          timestampMs(tsMs) {}
};

struct AlarmRule {
    std::int64_t ruleId;
    std::string deviceId;
    std::string metricKey;
    AlarmStrategyType strategyType;
    AlarmSeverity severity;
    double thresholdVal;
    double hysteresisVal;
    std::int64_t durationMs;
    bool enabled;
    std::string messageTemplate;

    AlarmRule()
        : ruleId(0),
          strategyType(AlarmStrategyType::High),
          severity(AlarmSeverity::Warning),
          thresholdVal(0.0),
          hysteresisVal(0.0),
          durationMs(0),
          enabled(true) {}
};

struct Alarm {
    std::int64_t alarmId;
    std::int64_t ruleId;  // 0 if rule was deleted/unset
    std::string deviceId;
    std::string metricKey;
    AlarmSeverity severity;
    AlarmState state;
    double triggeredValue;
    std::string message;
    std::int64_t raisedAtMs;
    std::int64_t ackAtMs;
    std::int64_t ackByUserId;
    std::string ackNote;
    std::int64_t clearedAtMs;

    Alarm()
        : alarmId(0),
          ruleId(0),
          severity(AlarmSeverity::Warning),
          state(AlarmState::Active),
          triggeredValue(0.0),
          raisedAtMs(0),
          ackAtMs(0),
          ackByUserId(0),
          clearedAtMs(0) {}
};

struct TestStepDef {
    std::int64_t stepId;
    std::string sequenceId;
    int stepOrder;
    std::string stepName;
    std::string commandType;
    std::string paramsJson;
    int timeoutMs;
    int retryCount;

    TestStepDef()
        : stepId(0),
          stepOrder(0),
          paramsJson("{}"),
          timeoutMs(5000),
          retryCount(0) {}
};

struct TestSequence {
    std::string sequenceId;
    std::string name;
    std::string description;
    ProtocolType deviceProtocol;
    bool stopOnFail;
    int version;
    std::int64_t createdByUserId;
    std::string createdAtUtc;
    std::vector<TestStepDef> steps;

    TestSequence()
        : deviceProtocol(ProtocolType::ModbusTcp),
          stopOnFail(true),
          version(1),
          createdByUserId(0) {}
};

struct TestRun {
    std::string runId;
    std::string sequenceId;
    std::string deviceId;
    std::int64_t triggeredByUserId;
    TestRunStatus status;
    std::int64_t startedAtMs;
    std::int64_t finishedAtMs;
    std::string summaryText;
    std::string correlationId;

    TestRun()
        : triggeredByUserId(0),
          status(TestRunStatus::Queued),
          startedAtMs(0),
          finishedAtMs(0) {}
};

struct TestStepResult {
    std::int64_t resultId;
    std::string runId;
    std::int64_t stepId;
    int stepOrder;
    std::string stepName;
    bool passed;
    std::string measuredVal;
    std::string expectedExpr;
    std::int64_t durationMs;
    std::string errorMessage;
    std::int64_t executedAtMs;

    TestStepResult()
        : resultId(0),
          stepId(0),
          stepOrder(0),
          passed(false),
          durationMs(0),
          executedAtMs(0) {}
};

struct AppSetting {
    std::string key;
    std::string value;
    std::string valueType;  // "STRING", "INT", "DOUBLE", "BOOL", "JSON"
    std::string category;
    std::string description;
    std::int64_t updatedByUserId;
    std::string updatedAtUtc;

    AppSetting() : valueType("STRING"), category("GENERAL"), updatedByUserId(0) {}
};

struct AuditLogEntry {
    std::int64_t auditId;
    std::int64_t timestampMs;
    std::int64_t userId;
    std::string username;
    std::string category;
    std::string action;
    std::string targetId;
    std::string detailsJson;
    std::string correlationId;

    AuditLogEntry()
        : auditId(0),
          timestampMs(0),
          userId(0),
          detailsJson("{}") {}
};

}  // namespace domain
}  // namespace idms

#endif  // IDMS_DOMAIN_ENTITIES_H_
