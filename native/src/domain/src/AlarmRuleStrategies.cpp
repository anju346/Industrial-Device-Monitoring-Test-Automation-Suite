#include "idms/domain/IAlarmRuleStrategy.h"

#include <cmath>
#include <iomanip>
#include <sstream>

#include "idms/core/Compat.h"

namespace idms {
namespace domain {

namespace {

std::string BuildMessage(const AlarmRule& rule, const std::string& fallbackSuffix, double val) {
    std::ostringstream oss;
    if (!rule.messageTemplate.empty()) {
        oss << rule.messageTemplate << " [value=" << std::fixed << std::setprecision(2) << val << "]";
    } else {
        oss << rule.deviceId << "." << rule.metricKey << " " << fallbackSuffix
            << " (value=" << std::fixed << std::setprecision(2) << val
            << ", threshold=" << rule.thresholdVal << ")";
    }
    return oss.str();
}

// Applies optional debounce duration before latching Raise and clears once recovered.
AlarmEvaluationResult ApplyDebounceAndLatch(const AlarmRule& rule,
                                            double reportedValue,
                                            std::int64_t timestampMs,
                                            bool breachNow,
                                            bool recoveredNow,
                                            const std::string& fallbackSuffix,
                                            AlarmEvaluationContext& ctx) {
    if (!ctx.isLatchedActive) {
        if (breachNow) {
            if (!ctx.isBreaching) {
                ctx.isBreaching = true;
                ctx.breachStartTimestampMs = timestampMs;
            }
            const std::int64_t elapsed = timestampMs - ctx.breachStartTimestampMs;
            if (elapsed >= rule.durationMs) {
                ctx.isLatchedActive = true;
                return AlarmEvaluationResult(
                    AlarmAction::Raise,
                    reportedValue,
                    BuildMessage(rule, fallbackSuffix, reportedValue));
            }
        } else {
            ctx.isBreaching = false;
            ctx.breachStartTimestampMs = 0;
        }
    } else {
        if (recoveredNow) {
            ctx.isLatchedActive = false;
            ctx.isBreaching = false;
            ctx.breachStartTimestampMs = 0;
            return AlarmEvaluationResult(
                AlarmAction::Clear,
                reportedValue,
                "Condition returned to nominal range");
        }
    }
    return AlarmEvaluationResult();
}

class HighThresholdStrategy : public IAlarmRuleStrategy {
public:
    AlarmStrategyType GetType() const noexcept override { return AlarmStrategyType::High; }

    AlarmEvaluationResult Evaluate(const AlarmRule& rule,
                                   const TelemetrySample& sample,
                                   AlarmEvaluationContext& ctx) const override {
        const double clearThreshold = rule.thresholdVal - std::fabs(rule.hysteresisVal);
        const bool breach = sample.value > rule.thresholdVal;
        const bool recovered = sample.value <= clearThreshold;

        ctx.hasPrevious = true;
        ctx.lastValue = sample.value;
        ctx.lastTimestampMs = sample.timestampMs;

        return ApplyDebounceAndLatch(
            rule, sample.value, sample.timestampMs, breach, recovered,
            "exceeded HIGH limit", ctx);
    }
};

class LowThresholdStrategy : public IAlarmRuleStrategy {
public:
    AlarmStrategyType GetType() const noexcept override { return AlarmStrategyType::Low; }

    AlarmEvaluationResult Evaluate(const AlarmRule& rule,
                                   const TelemetrySample& sample,
                                   AlarmEvaluationContext& ctx) const override {
        const double clearThreshold = rule.thresholdVal + std::fabs(rule.hysteresisVal);
        const bool breach = sample.value < rule.thresholdVal;
        const bool recovered = sample.value >= clearThreshold;

        ctx.hasPrevious = true;
        ctx.lastValue = sample.value;
        ctx.lastTimestampMs = sample.timestampMs;

        return ApplyDebounceAndLatch(
            rule, sample.value, sample.timestampMs, breach, recovered,
            "dropped below LOW limit", ctx);
    }
};

class RateOfChangeStrategy : public IAlarmRuleStrategy {
public:
    AlarmStrategyType GetType() const noexcept override { return AlarmStrategyType::RateOfChange; }

