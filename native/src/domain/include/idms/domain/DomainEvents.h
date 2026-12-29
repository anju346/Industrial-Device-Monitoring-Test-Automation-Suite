#ifndef IDMS_DOMAIN_EVENTS_H_
#define IDMS_DOMAIN_EVENTS_H_

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "idms/core/Compat.h"
#include "idms/core/ILogger.h"
#include "idms/domain/Entities.h"

namespace idms {
namespace domain {

enum class DomainEventType {
    TelemetryReceived = 0,
    DeviceStateChanged = 1,
    AlarmRaised = 2,
    AlarmUpdated = 3,
    AlarmCleared = 4,
    TestRunUpdated = 5,
    TestStepCompleted = 6,
    ConfigChanged = 7,
    AuthSessionChanged = 8
};

struct DeviceStateChangedPayload {
    std::string deviceId;
    DeviceStatus previousStatus;
    DeviceStatus newStatus;
    std::string reason;
};

struct DomainEvent {
    DomainEventType type;
    std::int64_t timestampMs;
    std::string correlationId;
    std::shared_ptr<const void> payload;

    DomainEvent() : type(DomainEventType::TelemetryReceived), timestampMs(0) {}

    template <typename T>
    static DomainEvent Create(DomainEventType eventType,
                              std::shared_ptr<T> data,
                              std::int64_t tsMs,
                              std::string cid = std::string()) {
        DomainEvent evt;
        evt.type = eventType;
        evt.timestampMs = tsMs;
        evt.correlationId = std::move(cid);
        evt.payload = std::static_pointer_cast<const void>(std::move(data));
        return evt;
    }

    template <typename T>
    std::shared_ptr<const T> As() const noexcept {
        return std::static_pointer_cast<const T>(payload);
    }
};

// Observer pattern interface.
class IEventObserver {
public:
    virtual ~IEventObserver() = default;
    virtual void OnEvent(const DomainEvent& event) = 0;
};

// Thread-safe Observer hub (Subject). Copies subscriber list before invoking
// callbacks so observers can safely subscribe/unsubscribe without deadlocking.
class EventBus : public idms::core::NonMovable {
public:
    typedef std::uint64_t SubscriptionId;

    explicit EventBus(idms::core::ILogger* logger = nullptr);

    SubscriptionId Subscribe(DomainEventType type, IEventObserver* observer);
    SubscriptionId SubscribeAll(IEventObserver* observer);
    SubscriptionId Subscribe(DomainEventType type,
                             std::function<void(const DomainEvent&)> callback);
    void Unsubscribe(SubscriptionId id);

    void Publish(const DomainEvent& event) const;
    std::size_t SubscriberCount() const;

private:
    struct Entry {
        SubscriptionId id;
        bool matchAll;
        DomainEventType type;
        IEventObserver* observer;
        std::function<void(const DomainEvent&)> callback;
    };

    mutable std::mutex mutex_;
    std::vector<Entry> subscribers_;
    SubscriptionId nextId_;
    idms::core::ILogger* logger_;
};

}  // namespace domain
}  // namespace idms

#endif  // IDMS_DOMAIN_EVENTS_H_
