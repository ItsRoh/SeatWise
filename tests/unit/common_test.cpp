#include <gtest/gtest.h>

#include "seatwise/common/Config.hpp"
#include "seatwise/common/Result.hpp"

namespace {

using seatwise::common::DomainError;
using seatwise::common::ErrorCode;
using seatwise::common::Result;

TEST(ResultTest, ReturnsValueWhenOk) {
    const auto res = Result<int>::Ok(42);
    EXPECT_TRUE(res.IsOk());
    EXPECT_FALSE(res.IsErr());
    EXPECT_EQ(res.Value(), 42);
}

TEST(ResultTest, ReturnsErrorWhenErr) {
    const auto res =
        Result<int>::Err(DomainError{ErrorCode::SeatUnavailable, "Seat A1 already reserved"});
    EXPECT_FALSE(res.IsOk());
    EXPECT_TRUE(res.IsErr());
    EXPECT_EQ(res.Error().code, ErrorCode::SeatUnavailable);
    EXPECT_EQ(res.Error().message, "Seat A1 already reserved");
}

TEST(ResultTest, VoidResultSupportsOkAndErr) {
    const auto ok = Result<void>::Ok();
    EXPECT_TRUE(ok.IsOk());

    const auto err = Result<void>::Err(DomainError{ErrorCode::Conflict, "Duplicate request"});
    EXPECT_TRUE(err.IsErr());
    EXPECT_EQ(err.Error().code, ErrorCode::Conflict);
}

}  // namespace
