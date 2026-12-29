#ifndef IDMS_DOMAIN_IDEVICE_PORTS_H_
#define IDMS_DOMAIN_IDEVICE_PORTS_H_

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "idms/core/Error.h"
#include "idms/domain/Entities.h"

namespace idms {
namespace domain {

enum class FaultInjectionType {
    None = 0,
    Spike = 1,          // Adds sudden amplitude spike to metric
    FreezeFlatline = 2, // Locks reading at constant value
    Drift = 3,          // Gradually ramps offset per poll
    Latency = 4,        // Injects artificial communication delay
    Timeout = 5,        // Returns Timeout error intermittently/persistently
    HardDisconnect = 6  // Forces disconnect / fault condition
};

inline const char* FaultInjectionTypeToString(FaultInjectionType type) noexcept {
    switch (type) {
        case FaultInjectionType::None:           return "NONE";
        case FaultInjectionType::Spike:          return "SPIKE";
        case FaultInjectionType::FreezeFlatline: return "FREEZE_FLATLINE";
        case FaultInjectionType::Drift:          return "DRIFT";
        case FaultInjectionType::Latency:        return "LATENCY";
        case FaultInjectionType::Timeout:        return "TIMEOUT";
        case FaultInjectionType::HardDisconnect: return "HARD_DISCONNECT";
        default:                                 return "UNKNOWN";
    }
}

struct FaultInjectionSpec {
    FaultInjectionType type;
    std::string metricKey;   // Empty applies device-wide (e.g. Timeout/Latency)
    double magnitude;        // Spike delta, drift/sec, or latency ms
    int remainingPolls;      // 0 = persistent until cleared

    FaultInjectionSpec()
        : type(FaultInjectionType::None), magnitude(0.0), remainingPolls(0) {}
};

// Raw wire frame exchanged between protocol adapter and parser.
struct RawTelemetryFrame {
    std::string deviceId;
    ProtocolType protocolType;
    std::string payload;     // Encoded register hex / SCPI ASCII / analog key=val frame
    std::int64_t capturedAtMs;

    RawTelemetryFrame()
        : protocolType(ProtocolType::ModbusTcp), capturedAtMs(0) {}
};

// ---------------------------------------------------------------------------
// Abstract Factory family products: Protocol + Parser + Simulator
// ---------------------------------------------------------------------------
class IDeviceProtocol {
public:
    virtual ~IDeviceProtocol() = default;

    virtual ProtocolType GetProtocolType() const noexcept = 0;
    virtual idms::core::Result<void> Connect(const Device& device) = 0;
    virtual void Disconnect() = 0;
    virtual bool IsConnected() const noexcept = 0;

    virtual idms::core::Result<RawTelemetryFrame> ReadRawFrame() = 0;
    virtual idms::core::Result<void> WriteSetpoint(const std::string& metricKey, double value) = 0;
    virtual idms::core::Result<void> PowerCycle() = 0;
};

class ITelemetryParser {
public:
    virtual ~ITelemetryParser() = default;

    virtual ProtocolType GetProtocolType() const noexcept = 0;
    virtual idms::core::Result<std::vector<TelemetrySample>> Parse(
        const RawTelemetryFrame& frame) const = 0;
};

class IDeviceSimulator : public IDeviceProtocol {
public:
    ~IDeviceSimulator() override = default;

    virtual idms::core::Result<void> InjectFault(const FaultInjectionSpec& spec) = 0;
    virtual void ClearFaults() = 0;
    virtual FaultInjectionSpec GetActiveFault() const = 0;
    virtual std::map<std::string, double> GetSetpoints() const = 0;
};

// Abstract Factory ensuring cohesive protocol/parser/simulator families.
class IDeviceStackFactory {
public:
    virtual ~IDeviceStackFactory() = default;

    virtual ProtocolType GetProtocolType() const noexcept = 0;
    virtual std::unique_ptr<IDeviceProtocol> CreateProtocol(bool simulated) const = 0;
    virtual std::unique_ptr<ITelemetryParser> CreateParser() const = 0;
    virtual std::unique_ptr<IDeviceSimulator> CreateSimulator() const = 0;
};

}  // namespace domain
}  // namespace idms

#endif  // IDMS_DOMAIN_IDEVICE_PORTS_H_
