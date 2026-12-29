#include <gtest/gtest.h>

#include <atomic>
#include <stdexcept>

#include "idms/domain/DomainEvents.h"

namespace {

using idms::domain::DeviceStateChangedPayload;
using idms::domain::DeviceStatus;
using idms::domain::DomainEvent;
using idms::domain::DomainEventType;
using idms::domain::EventBus;
using idms::domain::IEventObserver;

TEST(EventBusTests, DispatchesTypedPayloadAndSupportsReEntrantUnsubscribe) {
    EventBus bus;
    int seenCount = 0;
    EventBus::SubscriptionId id = 0U;

    id = bus.Subscribe(DomainEventType::DeviceStateChanged, [&](const DomainEvent& evt) {
        auto payload = evt.As<DeviceStateChangedPayload>();
        ASSERT_NE(payload, nullptr);
        EXPECT_EQ(payload->deviceId, "DEV-PLC-1");
        EXPECT_EQ(payload->newStatus, DeviceStatus::Online);
        ++seenCount;
        // Re-entrant unsubscribe must not deadlock.
        bus.Unsubscribe(id);
    });

    auto payload = std::make_shared<DeviceStateChangedPayload>();
    payload->deviceId = "DEV-PLC-1";
    payload->previousStatus = DeviceStatus::Connecting;
    payload->newStatus = DeviceStatus::Online;
    payload->reason = "Connected";

    DomainEvent event = DomainEvent::Create(
        DomainEventType::DeviceStateChanged, payload, 12345, "CID-1");

    bus.Publish(event);
    bus.Publish(event);

    EXPECT_EQ(seenCount, 1);
    EXPECT_EQ(bus.SubscriberCount(), 0U);
}

TEST(EventBusTests, IsolatesThrowingObserverSoOthersReceiveEvents) {
    EventBus bus;
    std::atomic<int> healthyCount(0);

    bus.Subscribe(DomainEventType::AlarmRaised, [](const DomainEvent&) {
        throw std::runtime_error("observer failure");
    });
    bus.Subscribe(DomainEventType::AlarmRaised, [&healthyCount](const DomainEvent&) {
        healthyCount.fetch_add(1);
    });

    DomainEvent event;
    event.type = DomainEventType::AlarmRaised;
    bus.Publish(event);

    EXPECT_EQ(healthyCount.load(), 1);
}

}  // namespace
