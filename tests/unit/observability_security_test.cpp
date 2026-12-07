#include <gtest/gtest.h>

#include <chrono>
#include <string>

#include "seatwise/observability/CircuitBreaker.hpp"
#include "seatwise/observability/LoggerAndTrace.hpp"
#include "seatwise/observability/Metrics.hpp"

namespace {

using namespace seatwise::domain;
using namespace seatwise::observability;

class FakeClock final : public IClock {
  public:
    explicit FakeClock(UtcTimePoint initial) : now_(initial) {}
    [[nodiscard]] UtcTimePoint NowUtc() const override { return now_; }
    void Advance(std::chrono::seconds delta) { now_ += delta; }

  private:
    UtcTimePoint now_;
};

TEST(ObservabilityTest, MasksSensitiveFieldsInStructuredJsonLogs) {
    const auto trace = TraceContext::FromHeaders(
        "00-4bf92f3577b34da6a3ce929d0e0e4736-00f067aa0ba902b7-01", "req-42");

    EXPECT_EQ(trace.trace_id, "4bf92f3577b34da6a3ce929d0e0e4736");
    EXPECT_EQ(trace.correlation_id, "req-42");

    const std::string json = StructuredJsonLogger::FormatJson(
        "info",
        "auth-service",
        "User login attempt",
        trace,
        {
            {"user_id", "u-1"},
            {"password", "MySecret123!"},
            {"jwt_secret", "super-secret-signing-key"},
            {"card_number", "4111-xxxx-xxxx-1111"},
            {"authorization", "Bearer eyJhbGciOi..."},
        });

    EXPECT_NE(json.find("\"user_id\":\"u-1\""), std::string::npos);
    EXPECT_EQ(json.find("MySecret123!"), std::string::npos);
    EXPECT_EQ(json.find("super-secret-signing-key"), std::string::npos);
    EXPECT_EQ(json.find("4111-xxxx-xxxx-1111"), std::string::npos);
    EXPECT_EQ(json.find("eyJhbGciOi"), std::string::npos);
    EXPECT_NE(json.find("***REDACTED***"), std::string::npos);
}

TEST(ObservabilityTest, RendersPrometheusMetricsForAllTrackedDimensions) {
    MetricsRegistry metrics;
    metrics.IncHttpRequest("/api/v1/bookings", 201);
    metrics.IncHttpRequest("/api/v1/bookings", 409);
    metrics.ObserveHttpLatencyMs(25.0);
    metrics.IncBookingOutcome("success");
    metrics.IncPaymentOutcome("success");
    metrics.IncSeatReservationConflict();
    metrics.IncReservationExpiry(3);
    metrics.RecordRedisCache(true);
    metrics.RecordRedisCache(false);
    metrics.SetKafkaConsumerLag(12);
    metrics.SetDbPoolUsage(4, 16);

    const std::string prom = metrics.RenderPrometheus();
    EXPECT_NE(prom.find("seatwise_http_requests_total"), std::string::npos);
    EXPECT_NE(prom.find("seatwise_http_errors_total"), std::string::npos);
    EXPECT_NE(prom.find("seatwise_http_request_duration_seconds_bucket"), std::string::npos);
    EXPECT_NE(prom.find("seatwise_bookings_total{outcome=\"success\"} 1"), std::string::npos);
    EXPECT_NE(prom.find("seatwise_payments_total{outcome=\"success\"} 1"), std::string::npos);
    EXPECT_NE(prom.find("seatwise_seat_reservation_conflicts_total 1"), std::string::npos);
    EXPECT_NE(prom.find("seatwise_reservation_expiries_total 3"), std::string::npos);
    EXPECT_NE(prom.find("seatwise_redis_cache_requests_total{result=\"hit\"} 1"), std::string::npos);
    EXPECT_NE(prom.find("seatwise_kafka_consumer_lag 12"), std::string::npos);
    EXPECT_NE(prom.find("seatwise_db_pool_active_connections 4"), std::string::npos);
}

TEST(ReliabilityTest, CircuitBreakerOpensOnFailuresAndRecoversViaHalfOpen) {
    FakeClock clock(UtcTimePoint(std::chrono::seconds(1'700'000'000)));
    CircuitBreaker cb(clock, 2, std::chrono::seconds(15));

    EXPECT_EQ(cb.State(), CircuitState::Closed);

    // 2 failures trip the circuit to OPEN
    (void)cb.Execute([]() { return Result<int>::Err({ErrorCode::Conflict, "timeout"}); });
    (void)cb.Execute([]() { return Result<int>::Err({ErrorCode::Conflict, "timeout"}); });
    EXPECT_EQ(cb.State(), CircuitState::Open);

    // Calls while OPEN fail fast without executing lambda
    bool invoked = false;
    auto fast_fail = cb.Execute([&]() {
        invoked = true;
        return Result<int>::Ok(1);
    });
    EXPECT_FALSE(invoked);
    EXPECT_TRUE(fast_fail.IsErr());

    // Advance past cooldown -> HALF_OPEN -> probe succeeds -> CLOSED
    clock.Advance(std::chrono::seconds(16));
    EXPECT_EQ(cb.State(), CircuitState::HalfOpen);
    auto probe = cb.Execute([]() { return Result<int>::Ok(42); });
    EXPECT_TRUE(probe.IsOk());
    EXPECT_EQ(cb.State(), CircuitState::Closed);
}

TEST(SecurityTest, ValidatesUuidFormat) {
    EXPECT_TRUE(InputValidator::IsValidUuid("ffffffff-ffff-ffff-ffff-ffffffffffff"));
    EXPECT_FALSE(InputValidator::IsValidUuid("not-a-uuid"));
    EXPECT_FALSE(InputValidator::IsValidUuid("'; DROP TABLE users; --"));
}

}  // namespace
