#include <gtest/gtest.h>

#include "idms/domain/IAlarmRuleStrategy.h"

namespace {

using idms::domain::AlarmAction;
using idms::domain::AlarmEvaluationContext;
using idms::domain::AlarmRule;
using idms::domain::AlarmRuleStrategyFactory;
using idms::domain::AlarmStrategyType;
using idms::domain::TelemetrySample;

TEST(AlarmRuleStrategyTests, HighThresholdAppliesDebounceAndHysteresis) {
    AlarmRule rule;
    rule.deviceId = "DEV-1";
    rule.metricKey = "temp_c";
    rule.strategyType = AlarmStrategyType::High;
    rule.thresholdVal = 80.0;
    rule.hysteresisVal = 5.0;
    rule.durationMs = 1000;

    auto strategy = AlarmRuleStrategyFactory::Create(rule.strategyType);
    AlarmEvaluationContext ctx;

    EXPECT_EQ(strategy->Evaluate(rule, TelemetrySample("DEV-1", "temp_c", 85.0, 0), ctx).action,
              AlarmAction::None);
    EXPECT_EQ(strategy->Evaluate(rule, TelemetrySample("DEV-1", "temp_c", 86.0, 500), ctx).action,
              AlarmAction::None);
    EXPECT_EQ(strategy->Evaluate(rule, TelemetrySample("DEV-1", "temp_c", 88.0, 1000), ctx).action,
              AlarmAction::Raise);

    // Still latched inside hysteresis band (75..80).
    EXPECT_EQ(strategy->Evaluate(rule, TelemetrySample("DEV-1", "temp_c", 77.0, 1500), ctx).action,
              AlarmAction::None);
    // Clears at <= 75.
    EXPECT_EQ(strategy->Evaluate(rule, TelemetrySample("DEV-1", "temp_c", 74.5, 2000), ctx).action,
              AlarmAction::Clear);
}

TEST(AlarmRuleStrategyTests, LowThresholdRaisesAndClears) {
    AlarmRule rule;
    rule.strategyType = AlarmStrategyType::Low;
    rule.thresholdVal = 10.0;
    rule.hysteresisVal = 2.0;
    rule.durationMs = 0;

    auto strategy = AlarmRuleStrategyFactory::Create(rule.strategyType);
    AlarmEvaluationContext ctx;

    EXPECT_EQ(strategy->Evaluate(rule, TelemetrySample("D", "v", 8.0, 100), ctx).action,
              AlarmAction::Raise);
    EXPECT_EQ(strategy->Evaluate(rule, TelemetrySample("D", "v", 11.0, 200), ctx).action,
              AlarmAction::None);
    EXPECT_EQ(strategy->Evaluate(rule, TelemetrySample("D", "v", 12.5, 300), ctx).action,
              AlarmAction::Clear);
}

TEST(AlarmRuleStrategyTests, RateOfChangeDetectsRapidSpike) {
    AlarmRule rule;
    rule.strategyType = AlarmStrategyType::RateOfChange;
    rule.thresholdVal = 10.0;  // units / sec
    rule.hysteresisVal = 2.0;
    rule.durationMs = 0;

    auto strategy = AlarmRuleStrategyFactory::Create(rule.strategyType);
    AlarmEvaluationContext ctx;

    EXPECT_EQ(strategy->Evaluate(rule, TelemetrySample("D", "p", 50.0, 0), ctx).action,
              AlarmAction::None);
    // Delta 25 in 1s => rate 25 > 10.
    auto res = strategy->Evaluate(rule, TelemetrySample("D", "p", 75.0, 1000), ctx);
    EXPECT_EQ(res.action, AlarmAction::Raise);
    EXPECT_DOUBLE_EQ(res.measuredValue, 25.0);
}

TEST(AlarmRuleStrategyTests, DeadbandDetectsDeviationOutsideBand) {
    AlarmRule rule;
    rule.strategyType = AlarmStrategyType::Deadband;
    rule.thresholdVal = 24.0;   // nominal 24V
    rule.hysteresisVal = 1.0;   // +/- 1V allowed
    rule.durationMs = 0;

    auto strategy = AlarmRuleStrategyFactory::Create(rule.strategyType);
    AlarmEvaluationContext ctx;

    EXPECT_EQ(strategy->Evaluate(rule, TelemetrySample("D", "v", 24.8, 0), ctx).action,
              AlarmAction::None);
    EXPECT_EQ(strategy->Evaluate(rule, TelemetrySample("D", "v", 25.5, 100), ctx).action,
              AlarmAction::Raise);
    EXPECT_EQ(strategy->Evaluate(rule, TelemetrySample("D", "v", 24.2, 200), ctx).action,
              AlarmAction::Clear);
}

TEST(AlarmRuleStrategyTests, FlatlineDetectsFrozenSensorAndClearsOnChange) {
    AlarmRule rule;
    rule.strategyType = AlarmStrategyType::Flatline;
    rule.thresholdVal = 0.01;   // epsilon
    rule.durationMs = 2000;

    auto strategy = AlarmRuleStrategyFactory::Create(rule.strategyType);
    AlarmEvaluationContext ctx;

    EXPECT_EQ(strategy->Evaluate(rule, TelemetrySample("D", "t", 40.0, 0), ctx).action,
              AlarmAction::None);
    EXPECT_EQ(strategy->Evaluate(rule, TelemetrySample("D", "t", 40.0, 1000), ctx).action,
              AlarmAction::None);
    EXPECT_EQ(strategy->Evaluate(rule, TelemetrySample("D", "t", 40.0, 2000), ctx).action,
              AlarmAction::Raise);
    EXPECT_EQ(strategy->Evaluate(rule, TelemetrySample("D", "t", 41.0, 2500), ctx).action,
              AlarmAction::Clear);
}

}  // namespace
