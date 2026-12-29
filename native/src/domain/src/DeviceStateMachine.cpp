#include "idms/domain/DeviceStateMachine.h"

#include <string>

namespace idms {
namespace domain {

using idms::core::ErrorCode;
using idms::core::MakeUnique;
using idms::core::Result;

const char* DeviceEventToString(DeviceEvent event) noexcept {
    switch (event) {
        case DeviceEvent::ConnectRequested:    return "CONNECT_REQUESTED";
        case DeviceEvent::ConnectSucceeded:    return "CONNECT_SUCCEEDED";
        case DeviceEvent::ConnectFailed:       return "CONNECT_FAILED";
        case DeviceEvent::WarningDetected:     return "WARNING_DETECTED";
        case DeviceEvent::FaultDetected:       return "FAULT_DETECTED";
        case DeviceEvent::Recovered:           return "RECOVERED";
        case DeviceEvent::EnterMaintenance:    return "ENTER_MAINTENANCE";
        case DeviceEvent::ExitMaintenance:     return "EXIT_MAINTENANCE";
        case DeviceEvent::DisconnectRequested: return "DISCONNECT_REQUESTED";
        case DeviceEvent::DisconnectCompleted: return "DISCONNECT_COMPLETED";
        default:                               return "UNKNOWN";
    }
}

namespace {

Result<DeviceStatus> IllegalDeviceTransition(DeviceStatus from, DeviceEvent event) {
    std::string msg("Illegal device state transition from ");
    msg.append(DeviceStatusToString(from));
    msg.append(" on event ");
    msg.append(DeviceEventToString(event));
    return Result<DeviceStatus>::Err(ErrorCode::InvalidState, msg);
}

class DisconnectedState : public IDeviceState {
public:
    DeviceStatus GetStatus() const noexcept override { return DeviceStatus::Disconnected; }
    bool CanPoll() const noexcept override { return false; }
    bool CanRunTests() const noexcept override { return false; }

    Result<DeviceStatus> Transition(DeviceEvent event) const override {
        switch (event) {
            case DeviceEvent::ConnectRequested: return Result<DeviceStatus>::Ok(DeviceStatus::Connecting);
            case DeviceEvent::EnterMaintenance: return Result<DeviceStatus>::Ok(DeviceStatus::Maintenance);
            default: return IllegalDeviceTransition(GetStatus(), event);
        }
    }
};

class ConnectingState : public IDeviceState {
public:
    DeviceStatus GetStatus() const noexcept override { return DeviceStatus::Connecting; }
    bool CanPoll() const noexcept override { return false; }
    bool CanRunTests() const noexcept override { return false; }

    Result<DeviceStatus> Transition(DeviceEvent event) const override {
        switch (event) {
            case DeviceEvent::ConnectSucceeded:    return Result<DeviceStatus>::Ok(DeviceStatus::Online);
            case DeviceEvent::ConnectFailed:       return Result<DeviceStatus>::Ok(DeviceStatus::Disconnected);
            case DeviceEvent::DisconnectRequested: return Result<DeviceStatus>::Ok(DeviceStatus::Disconnecting);
            default: return IllegalDeviceTransition(GetStatus(), event);
        }
    }
};

class OnlineState : public IDeviceState {
public:
    DeviceStatus GetStatus() const noexcept override { return DeviceStatus::Online; }
    bool CanPoll() const noexcept override { return true; }
    bool CanRunTests() const noexcept override { return true; }

    Result<DeviceStatus> Transition(DeviceEvent event) const override {
        switch (event) {
            case DeviceEvent::WarningDetected:     return Result<DeviceStatus>::Ok(DeviceStatus::Warning);
            case DeviceEvent::FaultDetected:       return Result<DeviceStatus>::Ok(DeviceStatus::Fault);
            case DeviceEvent::EnterMaintenance:    return Result<DeviceStatus>::Ok(DeviceStatus::Maintenance);
            case DeviceEvent::DisconnectRequested: return Result<DeviceStatus>::Ok(DeviceStatus::Disconnecting);
            default: return IllegalDeviceTransition(GetStatus(), event);
        }
    }
};

class WarningState : public IDeviceState {
public:
    DeviceStatus GetStatus() const noexcept override { return DeviceStatus::Warning; }
    bool CanPoll() const noexcept override { return true; }
    bool CanRunTests() const noexcept override { return true; }

