#include "idms/infra/protocols/ProtocolStacks.h"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <thread>

#include "idms/core/Compat.h"
#include "idms/core/TimeUtils.h"
#include "idms/infra/protocols/WinsockTcpClient.h"

namespace idms {
namespace infra {

using namespace idms::domain;
using idms::core::ErrorCode;
using idms::core::MakeUnique;
using idms::core::NowEpochMs;
using idms::core::Result;

namespace {

// Splits "prefix:k1=v1;k2=v2" or "MEAS:k1 v1;k2 v2" frames cleanly.
std::vector<std::string> SplitString(const std::string& input, char delim) {
    std::vector<std::string> parts;
    std::size_t start = 0U;
    while (start <= input.size()) {
        const std::size_t pos = input.find(delim, start);
        if (pos == std::string::npos) {
            parts.push_back(input.substr(start));
            break;
        }
        parts.push_back(input.substr(start, pos - start));
        start = pos + 1U;
    }
    return parts;
}

bool ParseDoubleStrict(const std::string& text, double& out) {
    if (text.empty()) {
        return false;
    }
    char* endPtr = nullptr;
    out = std::strtod(text.c_str(), &endPtr);
    return (endPtr != nullptr && *endPtr == '\0');
}

// ===========================================================================
// Base key=value serializer/parser helpers per protocol wire format
// ===========================================================================
std::string EncodeKeyValuePayload(const char* prefix,
                                  const std::map<std::string, double>& values,
                                  double scaleFactor,
                                  bool asInteger) {
    std::ostringstream oss;
    oss << prefix;
    bool first = true;
    for (std::map<std::string, double>::const_iterator it = values.begin();
         it != values.end(); ++it) {
        if (!first) {
            oss << ';';
        }
        first = false;
        if (asInteger) {
            const long long scaled = static_cast<long long>(std::llround(it->second * scaleFactor));
            oss << it->first << '=' << scaled;
        } else {
            oss << it->first << '=' << std::fixed << std::setprecision(4) << it->second;
        }
    }
    return oss.str();
}

Result<std::vector<TelemetrySample>> ParseKeyValueFrame(const RawTelemetryFrame& frame,
                                                        ProtocolType expectedProtocol,
                                                        const std::string& expectedPrefix,
                                                        double inverseScale) {
    if (frame.protocolType != expectedProtocol) {
        return Result<std::vector<TelemetrySample>>::Err(
            ErrorCode::ProtocolError,
            "Protocol mismatch between raw frame and telemetry parser.",
            frame.deviceId);
    }
    if (frame.payload.compare(0U, expectedPrefix.size(), expectedPrefix) != 0) {
        return Result<std::vector<TelemetrySample>>::Err(
            ErrorCode::ProtocolError,
            "Malformed frame prefix; expected " + expectedPrefix,
            frame.deviceId);
    }

    const std::string body = frame.payload.substr(expectedPrefix.size());
    const std::vector<std::string> tokens = SplitString(body, ';');
    std::vector<TelemetrySample> samples;
    samples.reserve(tokens.size());

    for (std::size_t i = 0U; i < tokens.size(); ++i) {
        const std::string& tok = tokens[i];
        if (tok.empty()) {
            continue;
        }
        const std::size_t eqPos = tok.find('=');
        if (eqPos == std::string::npos || eqPos == 0U) {
            return Result<std::vector<TelemetrySample>>::Err(
                ErrorCode::ProtocolError,
                "Invalid register token: " + tok,
                frame.deviceId);
        }
        const std::string key = tok.substr(0U, eqPos);
        const std::string valStr = tok.substr(eqPos + 1U);
        double numeric = 0.0;
        if (!ParseDoubleStrict(valStr, numeric)) {
            return Result<std::vector<TelemetrySample>>::Err(
                ErrorCode::ProtocolError,
                "Non-numeric telemetry value for metric " + key,
                frame.deviceId);
        }
        samples.push_back(TelemetrySample(
            frame.deviceId,
            key,
            numeric * inverseScale,
            frame.capturedAtMs,
            SampleQuality::Good));
    }

    return Result<std::vector<TelemetrySample>>::Ok(std::move(samples));
}

// ===========================================================================
// Physical Winsock2 TCP Protocol Adapter (shared template for wire families)
// ===========================================================================
class TcpWireProtocolAdapter : public IDeviceProtocol {
public:
    TcpWireProtocolAdapter(ProtocolType type, std::string readCmd, std::string prefix)
        : type_(type), readCmd_(std::move(readCmd)), prefix_(std::move(prefix)) {}

    ProtocolType GetProtocolType() const noexcept override { return type_; }