    AlarmEvaluationResult Evaluate(const AlarmRule& rule,
                                   const TelemetrySample& sample,
                                   AlarmEvaluationContext& ctx) const override {
        if (!ctx.hasPrevious || sample.timestampMs <= ctx.lastTimestampMs) {
            ctx.hasPrevious = true;
            ctx.lastValue = sample.value;
            ctx.lastTimestampMs = sample.timestampMs;
            return AlarmEvaluationResult();
        }

        const double dtSec = static_cast<double>(sample.timestampMs - ctx.lastTimestampMs) / 1000.0;
        const double rate = std::fabs(sample.value - ctx.lastValue) / dtSec;
        const double clearRate = rule.thresholdVal - std::fabs(rule.hysteresisVal);

        ctx.lastValue = sample.value;
        ctx.lastTimestampMs = sample.timestampMs;

        return ApplyDebounceAndLatch(
            rule, rate, sample.timestampMs,
            rate > rule.thresholdVal,
            rate <= clearRate,
            "exceeded rate-of-change limit (units/s)", ctx);
    }
};

class DeadbandStrategy : public IAlarmRuleStrategy {
public:
    AlarmStrategyType GetType() const noexcept override { return AlarmStrategyType::Deadband; }

    AlarmEvaluationResult Evaluate(const AlarmRule& rule,
                                   const TelemetrySample& sample,
                                   AlarmEvaluationContext& ctx) const override {
        const double deviation = std::fabs(sample.value - rule.thresholdVal);
        const double band = std::fabs(rule.hysteresisVal);
        const bool breach = deviation > band;
        const bool recovered = deviation <= (band * 0.8);

        ctx.hasPrevious = true;
        ctx.lastValue = sample.value;
        ctx.lastTimestampMs = sample.timestampMs;

        return ApplyDebounceAndLatch(
            rule, sample.value, sample.timestampMs, breach, recovered,
            "exited target deadband", ctx);
    }
};

class FlatlineStrategy : public IAlarmRuleStrategy {
public:
    AlarmStrategyType GetType() const noexcept override { return AlarmStrategyType::Flatline; }

    AlarmEvaluationResult Evaluate(const AlarmRule& rule,
                                   const TelemetrySample& sample,
                                   AlarmEvaluationContext& ctx) const override {
        const double epsilon = (rule.thresholdVal > 0.0) ? rule.thresholdVal : 1e-6;
        if (!ctx.hasPrevious) {
            ctx.hasPrevious = true;
            ctx.lastValue = sample.value;
            ctx.lastTimestampMs = sample.timestampMs;
            ctx.lastChangeTimestampMs = sample.timestampMs;
            return AlarmEvaluationResult();
        }

        const bool unchanged = std::fabs(sample.value - ctx.lastValue) <= epsilon;
        ctx.lastTimestampMs = sample.timestampMs;

        if (!unchanged) {
            ctx.lastValue = sample.value;
            ctx.lastChangeTimestampMs = sample.timestampMs;
            if (ctx.isLatchedActive) {
                ctx.isLatchedActive = false;
                ctx.isBreaching = false;
                return AlarmEvaluationResult(
                    AlarmAction::Clear, sample.value, "Signal resumed varying");
            }
            return AlarmEvaluationResult();
        }

        const std::int64_t stuckMs = sample.timestampMs - ctx.lastChangeTimestampMs;
        if (!ctx.isLatchedActive && stuckMs >= rule.durationMs) {
            ctx.isLatchedActive = true;
            return AlarmEvaluationResult(
                AlarmAction::Raise,
                sample.value,
                BuildMessage(rule, "flatline / frozen sensor detected", sample.value));
        }
        return AlarmEvaluationResult();
    }
};

}  // namespace

std::unique_ptr<IAlarmRuleStrategy> AlarmRuleStrategyFactory::Create(AlarmStrategyType type) {
    using idms::core::MakeUnique;
    switch (type) {
        case AlarmStrategyType::High:         return MakeUnique<HighThresholdStrategy>();
        case AlarmStrategyType::Low:          return MakeUnique<LowThresholdStrategy>();
        case AlarmStrategyType::RateOfChange: return MakeUnique<RateOfChangeStrategy>();
        case AlarmStrategyType::Deadband:     return MakeUnique<DeadbandStrategy>();
        case AlarmStrategyType::Flatline:     return MakeUnique<FlatlineStrategy>();
        default:                              return MakeUnique<HighThresholdStrategy>();
    }
}

}  // namespace domain
}  // namespace idms
