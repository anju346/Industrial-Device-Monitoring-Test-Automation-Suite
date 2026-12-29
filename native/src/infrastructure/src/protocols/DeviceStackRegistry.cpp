#include "idms/infra/protocols/DeviceStackRegistry.h"

#include "idms/infra/protocols/PollingStrategies.h"
#include "idms/infra/protocols/ProtocolStacks.h"

namespace idms {
namespace infra {

using idms::core::ErrorCode;
using idms::core::Result;
using idms::domain::Device;
using idms::domain::IDeviceSimulator;
using idms::domain::IDeviceStackFactory;
using idms::domain::ProtocolType;

void DeviceStackRegistry::RegisterFactory(std::shared_ptr<IDeviceStackFactory> factory) {
    if (!factory) {
        return;
    }
    factories_[factory->GetProtocolType()] = std::move(factory);
}

std::shared_ptr<IDeviceStackFactory> DeviceStackRegistry::GetFactory(ProtocolType type) const {
    const auto it = factories_.find(type);
    if (it == factories_.end()) {
        return std::shared_ptr<IDeviceStackFactory>();
    }
    return it->second;
}

DeviceStackRegistry DeviceStackRegistry::CreateDefault() {
    DeviceStackRegistry registry;
    registry.RegisterFactory(std::make_shared<ModbusTcpStackFactory>());
    registry.RegisterFactory(std::make_shared<ScpiTcpStackFactory>());
    registry.RegisterFactory(std::make_shared<AnalogPlcStackFactory>());
    return registry;
}

DeviceFactory::DeviceFactory(DeviceStackRegistry registry)
    : registry_(std::move(registry)) {}

Result<DeviceRuntimeStack> DeviceFactory::CreateRuntimeStack(const Device& device) const {
    std::shared_ptr<IDeviceStackFactory> factory = registry_.GetFactory(device.protocolType);
    if (!factory) {
        return Result<DeviceRuntimeStack>::Err(
            ErrorCode::ConfigurationError,
            std::string("No protocol stack factory registered for ") +
                idms::domain::ProtocolTypeToString(device.protocolType),
            device.deviceId);
    }

    DeviceRuntimeStack stack;
    if (device.isSimulated) {
        std::unique_ptr<IDeviceSimulator> sim = factory->CreateSimulator();
        stack.simulator = sim.get();
        stack.protocol = std::move(sim);
    } else {
        stack.protocol = factory->CreateProtocol(false);
        stack.simulator = nullptr;
    }
    stack.parser = factory->CreateParser();
    stack.pollingStrategy = PollingStrategyFactory::Create(device.pollStrategy);

    return Result<DeviceRuntimeStack>::Ok(std::move(stack));
}

}  // namespace infra
}  // namespace idms