    Result<void> Connect(const Device& device) override {
        deviceId_ = device.deviceId;
        return client_.Connect(device.endpoint, 2000);
    }

    void Disconnect() override {
        client_.Disconnect();
    }

    bool IsConnected() const noexcept override {
        return client_.IsConnected();
    }

    Result<RawTelemetryFrame> ReadRawFrame() override {
        auto sendRes = client_.SendAll(readCmd_ + "\r\n");
        if (sendRes.IsError()) {
            return Result<RawTelemetryFrame>::Err(sendRes.GetError());
        }
        auto lineRes = client_.ReceiveLine(2000);
        if (lineRes.IsError()) {
            return Result<RawTelemetryFrame>::Err(lineRes.GetError());
        }
        RawTelemetryFrame frame;
        frame.deviceId = deviceId_;
        frame.protocolType = type_;
        frame.payload = lineRes.TakeValue();
        frame.capturedAtMs = NowEpochMs();
        return Result<RawTelemetryFrame>::Ok(std::move(frame));
    }

    Result<void> WriteSetpoint(const std::string& metricKey, double value) override {
        std::ostringstream oss;
        oss << "SET " << metricKey << '=' << std::fixed << std::setprecision(4) << value << "\r\n";
        return client_.SendAll(oss.str());
    }

    Result<void> PowerCycle() override {
        return client_.SendAll("SYST:RESET\r\n");
    }

private:
    ProtocolType type_;
    std::string deviceId_;
    std::string readCmd_;
    std::string prefix_;
    WinsockTcpClient client_;
};

// ===========================================================================
// Concrete Simulators & Parsers (Modbus TCP, SCPI TCP, Analog PLC)
// ===========================================================================
class ModbusTcpSimulator : public BasePhysicsSimulator {
public:
    ModbusTcpSimulator() : BasePhysicsSimulator(ProtocolType::ModbusTcp) {}

protected:
    void SeedDefaultMetrics(std::map<std::string, double>& setpoints,
                            std::map<std::string, double>& values) override {
        setpoints["rpm"] = 6000.0;
        setpoints["temperature_c"] = 48.0;
        setpoints["vibration_g"] = 0.45;
        values = setpoints;
    }

    std::string EncodePayload(const std::map<std::string, double>& values) const override {
        // Holding register scaling: x100 fixed-point integer encoding.
        return EncodeKeyValuePayload("MODBUS:", values, 100.0, true);
    }
};

class ModbusTcpParser : public ITelemetryParser {
public:
    ProtocolType GetProtocolType() const noexcept override { return ProtocolType::ModbusTcp; }
    Result<std::vector<TelemetrySample>> Parse(const RawTelemetryFrame& frame) const override {
        return ParseKeyValueFrame(frame, ProtocolType::ModbusTcp, "MODBUS:", 0.01);
    }
};

class ScpiTcpSimulator : public BasePhysicsSimulator {
public:
    ScpiTcpSimulator() : BasePhysicsSimulator(ProtocolType::ScpiTcp) {}

protected:
    void SeedDefaultMetrics(std::map<std::string, double>& setpoints,
                            std::map<std::string, double>& values) override {
        setpoints["voltage_v"] = 24.0;
        setpoints["current_a"] = 2.5;
        setpoints["power_w"] = 60.0;
        values = setpoints;
    }

    std::string EncodePayload(const std::map<std::string, double>& values) const override {
        return EncodeKeyValuePayload("MEAS:", values, 1.0, false);
    }
};

class ScpiTcpParser : public ITelemetryParser {
public:
    ProtocolType GetProtocolType() const noexcept override { return ProtocolType::ScpiTcp; }
    Result<std::vector<TelemetrySample>> Parse(const RawTelemetryFrame& frame) const override {
        return ParseKeyValueFrame(frame, ProtocolType::ScpiTcp, "MEAS:", 1.0);
    }
};

class AnalogPlcSimulator : public BasePhysicsSimulator {
public:
    AnalogPlcSimulator() : BasePhysicsSimulator(ProtocolType::AnalogPlc) {}

protected:
    void SeedDefaultMetrics(std::map<std::string, double>& setpoints,
                            std::map<std::string, double>& values) override {
        setpoints["temperature_c"] = 55.0;
        setpoints["pressure_bar"] = 3.2;
        setpoints["valve_pct"] = 62.0;
        values = setpoints;
    }

