#ifndef IDMS_DOMAIN_IALARM_RULE_STRATEGY_H_
#define IDMS_DOMAIN_IALARM_RULE_STRATEGY_H_

#include <cstdint>
#include <memory>
#include <string>

#include "idms/domain/Entities.h"

namespace idms {
namespace domain {

enum class AlarmAction {
    None = 0,
    Raise = 1,
    Clear = 2
};

// Stateful rolling evaluation context maintained per AlarmRule.
struct AlarmEvaluationContext {
    bool hasPrevious;
    double lastValue;
    std::int64_t lastTimestampMs;
    std::int64_t lastChangeTimestampMs;
    bool isBreaching;
    std::int64_t breachStartTimestampMs;
    bool isLatchedActive;

    AlarmEvaluationContext()
        : hasPrevious(false),
          lastValue(0.0),
          lastTimestampMs(0),
          lastChangeTimestampMs(0),
          isBreaching(false),
          breachStartTimestampMs(0),
          isLatchedActive(false) {}
};

struct AlarmEvaluationResult {
    AlarmAction action;
    double measuredValue;
    std::string message;

    AlarmEvaluationResult() : action(AlarmAction::None), measuredValue(0.0) {}
    AlarmEvaluationResult(AlarmAction act, double val, std::string msg)
        : action(act), measuredValue(val), message(std::move(msg)) {}
};

// Strategy pattern interface for alarm detection algorithms.
class IAlarmRuleStrategy {
public:
    virtual ~IAlarmRuleStrategy() = default;

    virtual AlarmStrategyType GetType() const noexcept = 0;
    virtual AlarmEvaluationResult Evaluate(const AlarmRule& rule,
                                           const TelemetrySample& sample,
                                           AlarmEvaluationContext& ctx) const = 0;
};

// Factory creating the appropriate strategy object for a rule's strategyType.
class AlarmRuleStrategyFactory {
public:
    static std::unique_ptr<IAlarmRuleStrategy> Create(AlarmStrategyType type);
};

}  // namespace domain
}  // namespace idms

#endif  // IDMS_DOMAIN_IALARM_RULE_STRATEGY_H_
