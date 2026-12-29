#include "idms/app/AlarmEvaluationService.h"

#include <memory>

#include "idms/app/AuthService.h"
#include "idms/core/Compat.h"
#include "idms/core/TimeUtils.h"

namespace idms {
namespace app {

using idms::core::MakeUnique;
using idms::core::NowEpochMs;
using idms::core::Result;
using namespace idms::domain;
using namespace idms::domain::Permissions;

AlarmEvaluationService::AlarmEvaluationService(IAlarmRepository& alarmRepo,
                                               EventBus& eventBus,
                                               AuditTrailService& auditService)
    : alarmRepo_(alarmRepo),
      eventBus_(eventBus),
      auditService_(auditService),
      subscriptionId_(0U) {}

AlarmEvaluationService::~AlarmEvaluationService() {
    StopListening();
}

void AlarmEvaluationService::StartListening() {
    ReloadRules();
    if (subscriptionId_ != 0U) {
        return;
    }
    subscriptionId_ = eventBus_.Subscribe(
        DomainEventType::TelemetryReceived,
        [this](const DomainEvent& evt) {
            auto batch = evt.As<std::vector<TelemetrySample>>();
            if (!batch) {
                return;
            }
            for (std::size_t i = 0U; i < batch->size(); ++i) {
                ProcessSample((*batch)[i]);
            }
        });
}

void AlarmEvaluationService::StopListening() {
    if (subscriptionId_ != 0U) {
        eventBus_.Unsubscribe(subscriptionId_);
        subscriptionId_ = 0U;
    }
}

void AlarmEvaluationService::ReloadRules() {
    auto res = alarmRepo_.FindAllEnabledRules();
    if (res.IsError()) {
        return;
    }

    // Preserve active alarm IDs for matching rules across reloads.
    std::lock_guard<std::mutex> lock(mutex_);
    std::map<std::int64_t, std::int64_t> prevActive;
    for (std::size_t i = 0U; i < rules_.size(); ++i) {
        if (rules_[i]->activeAlarmId > 0) {
            prevActive[rules_[i]->rule.ruleId] = rules_[i]->activeAlarmId;
        }
    }

    rules_.clear();
    const std::vector<AlarmRule>& loaded = res.Value();
    for (std::size_t i = 0U; i < loaded.size(); ++i) {
        auto rt = MakeUnique<RuleRuntime>();
        rt->rule = loaded[i];
        rt->strategy = AlarmRuleStrategyFactory::Create(loaded[i].strategyType);
        const auto it = prevActive.find(loaded[i].ruleId);
        if (it != prevActive.end()) {
            rt->activeAlarmId = it->second;
            rt->context.isLatchedActive = true;
        }
        rules_.push_back(std::move(rt));
    }
}

void AlarmEvaluationService::ProcessSample(const TelemetrySample& sample) {
    std::vector<std::pair<DomainEventType, Alarm>> eventsToEmit;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (std::size_t i = 0U; i < rules_.size(); ++i) {
            RuleRuntime& rt = *rules_[i];
            if (rt.rule.deviceId != sample.deviceId || rt.rule.metricKey != sample.metricKey) {
                continue;
            }
            const AlarmEvaluationResult eval = rt.strategy->Evaluate(rt.rule, sample, rt.context);
            if (eval.action == AlarmAction::Raise && rt.activeAlarmId == 0) {
                Alarm alarm;
                alarm.ruleId = rt.rule.ruleId;
                alarm.deviceId = sample.deviceId;
                alarm.metricKey = sample.metricKey;
                alarm.severity = rt.rule.severity;
                alarm.state = AlarmState::Active;
                alarm.triggeredValue = eval.measuredValue;
                alarm.message = eval.message;
                alarm.raisedAtMs = sample.timestampMs > 0 ? sample.timestampMs : NowEpochMs();

                auto idRes = alarmRepo_.RaiseAlarm(alarm);
                if (idRes.IsOk()) {
                    alarm.alarmId = idRes.Value();
                    rt.activeAlarmId = alarm.alarmId;
                    eventsToEmit.push_back(std::make_pair(DomainEventType::AlarmRaised, alarm));
                }
            } else if (eval.action == AlarmAction::Clear && rt.activeAlarmId > 0) {
                const std::int64_t clearedAt = sample.timestampMs > 0 ? sample.timestampMs : NowEpochMs();
                auto clrRes = alarmRepo_.ClearAlarm(rt.activeAlarmId, clearedAt);
                if (clrRes.IsOk()) {
                    Alarm cleared;
                    cleared.alarmId = rt.activeAlarmId;
                    cleared.ruleId = rt.rule.ruleId;
                    cleared.deviceId = sample.deviceId;
                    cleared.metricKey = sample.metricKey;
                    cleared.severity = rt.rule.severity;
                    cleared.state = AlarmState::Cleared;
                    cleared.triggeredValue = eval.measuredValue;
                    cleared.message = eval.message;
                    cleared.clearedAtMs = clearedAt;
                    rt.activeAlarmId = 0;
                    eventsToEmit.push_back(std::make_pair(DomainEventType::AlarmCleared, cleared));
                }
            }
        }
    }

