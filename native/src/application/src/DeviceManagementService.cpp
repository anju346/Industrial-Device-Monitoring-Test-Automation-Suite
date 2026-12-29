#include "idms/app/DeviceManagementService.h"

#include "idms/app/AuthService.h"
#include "idms/core/TimeUtils.h"

namespace idms {
namespace app {

using idms::core::ErrorCode;
using idms::core::NowEpochMs;
using idms::core::Result;
using namespace idms::domain;
using namespace idms::domain::Permissions;

namespace {

DeviceMetricDef MakeMetric(const std::string& key,
                           const std::string& name,
                           const std::string& unit,
                           double minR,
                           double maxR) {
    DeviceMetricDef m;
    m.metricKey = key;
    m.displayName = name;
    m.unit = unit;
    m.minRange = minR;
    m.maxRange = maxR;
    return m;
}

AlarmRule MakeRule(const std::string& deviceId,
                   const std::string& metricKey,
                   AlarmStrategyType type,
                   AlarmSeverity sev,
                   double threshold,
                   double hysteresis,
                   std::int64_t durationMs,
                   const std::string& msg) {
    AlarmRule r;
    r.deviceId = deviceId;
    r.metricKey = metricKey;
    r.strategyType = type;
    r.severity = sev;
    r.thresholdVal = threshold;
    r.hysteresisVal = hysteresis;
    r.durationMs = durationMs;
    r.enabled = true;
    r.messageTemplate = msg;
    return r;
}

}  // namespace

DeviceManagementService::DeviceManagementService(IDeviceRepository& deviceRepo,
                                                 IAlarmRepository& alarmRepo,
                                                 const idms::infra::DeviceFactory& deviceFactory,
                                                 EventBus& eventBus,
                                                 AuditTrailService& auditService)
    : deviceRepo_(deviceRepo),
      alarmRepo_(alarmRepo),
      deviceFactory_(deviceFactory),
      eventBus_(eventBus),
      auditService_(auditService) {}

Result<void> DeviceManagementService::LoadAllFromRepository() {
    auto allRes = deviceRepo_.FindAll();
    if (allRes.IsError()) {
        return Result<void>::Err(allRes.GetError());
    }

    std::lock_guard<std::mutex> lock(registryMutex_);
    entries_.clear();
    const std::vector<Device>& devices = allRes.Value();
    for (std::size_t i = 0U; i < devices.size(); ++i) {
        auto stackRes = deviceFactory_.CreateRuntimeStack(devices[i]);
        if (stackRes.IsError()) {
            continue;
        }
        auto entry = std::make_shared<RuntimeEntry>();
        entry->device = devices[i];
        entry->stack = stackRes.TakeValue();
        entries_[devices[i].deviceId] = entry;
    }
    return Result<void>::Ok();
}

Result<void> DeviceManagementService::SeedDemoDevicesIfEmpty() {
    auto existing = deviceRepo_.FindAll();
    if (existing.IsError()) {
        return Result<void>::Err(existing.GetError());
    }
    if (!existing.Value().empty()) {
        return LoadAllFromRepository();
    }

    // 1. CNC Spindle Controller (Modbus TCP)
    Device cnc;
    cnc.deviceId = "DEV-CNC-001";
    cnc.name = "CNC Spindle Controller";
    cnc.protocolType = ProtocolType::ModbusTcp;
    cnc.endpoint = "sim://cnc-spindle-01";
    cnc.isSimulated = true;
    cnc.pollIntervalMs = 500;
    cnc.pollStrategy = "ADAPTIVE";
    cnc.location = "Bay A - Cell 1";
    cnc.firmwareVersion = "v4.2.1";
    cnc.metrics.push_back(MakeMetric("rpm", "Spindle Speed", "RPM", 0.0, 15000.0));
    cnc.metrics.push_back(MakeMetric("temperature_c", "Bearing Temp", "C", 0.0, 120.0));
    cnc.metrics.push_back(MakeMetric("vibration_g", "Radial Vibration", "g", 0.0, 5.0));

    // 2. DC Programmable Power Supply (SCPI TCP)
    Device psu;
    psu.deviceId = "DEV-PSU-001";
    psu.name = "DC Power Supply";
    psu.protocolType = ProtocolType::ScpiTcp;
    psu.endpoint = "sim://scpi-psu-01";
    psu.isSimulated = true;
    psu.pollIntervalMs = 500;
    psu.pollStrategy = "FIXED";
    psu.location = "Test Bench 3";
    psu.firmwareVersion = "v2.8.0";
    psu.metrics.push_back(MakeMetric("voltage_v", "Output Voltage", "V", 0.0, 60.0));
    psu.metrics.push_back(MakeMetric("current_a", "Output Current", "A", 0.0, 15.0));
    psu.metrics.push_back(MakeMetric("power_w", "Output Power", "W", 0.0, 900.0));

    // 3. Thermal Chamber PLC (Analog/Digital PLC)
    Device plc;
    plc.deviceId = "DEV-PLC-001";
    plc.name = "Thermal Chamber PLC";
    plc.protocolType = ProtocolType::AnalogPlc;
    plc.endpoint = "sim://thermal-plc-01";
    plc.isSimulated = true;
    plc.pollIntervalMs = 500;
    plc.pollStrategy = "ADAPTIVE";
    plc.location = "Env Lab 2";
    plc.firmwareVersion = "v6.0.4";
    plc.metrics.push_back(MakeMetric("temperature_c", "Chamber Temp", "C", -40.0, 180.0));
    plc.metrics.push_back(MakeMetric("pressure_bar", "Line Pressure", "bar", 0.0, 10.0));
    plc.metrics.push_back(MakeMetric("valve_pct", "Intake Valve", "%", 0.0, 100.0));

    // 4. Vibration Sensor Array (Modbus TCP)
    Device vib;
    vib.deviceId = "DEV-VIB-001";
    vib.name = "Vibration Sensor Array";
    vib.protocolType = ProtocolType::ModbusTcp;
    vib.endpoint = "sim://vib-array-01";
    vib.isSimulated = true;
    vib.pollIntervalMs = 400;
    vib.pollStrategy = "BURST";
    vib.location = "Bay B - Line 2";
    vib.firmwareVersion = "v1.9.3";
    vib.metrics.push_back(MakeMetric("vibration_g", "Peak Vibration", "g", 0.0, 8.0));
    vib.metrics.push_back(MakeMetric("temperature_c", "Housing Temp", "C", 0.0, 110.0));

    const Device demos[] = { cnc, psu, plc, vib };
    for (std::size_t i = 0U; i < sizeof(demos) / sizeof(demos[0]); ++i) {
        auto saveRes = deviceRepo_.Save(demos[i]);
        if (saveRes.IsError()) {
            return saveRes;
        }
    }

    // Seed realistic starter alarm rules for demo fault triggers.
    alarmRepo_.SaveRule(MakeRule("DEV-CNC-001", "temperature_c", AlarmStrategyType::High,
                                 AlarmSeverity::Critical, 85.0, 3.0, 0,
                                 "CNC bearing over-temperature"));
    alarmRepo_.SaveRule(MakeRule("DEV-CNC-001", "rpm", AlarmStrategyType::High,
                                 AlarmSeverity::Warning, 11000.0, 250.0, 0,
                                 "CNC spindle high RPM warning"));
    alarmRepo_.SaveRule(MakeRule("DEV-PSU-001", "voltage_v", AlarmStrategyType::Deadband,
                                 AlarmSeverity::Warning, 24.0, 2.5, 0,
                                 "DC PSU voltage out of regulation band"));
    alarmRepo_.SaveRule(MakeRule("DEV-PLC-001", "temperature_c", AlarmStrategyType::High,
                                 AlarmSeverity::Critical, 100.0, 4.0, 0,
                                 "Thermal chamber over-temp alarm"));
    alarmRepo_.SaveRule(MakeRule("DEV-PLC-001", "pressure_bar", AlarmStrategyType::Flatline,
                                 AlarmSeverity::Warning, 0.0005, 0.0, 2000,
                                 "Pressure transducer flatline detected"));
    alarmRepo_.SaveRule(MakeRule("DEV-VIB-001", "vibration_g", AlarmStrategyType::High,
                                 AlarmSeverity::Critical, 2.5, 0.2, 0,
                                 "Excessive vibration detected"));

    return LoadAllFromRepository();
}

Result<void> DeviceManagementService::SaveDevice(const AuthService& auth, const Device& device) {
    auto perm = auth.RequirePermission(kDeviceWrite);
    if (perm.IsError()) {
        return perm;
    }
    if (device.deviceId.empty() || device.name.empty()) {
        return Result<void>::Err(ErrorCode::InvalidArgument, "Device ID and name are required.");
    }
    auto stackRes = deviceFactory_.CreateRuntimeStack(device);
    if (stackRes.IsError()) {
        return Result<void>::Err(stackRes.GetError());
    }
    auto saveRes = deviceRepo_.Save(device);
    if (saveRes.IsError()) {
        return saveRes;
    }

    auto entry = std::make_shared<RuntimeEntry>();
    entry->device = device;
    entry->stack = stackRes.TakeValue();
    {
        std::lock_guard<std::mutex> lock(registryMutex_);
        entries_[device.deviceId] = entry;
    }

    const AuthSession s = auth.GetCurrentSession();
    auditService_.Record(s.userId, s.username, "DEVICE", "SAVE_DEVICE", device.deviceId);
    return Result<void>::Ok();
}

Result<void> DeviceManagementService::DeleteDevice(const AuthService& auth,
                                                   const std::string& deviceId) {
    auto perm = auth.RequirePermission(kDeviceWrite);
    if (perm.IsError()) {
        return perm;
    }
    DisconnectDevice(deviceId);
    auto delRes = deviceRepo_.Delete(deviceId);
    if (delRes.IsError()) {
        return delRes;
    }
    {
        std::lock_guard<std::mutex> lock(registryMutex_);
        entries_.erase(deviceId);
    }
    const AuthSession s = auth.GetCurrentSession();
    auditService_.Record(s.userId, s.username, "DEVICE", "DELETE_DEVICE", deviceId);
    return Result<void>::Ok();
}

Result<void> DeviceManagementService::ConnectDevice(const std::string& deviceId) {
    std::shared_ptr<RuntimeEntry> entry;
    {
        std::lock_guard<std::mutex> lock(registryMutex_);
        const auto it = entries_.find(deviceId);
        if (it == entries_.end()) {
            return Result<void>::Err(ErrorCode::NotFound, "Device not found.", deviceId);
        }
        entry = it->second;
    }

    std::lock_guard<std::mutex> ioLock(entry->ioMutex);
    ApplyStateEvent(*entry, DeviceEvent::ConnectRequested, "Initiating connection");
    auto res = entry->stack.protocol->Connect(entry->device);
    if (res.IsError()) {
        ++entry->consecutiveErrors;
        ApplyStateEvent(*entry, DeviceEvent::ConnectFailed, res.GetError().message);
        return res;
    }
    entry->consecutiveErrors = 0;
    ApplyStateEvent(*entry, DeviceEvent::ConnectSucceeded, "Connected");
    return Result<void>::Ok();
}

Result<void> DeviceManagementService::DisconnectDevice(const std::string& deviceId) {
    std::shared_ptr<RuntimeEntry> entry;
    {
        std::lock_guard<std::mutex> lock(registryMutex_);
        const auto it = entries_.find(deviceId);
        if (it == entries_.end()) {
            return Result<void>::Err(ErrorCode::NotFound, "Device not found.", deviceId);
        }
        entry = it->second;
    }

    std::lock_guard<std::mutex> ioLock(entry->ioMutex);
    ApplyStateEvent(*entry, DeviceEvent::DisconnectRequested, "Disconnecting");
    entry->stack.protocol->Disconnect();
    ApplyStateEvent(*entry, DeviceEvent::DisconnectCompleted, "Disconnected");
    return Result<void>::Ok();
}

void DeviceManagementService::ConnectAllEnabled() {
    std::vector<std::string> ids;
    {
        std::lock_guard<std::mutex> lock(registryMutex_);
        for (auto it = entries_.begin(); it != entries_.end(); ++it) {
            if (it->second->device.enabled) {
                ids.push_back(it->first);
            }
        }
    }
    for (std::size_t i = 0U; i < ids.size(); ++i) {
        ConnectDevice(ids[i]);
    }
}

void DeviceManagementService::DisconnectAll() {
    std::vector<std::string> ids;
    {
        std::lock_guard<std::mutex> lock(registryMutex_);
        for (auto it = entries_.begin(); it != entries_.end(); ++it) {
            ids.push_back(it->first);
        }
    }
    for (std::size_t i = 0U; i < ids.size(); ++i) {
        DisconnectDevice(ids[i]);
    }
}

Result<void> DeviceManagementService::EnterMaintenance(const AuthService& auth,
                                                       const std::string& deviceId) {
    auto perm = auth.RequirePermission(kDeviceControl);
    if (perm.IsError()) {
        return perm;
    }
    std::shared_ptr<RuntimeEntry> entry;
    {
        std::lock_guard<std::mutex> lock(registryMutex_);
        const auto it = entries_.find(deviceId);
        if (it == entries_.end()) {
            return Result<void>::Err(ErrorCode::NotFound, "Device not found.", deviceId);
        }
        entry = it->second;
    }
    std::lock_guard<std::mutex> ioLock(entry->ioMutex);
    entry->stack.protocol->Disconnect();
    ApplyStateEvent(*entry, DeviceEvent::EnterMaintenance, "Operator entered maintenance");
    const AuthSession s = auth.GetCurrentSession();
    auditService_.Record(s.userId, s.username, "DEVICE", "ENTER_MAINTENANCE", deviceId);
    return Result<void>::Ok();
}

Result<void> DeviceManagementService::ExitMaintenance(const AuthService& auth,
                                                      const std::string& deviceId) {
    auto perm = auth.RequirePermission(kDeviceControl);
    if (perm.IsError()) {
        return perm;
    }
    std::shared_ptr<RuntimeEntry> entry;
    {
        std::lock_guard<std::mutex> lock(registryMutex_);
        const auto it = entries_.find(deviceId);
        if (it == entries_.end()) {
            return Result<void>::Err(ErrorCode::NotFound, "Device not found.", deviceId);
        }
        entry = it->second;
    }
    std::lock_guard<std::mutex> ioLock(entry->ioMutex);
    ApplyStateEvent(*entry, DeviceEvent::ExitMaintenance, "Exited maintenance");
    const AuthSession s = auth.GetCurrentSession();
    auditService_.Record(s.userId, s.username, "DEVICE", "EXIT_MAINTENANCE", deviceId);
    return Result<void>::Ok();
}

Result<void> DeviceManagementService::InjectFault(const AuthService& auth,
                                                  const std::string& deviceId,
                                                  const FaultInjectionSpec& spec) {
    auto perm = auth.RequirePermission(kFaultInject);
    if (perm.IsError()) {
        return perm;
    }
    std::shared_ptr<RuntimeEntry> entry;
    {
        std::lock_guard<std::mutex> lock(registryMutex_);
        const auto it = entries_.find(deviceId);
        if (it == entries_.end()) {
            return Result<void>::Err(ErrorCode::NotFound, "Device not found.", deviceId);
        }
        entry = it->second;
    }
    std::lock_guard<std::mutex> ioLock(entry->ioMutex);
    if (entry->stack.simulator == nullptr) {
        return Result<void>::Err(ErrorCode::InvalidState,
                                 "Fault injection is available on simulated devices only.");
    }
    auto res = entry->stack.simulator->InjectFault(spec);
    if (res.IsOk()) {
        const AuthSession s = auth.GetCurrentSession();
        auditService_.Record(s.userId, s.username, "DEVICE", "INJECT_FAULT", deviceId,
                             std::string("{\"type\":\"") + FaultInjectionTypeToString(spec.type) + "\"}");
    }
    return res;
}

Result<void> DeviceManagementService::ClearFaults(const AuthService& auth,
                                                  const std::string& deviceId) {
    auto perm = auth.RequirePermission(kFaultInject);
    if (perm.IsError()) {
        return perm;
    }
    std::shared_ptr<RuntimeEntry> entry;
    {
        std::lock_guard<std::mutex> lock(registryMutex_);
        const auto it = entries_.find(deviceId);
        if (it == entries_.end()) {
            return Result<void>::Err(ErrorCode::NotFound, "Device not found.", deviceId);
        }
        entry = it->second;
    }
    std::lock_guard<std::mutex> ioLock(entry->ioMutex);
    if (entry->stack.simulator != nullptr) {
        entry->stack.simulator->ClearFaults();
    }
    return Result<void>::Ok();
}

Result<std::vector<TelemetrySample>> DeviceManagementService::PollOnce(
    const std::string& deviceId) {
    std::shared_ptr<RuntimeEntry> entry;
    {
        std::lock_guard<std::mutex> lock(registryMutex_);
        const auto it = entries_.find(deviceId);
        if (it == entries_.end()) {
            return Result<std::vector<TelemetrySample>>::Err(
                ErrorCode::NotFound, "Device not found.", deviceId);
        }
        entry = it->second;
    }

    std::lock_guard<std::mutex> ioLock(entry->ioMutex);
    if (!entry->stateMachine.CanPoll()) {
        return Result<std::vector<TelemetrySample>>::Err(
            ErrorCode::InvalidState,
            "Device is not in a pollable state.",
            deviceId);
    }

    auto frameRes = entry->stack.protocol->ReadRawFrame();
    if (frameRes.IsError()) {
        ++entry->consecutiveErrors;
        if (entry->consecutiveErrors >= 3) {
            ApplyStateEvent(*entry, DeviceEvent::FaultDetected, frameRes.GetError().message);
        } else {
            ApplyStateEvent(*entry, DeviceEvent::WarningDetected, frameRes.GetError().message);
        }
        return Result<std::vector<TelemetrySample>>::Err(frameRes.GetError());
    }

    auto parsedRes = entry->stack.parser->Parse(frameRes.Value());
    if (parsedRes.IsError()) {
        ++entry->consecutiveErrors;
        ApplyStateEvent(*entry, DeviceEvent::WarningDetected, parsedRes.GetError().message);
        return parsedRes;
    }

    if (entry->consecutiveErrors > 0 || entry->stateMachine.GetStatus() != DeviceStatus::Online) {
        entry->consecutiveErrors = 0;
        ApplyStateEvent(*entry, DeviceEvent::Recovered, "Nominal polling resumed");
    }
    return parsedRes;
}

Result<void> DeviceManagementService::WriteSetpoint(const std::string& deviceId,
                                                    const std::string& metricKey,
                                                    double value) {
    std::shared_ptr<RuntimeEntry> entry;
    {
        std::lock_guard<std::mutex> lock(registryMutex_);
        const auto it = entries_.find(deviceId);
        if (it == entries_.end()) {
            return Result<void>::Err(ErrorCode::NotFound, "Device not found.", deviceId);
        }
        entry = it->second;
    }
    std::lock_guard<std::mutex> ioLock(entry->ioMutex);
    return entry->stack.protocol->WriteSetpoint(metricKey, value);
}

Result<void> DeviceManagementService::PowerCycle(const std::string& deviceId) {
    std::shared_ptr<RuntimeEntry> entry;
    {
        std::lock_guard<std::mutex> lock(registryMutex_);
        const auto it = entries_.find(deviceId);
        if (it == entries_.end()) {
            return Result<void>::Err(ErrorCode::NotFound, "Device not found.", deviceId);
        }
        entry = it->second;
    }
    std::lock_guard<std::mutex> ioLock(entry->ioMutex);
    auto res = entry->stack.protocol->PowerCycle();
    if (res.IsOk()) {
        entry->consecutiveErrors = 0;
        ApplyStateEvent(*entry, DeviceEvent::Recovered, "Power cycle complete");
    }
    return res;
}

int DeviceManagementService::ComputeNextPollIntervalMs(const std::string& deviceId) const {
    std::shared_ptr<RuntimeEntry> entry;
    {
        std::lock_guard<std::mutex> lock(registryMutex_);
        const auto it = entries_.find(deviceId);
        if (it == entries_.end()) {
            return 500;
        }
        entry = it->second;
    }
    std::lock_guard<std::mutex> ioLock(entry->ioMutex);
    return entry->stack.pollingStrategy->ComputeNextIntervalMs(
        entry->device.pollIntervalMs,
        entry->stateMachine.GetStatus(),
        entry->consecutiveErrors);
}

std::vector<DeviceSnapshot> DeviceManagementService::GetSnapshots() const {
    std::vector<std::shared_ptr<RuntimeEntry>> copy;
    {
        std::lock_guard<std::mutex> lock(registryMutex_);
        for (auto it = entries_.begin(); it != entries_.end(); ++it) {
            copy.push_back(it->second);
        }
    }

    std::vector<DeviceSnapshot> out;
    out.reserve(copy.size());
    for (std::size_t i = 0U; i < copy.size(); ++i) {
        std::lock_guard<std::mutex> ioLock(copy[i]->ioMutex);
        DeviceSnapshot snap;
        snap.config = copy[i]->device;
        snap.status = copy[i]->stateMachine.GetStatus();
        snap.canPoll = copy[i]->stateMachine.CanPoll();
        snap.canRunTests = copy[i]->stateMachine.CanRunTests();
        snap.consecutiveErrors = copy[i]->consecutiveErrors;
        if (copy[i]->stack.simulator != nullptr) {
            snap.activeFault = copy[i]->stack.simulator->GetActiveFault().type;
        }
        out.push_back(snap);
    }
    return out;
}

Result<DeviceSnapshot> DeviceManagementService::GetSnapshot(const std::string& deviceId) const {
    std::shared_ptr<RuntimeEntry> entry;
    {
        std::lock_guard<std::mutex> lock(registryMutex_);
        const auto it = entries_.find(deviceId);
        if (it == entries_.end()) {
            return Result<DeviceSnapshot>::Err(ErrorCode::NotFound, "Device not found.", deviceId);
        }
        entry = it->second;
    }
    std::lock_guard<std::mutex> ioLock(entry->ioMutex);
    DeviceSnapshot snap;
    snap.config = entry->device;
    snap.status = entry->stateMachine.GetStatus();
    snap.canPoll = entry->stateMachine.CanPoll();
    snap.canRunTests = entry->stateMachine.CanRunTests();
    snap.consecutiveErrors = entry->consecutiveErrors;
    if (entry->stack.simulator != nullptr) {
        snap.activeFault = entry->stack.simulator->GetActiveFault().type;
    }
    return Result<DeviceSnapshot>::Ok(snap);
}

void DeviceManagementService::ApplyStateEvent(RuntimeEntry& entry,
                                              DeviceEvent event,
                                              const std::string& reason) {
    const DeviceStatus prev = entry.stateMachine.GetStatus();
    auto res = entry.stateMachine.ApplyEvent(event);
    if (res.IsError() || res.Value() == prev) {
        return;
    }

    auto payload = std::make_shared<DeviceStateChangedPayload>();
    payload->deviceId = entry.device.deviceId;
    payload->previousStatus = prev;
    payload->newStatus = res.Value();
    payload->reason = reason;
    eventBus_.Publish(DomainEvent::Create(
        DomainEventType::DeviceStateChanged, payload, NowEpochMs()));
}

}  // namespace app
}  // namespace idms
