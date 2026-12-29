#include <gtest/gtest.h>

#include "idms/domain/TestRunStateMachine.h"

namespace {

using idms::domain::TestRunEvent;
using idms::domain::TestRunStateMachine;
using idms::domain::TestRunStatus;

TEST(TestRunStateMachineTests, SupportsPauseResumePassAndReset) {
    TestRunStateMachine sm;
    EXPECT_EQ(sm.GetStatus(), TestRunStatus::Idle);
    EXPECT_FALSE(sm.IsActive());
    EXPECT_FALSE(sm.IsTerminal());

    ASSERT_TRUE(sm.ApplyEvent(TestRunEvent::Enqueue).IsOk());
    EXPECT_EQ(sm.GetStatus(), TestRunStatus::Queued);
    EXPECT_TRUE(sm.IsActive());

    ASSERT_TRUE(sm.ApplyEvent(TestRunEvent::Start).IsOk());
    ASSERT_TRUE(sm.ApplyEvent(TestRunEvent::Pause).IsOk());
    EXPECT_EQ(sm.GetStatus(), TestRunStatus::Paused);

    ASSERT_TRUE(sm.ApplyEvent(TestRunEvent::Resume).IsOk());
    EXPECT_EQ(sm.GetStatus(), TestRunStatus::Running);

    ASSERT_TRUE(sm.ApplyEvent(TestRunEvent::Succeed).IsOk());
    EXPECT_EQ(sm.GetStatus(), TestRunStatus::Passed);
    EXPECT_TRUE(sm.IsTerminal());
    EXPECT_FALSE(sm.IsActive());

    // Cannot pause terminal run.
    EXPECT_TRUE(sm.ApplyEvent(TestRunEvent::Pause).IsError());

    ASSERT_TRUE(sm.ApplyEvent(TestRunEvent::Reset).IsOk());
    EXPECT_EQ(sm.GetStatus(), TestRunStatus::Idle);
}

TEST(TestRunStateMachineTests, HandlesAbortFlowFromRunningAndPaused) {
    TestRunStateMachine sm;
    ASSERT_TRUE(sm.ApplyEvent(TestRunEvent::Enqueue).IsOk());
    ASSERT_TRUE(sm.ApplyEvent(TestRunEvent::Start).IsOk());
    ASSERT_TRUE(sm.ApplyEvent(TestRunEvent::AbortRequested).IsOk());
    EXPECT_EQ(sm.GetStatus(), TestRunStatus::Aborting);
    EXPECT_TRUE(sm.ApplyEvent(TestRunEvent::Succeed).IsError());
    ASSERT_TRUE(sm.ApplyEvent(TestRunEvent::AbortCompleted).IsOk());
    EXPECT_EQ(sm.GetStatus(), TestRunStatus::Aborted);
    EXPECT_TRUE(sm.IsTerminal());
}

}  // namespace
