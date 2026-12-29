#ifndef IDMS_APP_ALARM_EVALUATION_SERVICE_H_
#define IDMS_APP_ALARM_EVALUATION_SERVICE_H_

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "idms/app/AuditTrailService.h"
#include "idms/core/Error.h"
#include "idms/domain/DomainEvents.h"
#include "idms/domain/Entities.h"
#include "idms/domain/IAlarmRuleStrategy.h"
#include "idms/domain/IRepositories.h"

namespace idms {
namespace app {

class AuthService;

// Evaluates incoming telemetry against Strategy-based alarm rules, raises/clears
// alarms persistently, emits Observer events, and handles RBAC acknowledgement.
class AlarmEvaluationService {
public:
    AlarmEvaluationService(idms::domain::IAlarmRepository& alarmRepo,
                           idms::domain::EventBus& eventBus,
                           AuditTrailService& auditService);
    ~AlarmEvaluationService();

    void StartListening();
    void StopListening();
    void ReloadRules();

    // Evaluates one sample synchronously (called by MonitoringOrchestrator or tests).
    void ProcessSample(const idms::domain::TelemetrySample& sample);

    idms::core::Result<std::int64_t> SaveRule(const AuthService& auth,
                                              const idms::domain::AlarmRule& rule);
    idms::core::Result<void> DeleteRule(const AuthService& auth, std::int64_t ruleId);

    idms::core::Result<void> AcknowledgeAlarm(const AuthService& auth,
                                              std::int64_t alarmId,
                                              const std::string& note);
    idms::core::Result<int> AcknowledgeAllActive(const AuthService& auth,
                                                 const std::string& note);

    idms::core::Result<std::vector<idms::domain::Alarm>> ListAlarms(
        bool includeCleared,
        std::size_t limit = 500U) const;
    idms::core::Result<std::vector<idms::domain::AlarmRule>> ListRulesForDevice(
        const std::string& deviceId) const;
    std::size_t ActiveAlarmCount() const;

private:
    struct RuleRuntime {
        idms::domain::AlarmRule rule;
        std::unique_ptr<idms::domain::IAlarmRuleStrategy> strategy;
        idms::domain::AlarmEvaluationContext context;
        std::int64_t activeAlarmId;

        RuleRuntime() : activeAlarmId(0) {}
    };

    idms::domain::IAlarmRepository& alarmRepo_;
    idms::domain::EventBus& eventBus_;
    AuditTrailService& auditService_;
    idms::domain::EventBus::SubscriptionId subscriptionId_;

    mutable std::mutex mutex_;
    std::vector<std::unique_ptr<RuleRuntime>> rules_;
};

}  // namespace app
}  // namespace idms

#endif  // IDMS_APP_ALARM_EVALUATION_SERVICE_H_
