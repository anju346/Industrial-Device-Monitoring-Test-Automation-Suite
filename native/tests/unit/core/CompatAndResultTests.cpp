#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "idms/core/Compat.h"
#include "idms/core/Error.h"
#include "idms/core/PlatformHandles.h"
#include "idms/core/TimeUtils.h"

namespace {

using idms::core::Clamp;
using idms::core::CorrelationIdGenerator;
using idms::core::DomainException;
using idms::core::Error;
using idms::core::ErrorCode;
using idms::core::FormatUtcIso8601;
using idms::core::IdmsException;
using idms::core::MakeScopeExit;
using idms::core::MakeUnique;
using idms::core::Result;
using idms::core::SharedLockGuard;
using idms::core::SrwLock;
using idms::core::UniqueLockGuard;

struct NonCopyablePayload {
    explicit NonCopyablePayload(int v) : value(v) {}
    NonCopyablePayload(NonCopyablePayload&&) = default;
    NonCopyablePayload& operator=(NonCopyablePayload&&) = default;
    NonCopyablePayload(const NonCopyablePayload&) = delete;
    NonCopyablePayload& operator=(const NonCopyablePayload&) = delete;
    int value;
};

TEST(CompatAndResultTests, MakeUniqueCreatesObjectAndArray) {
    auto single = MakeUnique<std::string>("IDMS-CORE");
    ASSERT_NE(single, nullptr);
    EXPECT_EQ(*single, "IDMS-CORE");

    auto arr = MakeUnique<int[]>(4U);
    ASSERT_NE(arr, nullptr);
    EXPECT_EQ(arr[0], 0);
    EXPECT_EQ(arr[3], 0);
}

TEST(CompatAndResultTests, ClampRespectsBounds) {
    EXPECT_EQ(Clamp(5, 0, 10), 5);
    EXPECT_EQ(Clamp(-3, 0, 10), 0);
    EXPECT_EQ(Clamp(42, 0, 10), 10);
}

TEST(CompatAndResultTests, ScopeExitRunsUnlessDismissed) {
    int count = 0;
    {
        auto guard = MakeScopeExit([&count]() { ++count; });
        EXPECT_EQ(count, 0);
    }
    EXPECT_EQ(count, 1);

    {
        auto guard = MakeScopeExit([&count]() { ++count; });
        guard.Dismiss();
    }
    EXPECT_EQ(count, 1);
}

TEST(CompatAndResultTests, ResultSupportsMoveOnlyOkAndErrorPaths) {
    Result<NonCopyablePayload> ok = Result<NonCopyablePayload>::Ok(NonCopyablePayload(99));
    EXPECT_TRUE(ok.IsOk());
    EXPECT_FALSE(ok.IsError());
    EXPECT_TRUE(static_cast<bool>(ok));
    EXPECT_EQ(ok.Value().value, 99);

    NonCopyablePayload extracted = ok.TakeValue();
    EXPECT_EQ(extracted.value, 99);

    Result<int> err = Result<int>::Err(ErrorCode::NotFound, "Device missing", "DEV-001");
    EXPECT_FALSE(err.IsOk());
    EXPECT_TRUE(err.IsError());
    EXPECT_EQ(err.GetError().code, ErrorCode::NotFound);
    EXPECT_NE(err.GetError().Format().find("NOT_FOUND"), std::string::npos);
    EXPECT_THROW(err.Value(), IdmsException);
}

TEST(CompatAndResultTests, VoidResultSignalsSuccessAndFailure) {
    Result<void> ok = Result<void>::Ok();
    EXPECT_TRUE(ok.IsOk());
    EXPECT_FALSE(ok.GetError().HasError());

    Result<void> fail = Result<void>::Err(Error(ErrorCode::Forbidden, "Denied"));
    EXPECT_TRUE(fail.IsError());
    EXPECT_EQ(fail.GetError().code, ErrorCode::Forbidden);
}

TEST(CompatAndResultTests, ScopedExceptionCarriesErrorCode) {
    try {
        throw DomainException(ErrorCode::InvalidState, "Cannot poll while offline", "DEV-002");
    } catch (const IdmsException& ex) {
        EXPECT_EQ(ex.GetCode(), ErrorCode::InvalidState);
        EXPECT_EQ(ex.GetError().context, "DEV-002");
        return;
    }
    FAIL() << "Expected DomainException to be caught as IdmsException";
}

TEST(CompatAndResultTests, FormatUtcIso8601ProducesExpectedEpochString) {
    EXPECT_EQ(FormatUtcIso8601(0), "1970-01-01T00:00:00.000Z");
    EXPECT_EQ(FormatUtcIso8601(1005), "1970-01-01T00:00:01.005Z");
}

TEST(CompatAndResultTests, CorrelationIdsAreUnique) {
    std::unordered_set<std::string> ids;
    for (int i = 0; i < 200; ++i) {
        const std::string cid = CorrelationIdGenerator::Next("TST");
        EXPECT_EQ(cid.find("TST-"), 0U);
        EXPECT_TRUE(ids.insert(cid).second);
    }
}

TEST(CompatAndResultTests, SrwLockGuardsCompileAndProtectSharedData) {
    SrwLock lock;
    int sharedValue = 0;
    {
        UniqueLockGuard writeGuard(lock);
        sharedValue = 42;
    }
    {
        SharedLockGuard readGuard(lock);
        EXPECT_EQ(sharedValue, 42);
    }
}

}  // namespace