    Result<DeviceStatus> Transition(DeviceEvent event) const override {
        switch (event) {
            case DeviceEvent::Recovered:           return Result<DeviceStatus>::Ok(DeviceStatus::Online);
            case DeviceEvent::FaultDetected:       return Result<DeviceStatus>::Ok(DeviceStatus::Fault);
            case DeviceEvent::EnterMaintenance:    return Result<DeviceStatus>::Ok(DeviceStatus::Maintenance);
            case DeviceEvent::DisconnectRequested: return Result<DeviceStatus>::Ok(DeviceStatus::Disconnecting);
            default: return IllegalDeviceTransition(GetStatus(), event);
        }
    }
};

class FaultState : public IDeviceState {
public:
    DeviceStatus GetStatus() const noexcept override { return DeviceStatus::Fault; }
    bool CanPoll() const noexcept override { return true; }
    bool CanRunTests() const noexcept override { return false; }

    Result<DeviceStatus> Transition(DeviceEvent event) const override {
        switch (event) {
            case DeviceEvent::Recovered:           return Result<DeviceStatus>::Ok(DeviceStatus::Online);
            case DeviceEvent::WarningDetected:     return Result<DeviceStatus>::Ok(DeviceStatus::Warning);
            case DeviceEvent::EnterMaintenance:    return Result<DeviceStatus>::Ok(DeviceStatus::Maintenance);
            case DeviceEvent::DisconnectRequested: return Result<DeviceStatus>::Ok(DeviceStatus::Disconnecting);
            default: return IllegalDeviceTransition(GetStatus(), event);
        }
    }
};

class MaintenanceState : public IDeviceState {
public:
    DeviceStatus GetStatus() const noexcept override { return DeviceStatus::Maintenance; }
    bool CanPoll() const noexcept override { return false; }
    bool CanRunTests() const noexcept override { return false; }

    Result<DeviceStatus> Transition(DeviceEvent event) const override {
        switch (event) {
            case DeviceEvent::ExitMaintenance:     return Result<DeviceStatus>::Ok(DeviceStatus::Disconnected);
            case DeviceEvent::DisconnectRequested: return Result<DeviceStatus>::Ok(DeviceStatus::Disconnecting);
            default: return IllegalDeviceTransition(GetStatus(), event);
        }
    }
};

class DisconnectingState : public IDeviceState {
public:
    DeviceStatus GetStatus() const noexcept override { return DeviceStatus::Disconnecting; }
    bool CanPoll() const noexcept override { return false; }
    bool CanRunTests() const noexcept override { return false; }

    Result<DeviceStatus> Transition(DeviceEvent event) const override {
        switch (event) {
            case DeviceEvent::DisconnectCompleted: return Result<DeviceStatus>::Ok(DeviceStatus::Disconnected);
            default: return IllegalDeviceTransition(GetStatus(), event);
        }
    }
};

}  // namespace

DeviceStateMachine::DeviceStateMachine(DeviceStatus initial)
    : current_(CreateState(initial)) {}

DeviceStatus DeviceStateMachine::GetStatus() const noexcept {
    return current_->GetStatus();
}

bool DeviceStateMachine::CanPoll() const noexcept {
    return current_->CanPoll();
}

bool DeviceStateMachine::CanRunTests() const noexcept {
    return current_->CanRunTests();
}

bool DeviceStateMachine::IsFaulted() const noexcept {
    return current_->GetStatus() == DeviceStatus::Fault;
}

Result<DeviceStatus> DeviceStateMachine::ApplyEvent(DeviceEvent event) {
    Result<DeviceStatus> next = current_->Transition(event);
    if (next.IsError()) {
        return next;
    }
    const DeviceStatus nextStatus = next.Value();
    if (nextStatus != current_->GetStatus()) {
        current_ = CreateState(nextStatus);
    }
    return Result<DeviceStatus>::Ok(nextStatus);
}

void DeviceStateMachine::ForceReset(DeviceStatus status) {
    current_ = CreateState(status);
}

std::unique_ptr<IDeviceState> DeviceStateMachine::CreateState(DeviceStatus status) {
    switch (status) {
        case DeviceStatus::Disconnected:  return MakeUnique<DisconnectedState>();
        case DeviceStatus::Connecting:    return MakeUnique<ConnectingState>();
        case DeviceStatus::Online:        return MakeUnique<OnlineState>();
        case DeviceStatus::Warning:       return MakeUnique<WarningState>();
        case DeviceStatus::Fault:         return MakeUnique<FaultState>();
        case DeviceStatus::Maintenance:   return MakeUnique<MaintenanceState>();
        case DeviceStatus::Disconnecting: return MakeUnique<DisconnectingState>();
        default:                          return MakeUnique<DisconnectedState>();
    }
}

}  // namespace domain
}  // namespace idms
