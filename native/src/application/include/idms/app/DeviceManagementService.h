#ifndef IDMS_APP_DEVICE_MANAGEMENT_SERVICE_H_
#define IDMS_APP_DEVICE_MANAGEMENT_SERVICE_H_

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "idms/app/AuditTrailService.h"
#include "idms/core/Error.h"
#include "idms/domain/DeviceStateMachine.h"
#include "idms/domain/DomainEvents.h"
#include "idms/domain/Entities.h"
#include "idms/domain/IDevicePorts.h"
#include "idms/domain/IRepositories.h"
#include "idms/infra/protocols/DeviceStackRegistry.h"

namespace idms {
namespace app {

class AuthService;

struct DeviceSnapshot {
    idms::domain::Device config;
    idms::domain::DeviceStatus status;
    bool canPoll;
    bool canRunTests;
    int consecutiveErrors;
    idms::domain::FaultInjectionType activeFault;

    DeviceSnapshot()
        : status(idms::domain::DeviceStatus::Disconnected),
          canPoll(false),
          canRunTests(false),
          consecutiveErrors(0),
          activeFault(idms::domain::FaultInjectionType::None) {}
};

// Manages device CRUD, runtime protocol stacks, lifecycle state machines,
// simulated fault injection, and RBAC-guarded hardware control commands.
class DeviceManagementService {
public:
    DeviceManagementService(idms::domain::IDeviceRepository& deviceRepo,
                            idms::domain::IAlarmRepository& alarmRepo,
                            const idms::infra::DeviceFactory& deviceFactory,
                            idms::domain::EventBus& eventBus,
                            AuditTrailService& auditService);

    // Loads persisted devices into runtime map (called during bootstrap).
    idms::core::Result<void> LoadAllFromRepository();

    // Seeds 4 realistic simulated industrial devices + starter alarm rules if empty.
    idms::core::Result<void> SeedDemoDevicesIfEmpty();

    idms::core::Result<void> SaveDevice(const AuthService& auth,
                                        const idms::domain::Device& device);
    idms::core::Result<void> DeleteDevice(const AuthService& auth,
                                          const std::string& deviceId);

    idms::core::Result<void> ConnectDevice(const std::string& deviceId);
    idms::core::Result<void> DisconnectDevice(const std::string& deviceId);
    void ConnectAllEnabled();
    void DisconnectAll();

    idms::core::Result<void> EnterMaintenance(const AuthService& auth, const std::string& deviceId);
    idms::core::Result<void> ExitMaintenance(const AuthService& auth, const std::string& deviceId);

    idms::core::Result<void> InjectFault(const AuthService& auth,
                                         const std::string& deviceId,
                                         const idms::domain::FaultInjectionSpec& spec);
    idms::core::Result<void> ClearFaults(const AuthService& auth, const std::string& deviceId);

    // Runtime I/O operations used by MonitoringOrchestrator and TestExecutionEngine.
    idms::core::Result<std::vector<idms::domain::TelemetrySample>> PollOnce(
        const std::string& deviceId);
    idms::core::Result<void> WriteSetpoint(const std::string& deviceId,
                                           const std::string& metricKey,
                                           double value);
    idms::core::Result<void> PowerCycle(const std::string& deviceId);
    int ComputeNextPollIntervalMs(const std::string& deviceId) const;

    std::vector<DeviceSnapshot> GetSnapshots() const;
    idms::core::Result<DeviceSnapshot> GetSnapshot(const std::string& deviceId) const;

private:
    struct RuntimeEntry {
        idms::domain::Device device;
        idms::domain::DeviceStateMachine stateMachine;
        idms::infra::DeviceRuntimeStack stack;
        int consecutiveErrors;
        std::mutex ioMutex;  // Serializes wire I/O per device only.

        RuntimeEntry() : consecutiveErrors(0) {}
    };

    void ApplyStateEvent(RuntimeEntry& entry,
                         idms::domain::DeviceEvent event,
                         const std::string& reason);

    idms::domain::IDeviceRepository& deviceRepo_;
    idms::domain::IAlarmRepository& alarmRepo_;
    const idms::infra::DeviceFactory& deviceFactory_;
    idms::domain::EventBus& eventBus_;
    AuditTrailService& auditService_;

    mutable std::mutex registryMutex_;
    std::map<std::string, std::shared_ptr<RuntimeEntry>> entries_;
};

}  // namespace app
}  // namespace idms

#endif  // IDMS_APP_DEVICE_MANAGEMENT_SERVICE_H_
