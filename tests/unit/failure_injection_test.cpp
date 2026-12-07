#include <gtest/gtest.h>

#include <chrono>
#include <memory>

#include "seatwise/domain/BookingSaga.hpp"
#include "seatwise/domain/InMemoryRepositories.hpp"
#include "seatwise/messaging/Workers.hpp"
#include "seatwise/observability/CircuitBreaker.hpp"

namespace {

using namespace seatwise::domain;
using namespace seatwise::messaging;
using namespace seatwise::observability;

class FakeClock final : public IClock {
  public:
    explicit FakeClock(UtcTimePoint initial) : now_(initial) {}
    [[nodiscard]] UtcTimePoint NowUtc() const override { return now_; }
    void Advance(std::chrono::seconds delta) { now_ += delta; }

  private:
    UtcTimePoint now_;
};

class FailingBookingRepository final : public IBookingRepository {
  public:
    bool db_down{true};
    Result<void> Save(const Booking& booking) override {
        if (db_down) {
            return Result<void>::Err({ErrorCode::Conflict, "PostgreSQL connection refused"});
        }
        bookings_.insert_or_assign(booking.Id().Value(), booking);
        return Result<void>::Ok();
    }
    [[nodiscard]] std::optional<Booking> FindById(const BookingId& id) const override {
        auto it = bookings_.find(id.Value());
        return it == bookings_.end() ? std::nullopt : std::optional<Booking>(it->second);
    }
    [[nodiscard]] std::optional<Booking> FindByReservationId(
        const ReservationId&) const override {
        return std::nullopt;
    }
    [[nodiscard]] std::vector<Booking> FindByUser(const UserId&) const override { return {}; }

  private:
    std::map<std::string, Booking> bookings_;
};

TEST(FailureInjectionTest, PostgresDowntimePreventsPartialBookingAndRecovers) {
    FakeClock clock(UtcTimePoint(std::chrono::seconds(1'700'000'000)));
    DomainEventBus bus;
    FailingBookingRepository failing_repo;
    BookingService booking_svc(failing_repo, clock, bus);

    std::vector<BookingItem> items = {
        BookingItem(SeatId("s-1"), "A-1", Money(10000, Currency::INR))};
    auto res1 = booking_svc.CreateBooking(
        BookingId("b-db-down"), UserId("u-1"), ShowId("sh-1"), items, Money(10000, Currency::INR));
    ASSERT_TRUE(res1.IsErr());
    EXPECT_FALSE(failing_repo.FindById(BookingId("b-db-down")).has_value());

    // Recover PostgreSQL
    failing_repo.db_down = false;
    auto res2 = booking_svc.CreateBooking(
        BookingId("b-db-down"), UserId("u-1"), ShowId("sh-1"), items, Money(10000, Currency::INR));
    EXPECT_TRUE(res2.IsOk());
}

TEST(FailureInjectionTest, NotificationWorkerCrashBeforeInboxCommitRecoversOnRedelivery) {
    InMemoryInboxDeduplicator inbox;
    class NoopDlq final : public IEventBrokerProducer {
      public:
        Result<void> Publish(const std::string&, const std::string&, const EventEnvelope&) override {
            return Result<void>::Ok();
        }
    } dlq;

    ReliableConsumerDispatcher dispatcher(inbox, dlq, 1);

    // Simulate worker crash before completing Handle
    class CrashingWorker final : public IEventHandler {
      public:
        bool crash_next{true};
        [[nodiscard]] std::string ConsumerGroup() const override { return "notif"; }
        Result<void> Handle(const EventEnvelope&) override {
            if (crash_next) {
                crash_next = false;
                return Result<void>::Err({ErrorCode::Conflict, "Worker process crashed"});
            }
            return Result<void>::Ok();
        }
    } crashing;

    EventEnvelope ev;
    ev.event_id = "evt-crash-1";
    ev.event_type = EventType::BookingConfirmed;
    ev.booking_id = "bk-1";

    const auto r1 = dispatcher.Dispatch(crashing, ev);
    EXPECT_TRUE(r1.sent_to_dlq);
    EXPECT_FALSE(inbox.IsProcessed("evt-crash-1", "notif"));

    // Worker restarts and processes redelivered event cleanly
    MockEmailProvider email;
    NotificationWorker recovered(email);
    ev.user_id = "u-1";
    ev.seat_labels = {"A-1"};
    const auto r2 = dispatcher.Dispatch(recovered, ev);
    EXPECT_TRUE(r2.offset_committed);
    EXPECT_FALSE(r2.sent_to_dlq);
    EXPECT_EQ(email.SentEmails().size(), 1u);
}

TEST(FailureInjectionTest, NetworkTimeoutTripsCircuitBreakerAndRecovers) {
    FakeClock clock(UtcTimePoint(std::chrono::seconds(1'700'000'000)));
    CircuitBreaker cb(clock, 3, std::chrono::seconds(10));

    for (int i = 0; i < 3; ++i) {
        (void)cb.Execute([]() { return Result<int>::Err({ErrorCode::Conflict, "RPC timeout"}); });
    }
    EXPECT_EQ(cb.State(), CircuitState::Open);

    clock.Advance(std::chrono::seconds(11));
    EXPECT_EQ(cb.State(), CircuitState::HalfOpen);
    auto ok = cb.Execute([]() { return Result<int>::Ok(200); });
    EXPECT_TRUE(ok.IsOk());
    EXPECT_EQ(cb.State(), CircuitState::Closed);
}

}  // namespace
