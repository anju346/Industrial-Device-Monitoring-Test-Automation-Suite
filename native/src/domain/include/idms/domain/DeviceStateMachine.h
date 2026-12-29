#ifndef IDMS_DOMAIN_DEVICE_STATE_MACHINE_H_
#define IDMS_DOMAIN_DEVICE_STATE_MACHINE_H_

#include <memory>
#include <string>

#include "idms/core/Compat.h"
#include "idms/core/Error.h"
#include "idms/domain/Entities.h"

namespace idms {
namespace domain {

enum class DeviceEvent {
    ConnectRequested = 0,
    ConnectSucceeded = 1,
    ConnectFailed = 2,
    WarningDetected = 3,
    FaultDetected = 4,
    Recovered = 5,
    EnterMaintenance = 6,
    ExitMaintenance = 7,
    DisconnectRequested = 8,
    DisconnectCompleted = 9
};

const char* DeviceEventToString(DeviceEvent event) noexcept;

// State pattern interface representing a device operational state.
class IDeviceState {
public:
    virtual ~IDeviceState() = default;

    virtual DeviceStatus GetStatus() const noexcept = 0;
    virtual bool CanPoll() const noexcept = 0;
    virtual bool CanRunTests() const noexcept = 0;

    // Returns next state object for legal transitions, or Err(InvalidState).
    virtual idms::core::Result<DeviceStatus> Transition(DeviceEvent event) const = 0;
};

// Context managing device lifecycle state transitions explicitly.
class DeviceStateMachine : public idms::core::NonCopyable {
public:
    explicit DeviceStateMachine(DeviceStatus initial = DeviceStatus::Disconnected);

    DeviceStateMachine(DeviceStateMachine&& other) noexcept = default;
    DeviceStateMachine& operator=(DeviceStateMachine&& other) noexcept = default;

    DeviceStatus GetStatus() const noexcept;
    bool CanPoll() const noexcept;
    bool CanRunTests() const noexcept;
    bool IsFaulted() const noexcept;

    idms::core::Result<DeviceStatus> ApplyEvent(DeviceEvent event);
    void ForceReset(DeviceStatus status = DeviceStatus::Disconnected);

private:
    static std::unique_ptr<IDeviceState> CreateState(DeviceStatus status);
    std::unique_ptr<IDeviceState> current_;
};

}  // namespace domain
}  // namespace idms

#endif  // IDMS_DOMAIN_DEVICE_STATE_MACHINE_H_
