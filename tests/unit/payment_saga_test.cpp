#include <gtest/gtest.h>

#include <chrono>
#include <memory>

#include "seatwise/domain/BookingSaga.hpp"
#include "seatwise/domain/InMemoryRepositories.hpp"

namespace {

using namespace seatwise::domain;

class FakeClock final : public IClock {
  public:
    explicit FakeClock(UtcTimePoint initial) : now_(initial) {}
    [[nodiscard]] UtcTimePoint NowUtc() const override { return now_; }
    void Advance(std::chrono::seconds delta) { now_ += delta; }

  private:
    UtcTimePoint now_;
};

class CountingGatewayDecorator final : public IPaymentGateway {
  public:
    explicit CountingGatewayDecorator(std::unique_ptr<IPaymentGateway> inner)
        : inner_(std::move(inner)) {}

    [[nodiscard]] std::string Name() const override { return inner_->Name(); }
    [[nodiscard]] GatewayChargeResult Charge(const PaymentId& pid, Money amount) override {
        ++charge_calls;
        return inner_->Charge(pid, amount);
    }
    [[nodiscard]] GatewayStatusResult QueryStatus(const std::string& tx_id) override {
        ++query_calls;
        return inner_->QueryStatus(tx_id);
    }
    [[nodiscard]] GatewayRefundResult Refund(const std::string& tx_id, Money amount) override {
        ++refund_calls;
        return inner_->Refund(tx_id, amount);
    }

    int charge_calls{0};
    int query_calls{0};
    int refund_calls{0};

