#ifndef IDMS_INFRA_POLLING_STRATEGIES_H_
#define IDMS_INFRA_POLLING_STRATEGIES_H_

#include <memory>
#include <string>

#include "idms/domain/IPollingStrategy.h"

namespace idms {
namespace infra {

class FixedPollingStrategy : public idms::domain::IPollingStrategy {
public:
    int ComputeNextIntervalMs(int baseIntervalMs,
                              idms::domain::DeviceStatus status,
                              int consecutiveErrors) const noexcept override;
    const char* GetName() const noexcept override { return "FIXED"; }
};

class AdaptivePollingStrategy : public idms::domain::IPollingStrategy {
public:
    int ComputeNextIntervalMs(int baseIntervalMs,
                              idms::domain::DeviceStatus status,
                              int consecutiveErrors) const noexcept override;
    const char* GetName() const noexcept override { return "ADAPTIVE"; }
};

class BurstPollingStrategy : public idms::domain::IPollingStrategy {
public:
    int ComputeNextIntervalMs(int baseIntervalMs,
                              idms::domain::DeviceStatus status,
                              int consecutiveErrors) const noexcept override;
    const char* GetName() const noexcept override { return "BURST"; }
};

class PollingStrategyFactory {
public:
    static std::unique_ptr<idms::domain::IPollingStrategy> Create(const std::string& strategyName);
};

}  // namespace infra
}  // namespace idms

#endif  // IDMS_INFRA_POLLING_STRATEGIES_H_
