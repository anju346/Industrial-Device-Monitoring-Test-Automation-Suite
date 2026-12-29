#include <gtest/gtest.h>

#include "idms/domain/DeviceStateMachine.h"

namespace {

using idms::core::ErrorCode;
using idms::domain::DeviceEvent;
using idms::domain::DeviceStateMachine;
using idms::domain::DeviceStatus;

TEST(DeviceStateMachineTests, WalksNominalConnectFaultRecoverDisconnectLifecycle) {
    DeviceStateMachine sm;
    EXPECT_EQ(sm.GetStatus(), DeviceStatus::Disconnected);
    EXPECT_FALSE(sm.CanPoll());
    EXPECT_FALSE(sm.CanRunTests());

    ASSERT_TRUE(sm.ApplyEvent(DeviceEvent::ConnectRequested).IsOk());
    EXPECT_EQ(sm.GetStatus(), DeviceStatus::Connecting);

    ASSERT_TRUE(sm.ApplyEvent(DeviceEvent::ConnectSucceeded).IsOk());
    EXPECT_EQ(sm.GetStatus(), DeviceStatus::Online);
    EXPECT_TRUE(sm.CanPoll());
    EXPECT_TRUE(sm.CanRunTests());

    ASSERT_TRUE(sm.ApplyEvent(DeviceEvent::WarningDetected).IsOk());
    EXPECT_EQ(sm.GetStatus(), DeviceStatus::Warning);
    EXPECT_TRUE(sm.CanPoll());
    EXPECT_TRUE(sm.CanRunTests());

    ASSERT_TRUE(sm.ApplyEvent(DeviceEvent::FaultDetected).IsOk());
    EXPECT_EQ(sm.GetStatus(), DeviceStatus::Fault);
    EXPECT_TRUE(sm.IsFaulted());
    EXPECT_TRUE(sm.CanPoll());
    EXPECT_FALSE(sm.CanRunTests());

    ASSERT_TRUE(sm.ApplyEvent(DeviceEvent::Recovered).IsOk());
    EXPECT_EQ(sm.GetStatus(), DeviceStatus::Online);

    ASSERT_TRUE(sm.ApplyEvent(DeviceEvent::DisconnectRequested).IsOk());
    EXPECT_EQ(sm.GetStatus(), DeviceStatus::Disconnecting);
    ASSERT_TRUE(sm.ApplyEvent(DeviceEvent::DisconnectCompleted).IsOk());
    EXPECT_EQ(sm.GetStatus(), DeviceStatus::Disconnected);
}

TEST(DeviceStateMachineTests, RejectsIllegalTransitionsWithoutMutatingState) {
    DeviceStateMachine sm;
    auto bad1 = sm.ApplyEvent(DeviceEvent::FaultDetected);
    EXPECT_TRUE(bad1.IsError());
    EXPECT_EQ(bad1.GetError().code, ErrorCode::InvalidState);
    EXPECT_EQ(sm.GetStatus(), DeviceStatus::Disconnected);

    ASSERT_TRUE(sm.ApplyEvent(DeviceEvent::EnterMaintenance).IsOk());
    EXPECT_EQ(sm.GetStatus(), DeviceStatus::Maintenance);
    EXPECT_FALSE(sm.CanPoll());

    auto bad2 = sm.ApplyEvent(DeviceEvent::ConnectRequested);
    EXPECT_TRUE(bad2.IsError());
    EXPECT_EQ(sm.GetStatus(), DeviceStatus::Maintenance);

    ASSERT_TRUE(sm.ApplyEvent(DeviceEvent::ExitMaintenance).IsOk());
    EXPECT_EQ(sm.GetStatus(), DeviceStatus::Disconnected);
}

}  // namespace
