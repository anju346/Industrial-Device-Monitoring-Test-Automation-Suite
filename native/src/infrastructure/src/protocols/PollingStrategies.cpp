#include "idms/infra/protocols/PollingStrategies.h"

#include "idms/core/Compat.h"

namespace idms {
namespace infra {

using idms::core::Clamp;
using idms::core::MakeUnique;
using idms::core::Unused;
using idms::domain::DeviceStatus;
using idms::domain::IPollingStrategy;

namespace {

int ApplyErrorBackoff(int intervalMs, int consecutiveErrors, int maxMs) noexcept {
    if (consecutiveErrors <= 0) {
        return Clamp(intervalMs, 50, maxMs);
    }
    const int shift = Clamp(consecutiveErrors, 1, 5);
    const int backedOff = intervalMs * (1 << shift);
    return Clamp(backedOff, 50, maxMs);
}

}  // namespace

int FixedPollingStrategy::ComputeNextIntervalMs(int baseIntervalMs,
                                                DeviceStatus status,
                                                int consecutiveErrors) const noexcept {
    Unused(status);
    const int safeBase = Clamp(baseIntervalMs, 50, 60000);
    return ApplyErrorBackoff(safeBase, consecutiveErrors, 10000);
}

int AdaptivePollingStrategy::ComputeNextIntervalMs(int baseIntervalMs,
                                                   DeviceStatus status,
                                                   int consecutiveErrors) const noexcept {
    const int safeBase = Clamp(baseIntervalMs, 50, 60000);
    if (consecutiveErrors > 0) {
        return ApplyErrorBackoff(safeBase, consecutiveErrors, 15000);
    }

    switch (status) {
        case DeviceStatus::Fault:
            return Clamp(safeBase / 4, 100, 1000);
        case DeviceStatus::Warning:
            return Clamp(safeBase / 2, 100, 2000);
        case DeviceStatus::Online:
            return safeBase;
        default:
            return Clamp(safeBase * 2, 500, 5000);
    }
}

int BurstPollingStrategy::ComputeNextIntervalMs(int baseIntervalMs,
                                                DeviceStatus status,
                                                int consecutiveErrors) const noexcept {
    Unused(status);
    const int safeBase = Clamp(baseIntervalMs, 50, 60000);
    if (consecutiveErrors > 0) {
        return ApplyErrorBackoff(safeBase, consecutiveErrors, 10000);
    }
    return Clamp(safeBase / 4, 50, 250);
}

std::unique_ptr<IPollingStrategy> PollingStrategyFactory::Create(const std::string& strategyName) {
    if (strategyName == "ADAPTIVE") {
        return MakeUnique<AdaptivePollingStrategy>();
    }
    if (strategyName == "BURST") {
        return MakeUnique<BurstPollingStrategy>();
    }
    return MakeUnique<FixedPollingStrategy>();
}

}  // namespace infra
}  // namespace idms