  private:
    std::unique_ptr<IPaymentGateway> inner_;
};

struct SagaFixture {
    FakeClock clock{UtcTimePoint(std::chrono::seconds(1'700'000'000))};
    DomainEventBus event_bus;
    InMemoryEventRepository event_repo;
    InMemorySeatInventoryRepository seat_repo;
    InMemoryReservationRepository res_repo;
    InMemoryBookingRepository booking_repo;
    InMemoryPaymentRepository payment_repo;
    InMemoryIdempotencyStore idempotency;
    InMemoryWebhookDeduplicator webhook_dedup;
    InMemoryPaymentAuditLog audit_log;

    EventService event_svc{event_repo, seat_repo};
    SeatInventoryService inventory_svc{seat_repo, res_repo, clock, event_bus};
    BookingService booking_svc{booking_repo, clock, event_bus};

    BookingId HoldOneSeat(const std::string& booking_id, const std::string& res_id) {
        (void)event_svc.CreateVenue(
            Venue(VenueId("v-1"), UserId("org-1"), "Arena", "Bengaluru", "MG Road"));
        std::vector<Seat> seats = {
            Seat(SeatId("s-1"), AuditoriumId("a-1"), SeatTier::Vip, "A", 1, 1.5)};
        (void)event_svc.CreateAuditorium(
            Auditorium(AuditoriumId("a-1"), VenueId("v-1"), "Audi 1", seats));
        (void)event_svc.CreateEvent(Event(EventId("ev-1"),
                                          UserId("org-1"),
                                          "Concert",
                                          EventCategory::Concert,
                                          "Live",
                                          std::chrono::minutes(120)));
        const auto start = clock.NowUtc() + std::chrono::hours(24);
        (void)event_svc.ScheduleShow(Show(ShowId("sh-1"),
                                          EventId("ev-1"),
                                          AuditoriumId("a-1"),
                                          start,
                                          start + std::chrono::hours(2),
                                          Money(10000, Currency::INR)));
        (void)event_svc.PublishShow(ShowId("sh-1"));

        auto hold = inventory_svc.HoldSeats(
            ReservationId(res_id), ShowId("sh-1"), UserId("u-1"), {SeatId("s-1")});
        std::vector<BookingItem> items = {
            BookingItem(SeatId("s-1"), "A-1", Money(15000, Currency::INR))};
        (void)booking_svc.CreateBooking(
            BookingId(booking_id), UserId("u-1"), ShowId("sh-1"), items, Money(15000, Currency::INR));
        (void)booking_svc.AttachHold(
            BookingId(booking_id), ReservationId(res_id), hold.Value().ExpiresAt());
        return BookingId(booking_id);
    }
};

TEST(PaymentGatewayFactoryTest, CreatesUpiCardAndFailureGateways) {
    auto upi = PaymentGatewayFactory::Create(PaymentGatewayMode::Upi);
    EXPECT_EQ(upi->Name(), "MockUPIGateway");
    EXPECT_TRUE(upi->Charge(PaymentId("p-1"), Money(1000, Currency::INR)).succeeded);

    auto card = PaymentGatewayFactory::Create(PaymentGatewayMode::Card);
    EXPECT_EQ(card->Name(), "MockCardGateway");
    EXPECT_TRUE(card->Charge(PaymentId("p-2"), Money(1000, Currency::INR)).succeeded);

    auto fail = PaymentGatewayFactory::Create(PaymentGatewayMode::AlwaysFail);
    EXPECT_EQ(fail->Name(), "MockPaymentFailureGateway");
    EXPECT_FALSE(fail->Charge(PaymentId("p-3"), Money(1000, Currency::INR)).succeeded);
}

TEST(BookingSagaTest, IdempotentPaymentPreventsDuplicateGatewayCharges) {
    SagaFixture fx;
    const auto bid = fx.HoldOneSeat("b-1", "r-1");

    auto gw_raw = std::make_unique<CountingGatewayDecorator>(
        PaymentGatewayFactory::Create(PaymentGatewayMode::Upi));
    auto* gw_ptr = gw_raw.get();

    BookingSagaOrchestrator saga(fx.payment_repo,
                                 std::move(gw_raw),
                                 fx.booking_svc,
                                 fx.inventory_svc,
                                 fx.idempotency,
                                 fx.webhook_dedup,
                                 fx.audit_log,
                                 fx.clock,
                                 fx.event_bus);

    auto first = saga.ExecutePaymentStep(bid, PaymentId("p-1"), "idem-key-1");
    ASSERT_TRUE(first.IsOk());
    EXPECT_EQ(first.Value().Status(), PaymentStatus::Succeeded);

    // Retry with same idempotency key -> must NOT call gateway again
    auto second = saga.ExecutePaymentStep(bid, PaymentId("p-2"), "idem-key-1");
    ASSERT_TRUE(second.IsOk());
    EXPECT_EQ(second.Value().Id(), PaymentId("p-1"));
    EXPECT_EQ(gw_ptr->charge_calls, 1);

    auto booking = fx.booking_svc.GetBooking(bid);
    EXPECT_EQ(booking.Value().Status(), BookingStatus::Confirmed);
    EXPECT_GE(fx.audit_log.FindByPayment(PaymentId("p-1")).size(), 2u);
}

TEST(BookingSagaTest, FailedPaymentCompensatesAndReleasesHeldSeats) {
    SagaFixture fx;
    const auto bid = fx.HoldOneSeat("b-fail", "r-fail");

    BookingSagaOrchestrator saga(fx.payment_repo,
                                 PaymentGatewayFactory::Create(PaymentGatewayMode::AlwaysFail),
                                 fx.booking_svc,
                                 fx.inventory_svc,
                                 fx.idempotency,
                                 fx.webhook_dedup,
                                 fx.audit_log,
                                 fx.clock,
                                 fx.event_bus);

    auto res = saga.ExecutePaymentStep(bid, PaymentId("p-fail"), "idem-fail");
    ASSERT_TRUE(res.IsErr());
    EXPECT_EQ(res.Error().code, ErrorCode::PaymentDeclined);

    // Booking is PAYMENT_FAILED and seat is released back to AVAILABLE
    EXPECT_EQ(fx.booking_svc.GetBooking(bid).Value().Status(), BookingStatus::PaymentFailed);
    const auto seats = fx.inventory_svc.GetSeatMap(ShowId("sh-1"));
    EXPECT_EQ(seats[0].Status(), ShowSeatStatus::Available);
}

TEST(BookingSagaTest, TimeoutReconciliationResolvesUncertainPaymentWithoutRecharging) {
    SagaFixture fx;
    const auto bid = fx.HoldOneSeat("b-to", "r-to");

    auto gw_raw = std::make_unique<CountingGatewayDecorator>(
        PaymentGatewayFactory::Create(PaymentGatewayMode::TimeoutThenSucceed));
    auto* gw_ptr = gw_raw.get();

    BookingSagaOrchestrator saga(fx.payment_repo,
                                 std::move(gw_raw),
                                 fx.booking_svc,
                                 fx.inventory_svc,
                                 fx.idempotency,
                                 fx.webhook_dedup,
                                 fx.audit_log,
                                 fx.clock,
                                 fx.event_bus);

    // Step 1: Gateway times out -> payment remains PROCESSING, booking PAYMENT_PENDING
    auto first = saga.ExecutePaymentStep(bid, PaymentId("p-to"), "idem-to");
    ASSERT_TRUE(first.IsOk());
    EXPECT_EQ(first.Value().Status(), PaymentStatus::Processing);
    EXPECT_EQ(fx.booking_svc.GetBooking(bid).Value().Status(), BookingStatus::PaymentPending);

    // Step 2: Reconcile -> queries status (does NOT charge again) and confirms booking
    auto reconciled = saga.ReconcileUncertainPayment(PaymentId("p-to"));
    ASSERT_TRUE(reconciled.IsOk());
    EXPECT_EQ(reconciled.Value().Status(), PaymentStatus::Succeeded);
    EXPECT_EQ(gw_ptr->charge_calls, 1);
    EXPECT_EQ(gw_ptr->query_calls, 1);
    EXPECT_EQ(fx.booking_svc.GetBooking(bid).Value().Status(), BookingStatus::Confirmed);
}

TEST(BookingSagaTest, WebhookProcessingIsIdempotentAndRefundsLateExpiredHold) {
    SagaFixture fx;
    const auto bid = fx.HoldOneSeat("b-wh", "r-wh");

    BookingSagaOrchestrator saga(fx.payment_repo,
                                 PaymentGatewayFactory::Create(PaymentGatewayMode::TimeoutThenSucceed),
                                 fx.booking_svc,
                                 fx.inventory_svc,
                                 fx.idempotency,
                                 fx.webhook_dedup,
                                 fx.audit_log,
                                 fx.clock,
                                 fx.event_bus);

    ASSERT_TRUE(saga.ExecutePaymentStep(bid, PaymentId("p-wh"), "idem-wh").IsOk());

    // Simulate hold expiring before late webhook arrives
    fx.clock.Advance(std::chrono::seconds(305));

    // Late webhook arrives -> hold expired -> automatic compensation refund!
    auto wh1 = saga.ProcessWebhook(
        "evt-123", PaymentId("p-wh"), GatewayOutcome::Succeeded, "tx_late_1");
    EXPECT_EQ(wh1.Error().code, ErrorCode::ReservationExpired);
    EXPECT_EQ(fx.payment_repo.FindPaymentById(PaymentId("p-wh"))->Status(),
              PaymentStatus::Refunded);

    // Duplicate webhook with same provider_event_id -> idempotent no-op (Ok)
    auto wh2 = saga.ProcessWebhook(
        "evt-123", PaymentId("p-wh"), GatewayOutcome::Succeeded, "tx_late_1");
    EXPECT_TRUE(wh2.IsOk());
}

}  // namespace
