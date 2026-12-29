#ifndef IDMS_INFRA_PROTOCOL_STACKS_H_
#define IDMS_INFRA_PROTOCOL_STACKS_H_

#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <vector>

#include "idms/domain/IDevicePorts.h"

namespace idms {
namespace infra {

// ---------------------------------------------------------------------------
// Physics-based base simulator implementing IDeviceSimulator.
// Thread-safe first-order lag dynamics, Gaussian sensor noise, sinusoidal
// drift, and deterministic 6-mode fault injection.
// ---------------------------------------------------------------------------
class BasePhysicsSimulator : public idms::domain::IDeviceSimulator {
public:
    explicit BasePhysicsSimulator(idms::domain::ProtocolType protocolType);
    ~BasePhysicsSimulator() override = default;

    idms::domain::ProtocolType GetProtocolType() const noexcept override;
    idms::core::Result<void> Connect(const idms::domain::Device& device) override;
    void Disconnect() override;
    bool IsConnected() const noexcept override;

    idms::core::Result<idms::domain::RawTelemetryFrame> ReadRawFrame() override;
    idms::core::Result<void> WriteSetpoint(const std::string& metricKey, double value) override;
    idms::core::Result<void> PowerCycle() override;

    idms::core::Result<void> InjectFault(const idms::domain::FaultInjectionSpec& spec) override;
    void ClearFaults() override;
    idms::domain::FaultInjectionSpec GetActiveFault() const override;
    std::map<std::string, double> GetSetpoints() const override;

protected:
    virtual void SeedDefaultMetrics(std::map<std::string, double>& setpoints,
                                    std::map<std::string, double>& values) = 0;
    virtual std::string EncodePayload(const std::map<std::string, double>& values) const = 0;

    mutable std::mutex mutex_;
    idms::domain::ProtocolType protocolType_;
    std::string deviceId_;
    bool connected_;
    std::int64_t lastTickMs_;
    std::int64_t startTickMs_;
    std::uint64_t pollCounter_;

    std::map<std::string, double> setpoints_;
    std::map<std::string, double> currentValues_;
    std::map<std::string, double> frozenValues_;
    idms::domain::FaultInjectionSpec activeFault_;
    std::mt19937 rng_;
};

// ---------------------------------------------------------------------------
// 3 Cohesive Abstract Factory Families: Modbus TCP, SCPI TCP, Analog PLC
// ---------------------------------------------------------------------------
class ModbusTcpStackFactory : public idms::domain::IDeviceStackFactory {
public:
    idms::domain::ProtocolType GetProtocolType() const noexcept override {
        return idms::domain::ProtocolType::ModbusTcp;
    }
    std::unique_ptr<idms::domain::IDeviceProtocol> CreateProtocol(bool simulated) const override;
    std::unique_ptr<idms::domain::ITelemetryParser> CreateParser() const override;
    std::unique_ptr<idms::domain::IDeviceSimulator> CreateSimulator() const override;
};

class ScpiTcpStackFactory : public idms::domain::IDeviceStackFactory {
public:
    idms::domain::ProtocolType GetProtocolType() const noexcept override {
        return idms::domain::ProtocolType::ScpiTcp;
    }
    std::unique_ptr<idms::domain::IDeviceProtocol> CreateProtocol(bool simulated) const override;
    std::unique_ptr<idms::domain::ITelemetryParser> CreateParser() const override;
    std::unique_ptr<idms::domain::IDeviceSimulator> CreateSimulator() const override;
};

class AnalogPlcStackFactory : public idms::domain::IDeviceStackFactory {
public:
    idms::domain::ProtocolType GetProtocolType() const noexcept override {
        return idms::domain::ProtocolType::AnalogPlc;
    }
    std::unique_ptr<idms::domain::IDeviceProtocol> CreateProtocol(bool simulated) const override;
    std::unique_ptr<idms::domain::ITelemetryParser> CreateParser() const override;
    std::unique_ptr<idms::domain::IDeviceSimulator> CreateSimulator() const override;
};

}  // namespace infra
}  // namespace idms

#endif  // IDMS_INFRA_PROTOCOL_STACKS_H_
