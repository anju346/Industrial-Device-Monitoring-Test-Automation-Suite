#ifndef IDMS_DOMAIN_IPOLLING_STRATEGY_H_
#define IDMS_DOMAIN_IPOLLING_STRATEGY_H_

#include "idms/domain/Entities.h"

namespace idms {
namespace domain {

// Strategy interface controlling adaptive polling cadence per device.
class IPollingStrategy {
public:
    virtual ~IPollingStrategy() = default;

    virtual int ComputeNextIntervalMs(int baseIntervalMs,
                                      DeviceStatus status,
                                      int consecutiveErrors) const noexcept = 0;

    virtual const char* GetName() const noexcept = 0;
};

}  // namespace domain
}  // namespace idms

#endif  // IDMS_DOMAIN_IPOLLING_STRATEGY_H_