    std::string EncodePayload(const std::map<std::string, double>& values) const override {
        return EncodeKeyValuePayload("PLC:", values, 1.0, false);
    }
};

class AnalogPlcParser : public ITelemetryParser {
public:
    ProtocolType GetProtocolType() const noexcept override { return ProtocolType::AnalogPlc; }
    Result<std::vector<TelemetrySample>> Parse(const RawTelemetryFrame& frame) const override {
        return ParseKeyValueFrame(frame, ProtocolType::AnalogPlc, "PLC:", 1.0);
    }
};

}  // namespace

// ===========================================================================
// BasePhysicsSimulator implementation
// ===========================================================================
BasePhysicsSimulator::BasePhysicsSimulator(ProtocolType protocolType)
    : protocolType_(protocolType),
      connected_(false),
      lastTickMs_(0),
      startTickMs_(0),
      pollCounter_(0U),
      rng_(static_cast<std::mt19937::result_type>(NowEpochMs() & 0xFFFFFFFFLL)) {}

ProtocolType BasePhysicsSimulator::GetProtocolType() const noexcept {
    return protocolType_;
}

Result<void> BasePhysicsSimulator::Connect(const Device& device) {
    std::lock_guard<std::mutex> lock(mutex_);
    deviceId_ = device.deviceId;
    setpoints_.clear();
    currentValues_.clear();
    frozenValues_.clear();
    activeFault_ = FaultInjectionSpec();

    SeedDefaultMetrics(setpoints_, currentValues_);
    for (std::size_t i = 0U; i < device.metrics.size(); ++i) {
        const DeviceMetricDef& m = device.metrics[i];
        if (setpoints_.find(m.metricKey) == setpoints_.end()) {
            const double midpoint = (m.minRange + m.maxRange) * 0.5;
            setpoints_[m.metricKey] = midpoint;
            currentValues_[m.metricKey] = midpoint;
        }
    }

    const std::int64_t now = NowEpochMs();
    startTickMs_ = now;
    lastTickMs_ = now;
    pollCounter_ = 0U;
    connected_ = true;
    return Result<void>::Ok();
}

void BasePhysicsSimulator::Disconnect() {
    std::lock_guard<std::mutex> lock(mutex_);
    connected_ = false;
}

bool BasePhysicsSimulator::IsConnected() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return connected_;
}

Result<RawTelemetryFrame> BasePhysicsSimulator::ReadRawFrame() {
    int delayMs = 0;
    RawTelemetryFrame frame;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!connected_) {
            return Result<RawTelemetryFrame>::Err(
                ErrorCode::InvalidState,
                "Simulated device is disconnected.",
                deviceId_);
        }

        // Fault handling: connection/timeout/latency faults
        if (activeFault_.type == FaultInjectionType::HardDisconnect) {
            connected_ = false;
            return Result<RawTelemetryFrame>::Err(
                ErrorCode::ConnectionFailed,
                "Injected hard disconnect fault.",
                deviceId_);
        }

        if (activeFault_.type == FaultInjectionType::Timeout) {
            if (activeFault_.remainingPolls > 0 && --activeFault_.remainingPolls == 0) {
                activeFault_ = FaultInjectionSpec();
            }
            return Result<RawTelemetryFrame>::Err(
                ErrorCode::Timeout,
                "Injected communication timeout fault.",
                deviceId_);
        }

        if (activeFault_.type == FaultInjectionType::Latency) {
            delayMs = static_cast<int>(idms::core::Clamp(activeFault_.magnitude, 10.0, 5000.0));
        }

        const std::int64_t now = NowEpochMs();
        const double dtSec = (now > lastTickMs_)
            ? idms::core::Clamp(static_cast<double>(now - lastTickMs_) / 1000.0, 0.01, 5.0)
            : 0.1;
        const double elapsedSec = static_cast<double>(now - startTickMs_) / 1000.0;
        lastTickMs_ = now;
        ++pollCounter_;

        std::normal_distribution<double> noiseDist(0.0, 1.0);
        std::map<std::string, double> emittedValues;

        for (std::map<std::string, double>::iterator it = currentValues_.begin();
             it != currentValues_.end(); ++it) {
            const std::string& key = it->first;
            const double sp = setpoints_[key];
            const double alpha = 1.0 - std::exp(-dtSec / 1.5);  // 1.5s first-order time constant
            const double wave = std::sin(elapsedSec * 0.4 + static_cast<double>(key.size())) *
                                (std::fabs(sp) * 0.015 + 0.05);
            const double noise = noiseDist(rng_) * (std::fabs(sp) * 0.005 + 0.02);

            // Evolve underlying physics state toward setpoint
            it->second = it->second + (sp - it->second) * alpha + wave * 0.1 + noise;

            double output = it->second;
            const bool faultMatches = activeFault_.metricKey.empty() ||
                                      activeFault_.metricKey == key;

            if (faultMatches) {
                if (activeFault_.type == FaultInjectionType::FreezeFlatline) {
                    if (frozenValues_.find(key) == frozenValues_.end()) {
                        frozenValues_[key] = output;
                    }
                    output = frozenValues_[key];
                } else if (activeFault_.type == FaultInjectionType::Spike) {
                    output += activeFault_.magnitude;
                } else if (activeFault_.type == FaultInjectionType::Drift) {
                    output += activeFault_.magnitude * static_cast<double>(pollCounter_);
                }
            }

            emittedValues[key] = output;
        }