    // Publish Observer events strictly outside mutex_.
    for (std::size_t i = 0U; i < eventsToEmit.size(); ++i) {
        auto payload = std::make_shared<Alarm>(eventsToEmit[i].second);
        eventBus_.Publish(DomainEvent::Create(
            eventsToEmit[i].first, payload, NowEpochMs()));
    }
}

Result<std::int64_t> AlarmEvaluationService::SaveRule(const AuthService& auth,
                                                      const AlarmRule& rule) {
    auto perm = auth.RequirePermission(kAlarmConfig);
    if (perm.IsError()) {
        return Result<std::int64_t>::Err(perm.GetError());
    }
    auto res = alarmRepo_.SaveRule(rule);
    if (res.IsOk()) {
        ReloadRules();
        const AuthSession s = auth.GetCurrentSession();
        auditService_.Record(s.userId, s.username, "ALARM", "SAVE_RULE",
                             rule.deviceId + "." + rule.metricKey);
    }
    return res;
}

Result<void> AlarmEvaluationService::DeleteRule(const AuthService& auth, std::int64_t ruleId) {
    auto perm = auth.RequirePermission(kAlarmConfig);
    if (perm.IsError()) {
        return perm;
    }
    auto res = alarmRepo_.DeleteRule(ruleId);
    if (res.IsOk()) {
        ReloadRules();
        const AuthSession s = auth.GetCurrentSession();
        auditService_.Record(s.userId, s.username, "ALARM", "DELETE_RULE",
                             std::to_string(ruleId));
    }
    return res;
}

Result<void> AlarmEvaluationService::AcknowledgeAlarm(const AuthService& auth,
                                                      std::int64_t alarmId,
                                                      const std::string& note) {
    auto perm = auth.RequirePermission(kAlarmAck);
    if (perm.IsError()) {
        return perm;
    }
    const AuthSession s = auth.GetCurrentSession();
    const std::int64_t ackAt = NowEpochMs();
    auto res = alarmRepo_.AcknowledgeAlarm(alarmId, s.userId, ackAt, note);
    if (res.IsOk()) {
        auditService_.Record(s.userId, s.username, "ALARM", "ACK_ALARM",
                             std::to_string(alarmId), "{\"note\":\"" + note + "\"}");
        auto payload = std::make_shared<Alarm>();
        payload->alarmId = alarmId;
        payload->state = AlarmState::Acknowledged;
        payload->ackAtMs = ackAt;
        payload->ackByUserId = s.userId;
        payload->ackNote = note;
        eventBus_.Publish(DomainEvent::Create(DomainEventType::AlarmUpdated, payload, ackAt));
    }
    return res;
}

Result<int> AlarmEvaluationService::AcknowledgeAllActive(const AuthService& auth,
                                                         const std::string& note) {
    auto perm = auth.RequirePermission(kAlarmAck);
    if (perm.IsError()) {
        return Result<int>::Err(perm.GetError());
    }
    auto listRes = alarmRepo_.FindAlarms(false, 1000U);
    if (listRes.IsError()) {
        return Result<int>::Err(listRes.GetError());
    }
    int acked = 0;
    const std::vector<Alarm>& alarms = listRes.Value();
    for (std::size_t i = 0U; i < alarms.size(); ++i) {
        if (alarms[i].state == AlarmState::Active) {
            if (AcknowledgeAlarm(auth, alarms[i].alarmId, note).IsOk()) {
                ++acked;
            }
        }
    }
    return Result<int>::Ok(acked);
}

Result<std::vector<Alarm>> AlarmEvaluationService::ListAlarms(bool includeCleared,
                                                              std::size_t limit) const {
    return alarmRepo_.FindAlarms(includeCleared, limit);
}

Result<std::vector<AlarmRule>> AlarmEvaluationService::ListRulesForDevice(
    const std::string& deviceId) const {
    return alarmRepo_.FindRulesByDevice(deviceId);
}

std::size_t AlarmEvaluationService::ActiveAlarmCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::size_t count = 0U;
    for (std::size_t i = 0U; i < rules_.size(); ++i) {
        if (rules_[i]->activeAlarmId > 0) {
            ++count;
        }
    }
    return count;
}

}  // namespace app
}  // namespace idms
