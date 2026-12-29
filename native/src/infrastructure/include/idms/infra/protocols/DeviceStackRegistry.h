#ifndef IDMS_INFRA_DEVICE_STACK_REGISTRY_H_
#define IDMS_INFRA_DEVICE_STACK_REGISTRY_H_

#include <map>
#include <memory>

#include "idms/core/Error.h"
#include "idms/domain/Entities.h"
#include "idms/domain/IDevicePorts.h"
#include "idms/domain/IPollingStrategy.h"

namespace idms {
namespace infra {

// Runtime cohesive stack bundle owned per active device.
struct DeviceRuntimeStack {
    std::unique_ptr<idms::domain::IDeviceProtocol> protocol;
    std::unique_ptr<idms::domain::ITelemetryParser> parser;
    std::unique_ptr<idms::domain::IPollingStrategy> pollingStrategy;
    // Non-owning convenience pointer valid only when protocol is simulated.
    idms::domain::IDeviceSimulator* simulator;

    DeviceRuntimeStack() : simulator(nullptr) {}
    DeviceRuntimeStack(DeviceRuntimeStack&&) noexcept = default;
    DeviceRuntimeStack& operator=(DeviceRuntimeStack&&) noexcept = default;
    DeviceRuntimeStack(const DeviceRuntimeStack&) = delete;
    DeviceRuntimeStack& operator=(const DeviceRuntimeStack&) = delete;
};

// Open/Closed Registry mapping ProtocolType -> Abstract Factory.
class DeviceStackRegistry {
public:
    void RegisterFactory(std::shared_ptr<idms::domain::IDeviceStackFactory> factory);
    std::shared_ptr<idms::domain::IDeviceStackFactory> GetFactory(
        idms::domain::ProtocolType type) const;

    static DeviceStackRegistry CreateDefault();

private:
    std::map<idms::domain::ProtocolType, std::shared_ptr<idms::domain::IDeviceStackFactory>> factories_;
};

// Factory Pattern producing matched runtime stacks from Device entities.
class DeviceFactory {
public:
    explicit DeviceFactory(DeviceStackRegistry registry);

    idms::core::Result<DeviceRuntimeStack> CreateRuntimeStack(
        const idms::domain::Device& device) const;

private:
    DeviceStackRegistry registry_;
};

}  // namespace infra
}  // namespace idms

#endif  // IDMS_INFRA_DEVICE_STACK_REGISTRY_H_