        if (activeFault_.type != FaultInjectionType::None &&
            activeFault_.remainingPolls > 0 &&
            --activeFault_.remainingPolls == 0) {
            activeFault_ = FaultInjectionSpec();
            frozenValues_.clear();
        }

        frame.deviceId = deviceId_;
        frame.protocolType = protocolType_;
        frame.payload = EncodePayload(emittedValues);
        frame.capturedAtMs = now;
    }

    if (delayMs > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
    }
    return Result<RawTelemetryFrame>::Ok(std::move(frame));
}

Result<void> BasePhysicsSimulator::WriteSetpoint(const std::string& metricKey, double value) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connected_) {
        return Result<void>::Err(ErrorCode::InvalidState, "Simulated device is disconnected.");
    }
    setpoints_[metricKey] = value;
    if (currentValues_.find(metricKey) == currentValues_.end()) {
        currentValues_[metricKey] = value;
    }
    return Result<void>::Ok();
}

Result<void> BasePhysicsSimulator::PowerCycle() {
    std::lock_guard<std::mutex> lock(mutex_);
    activeFault_ = FaultInjectionSpec();
    frozenValues_.clear();
    SeedDefaultMetrics(setpoints_, currentValues_);
    pollCounter_ = 0U;
    connected_ = true;
    return Result<void>::Ok();
}

Result<void> BasePhysicsSimulator::InjectFault(const FaultInjectionSpec& spec) {
    std::lock_guard<std::mutex> lock(mutex_);
    activeFault_ = spec;
    frozenValues_.clear();
    return Result<void>::Ok();
}

void BasePhysicsSimulator::ClearFaults() {
    std::lock_guard<std::mutex> lock(mutex_);
    activeFault_ = FaultInjectionSpec();
    frozenValues_.clear();
}

FaultInjectionSpec BasePhysicsSimulator::GetActiveFault() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return activeFault_;
}

std::map<std::string, double> BasePhysicsSimulator::GetSetpoints() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return setpoints_;
}

// ===========================================================================
// Abstract Factory implementations
// ===========================================================================
std::unique_ptr<IDeviceProtocol> ModbusTcpStackFactory::CreateProtocol(bool simulated) const {
    if (simulated) {
        return MakeUnique<ModbusTcpSimulator>();
    }
    return MakeUnique<TcpWireProtocolAdapter>(ProtocolType::ModbusTcp, "READ_HOLDING", "MODBUS:");
}

std::unique_ptr<ITelemetryParser> ModbusTcpStackFactory::CreateParser() const {
    return MakeUnique<ModbusTcpParser>();
}

std::unique_ptr<IDeviceSimulator> ModbusTcpStackFactory::CreateSimulator() const {
    return MakeUnique<ModbusTcpSimulator>();
}

std::unique_ptr<IDeviceProtocol> ScpiTcpStackFactory::CreateProtocol(bool simulated) const {
    if (simulated) {
        return MakeUnique<ScpiTcpSimulator>();
    }
    return MakeUnique<TcpWireProtocolAdapter>(ProtocolType::ScpiTcp, "MEAS:ALL?", "MEAS:");
}

std::unique_ptr<ITelemetryParser> ScpiTcpStackFactory::CreateParser() const {
    return MakeUnique<ScpiTcpParser>();
}

std::unique_ptr<IDeviceSimulator> ScpiTcpStackFactory::CreateSimulator() const {
    return MakeUnique<ScpiTcpSimulator>();
}

std::unique_ptr<IDeviceProtocol> AnalogPlcStackFactory::CreateProtocol(bool simulated) const {
    if (simulated) {
        return MakeUnique<AnalogPlcSimulator>();
    }
    return MakeUnique<TcpWireProtocolAdapter>(ProtocolType::AnalogPlc, "PLC:READ?", "PLC:");
}

std::unique_ptr<ITelemetryParser> AnalogPlcStackFactory::CreateParser() const {
    return MakeUnique<AnalogPlcParser>();
}

std::unique_ptr<IDeviceSimulator> AnalogPlcStackFactory::CreateSimulator() const {
    return MakeUnique<AnalogPlcSimulator>();
}

}  // namespace infra
}  // namespace idms
