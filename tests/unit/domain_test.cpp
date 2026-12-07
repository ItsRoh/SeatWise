#include <gtest/gtest.h>

#include <chrono>
#include <memory>

#include "seatwise/domain/InMemoryRepositories.hpp"
#include "seatwise/domain/Services.hpp"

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

struct DomainFixture {
    FakeClock clock{UtcTimePoint(std::chrono::seconds(1'700'000'000))};
    DomainEventBus event_bus;
    std::shared_ptr<NotificationService> notifier = std::make_shared<NotificationService>();

    InMemoryUserRepository user_repo;
    InMemoryEventRepository event_repo;
    InMemorySeatInventoryRepository seat_repo;
    InMemoryReservationRepository res_repo;
    InMemoryBookingRepository booking_repo;
    InMemoryPaymentRepository payment_repo;
    InMemoryWaitlistRepository waitlist_repo;

    UserService user_svc{user_repo, clock};
    EventService event_svc{event_repo, seat_repo};
    PricingService pricing_svc{std::make_shared<StandardTierPricingStrategy>()};
    SeatInventoryService inventory_svc{seat_repo, res_repo, clock, event_bus};
    BookingService booking_svc{booking_repo, clock, event_bus};
    WaitlistService waitlist_svc{waitlist_repo, clock, event_bus};

    DomainFixture() { event_bus.Subscribe(notifier); }

    Show SetupPublishedShow() {
        (void)event_svc.CreateVenue(
            Venue(VenueId("v-1"), UserId("org-1"), "Grand Arena", "Bengaluru", "MG Road"));
        std::vector<Seat> seats = {
            Seat(SeatId("s-1"), AuditoriumId("a-1"), SeatTier::Vip, "A", 1, 1.5),
            Seat(SeatId("s-2"), AuditoriumId("a-1"), SeatTier::Vip, "A", 2, 1.5),
            Seat(SeatId("s-3"), AuditoriumId("a-1"), SeatTier::Regular, "B", 1, 1.0),
        };
        (void)event_svc.CreateAuditorium(
            Auditorium(AuditoriumId("a-1"), VenueId("v-1"), "Audi 1", seats));
        (void)event_svc.CreateEvent(Event(EventId("ev-1"),
                                          UserId("org-1"),
                                          "Concert",
                                          EventCategory::Concert,
                                          "Live",
                                          std::chrono::minutes(120)));
        const auto start = clock.NowUtc() + std::chrono::hours(48);
        Show show(ShowId("sh-1"),
                  EventId("ev-1"),
                  AuditoriumId("a-1"),
                  start,
                  start + std::chrono::hours(2),
                  Money(10000, Currency::INR));
        (void)event_svc.ScheduleShow(show);
        return event_svc.PublishShow(ShowId("sh-1")).Value();
    }
};

TEST(ValueObjectsTest, ValidatesMoneyAndEmail) {
    EXPECT_THROW(Money(-1, Currency::INR), std::invalid_argument);
    EXPECT_THROW(Email("invalid-email"), std::invalid_argument);
    EXPECT_THROW(UserId(""), std::invalid_argument);

    const Money a(1000, Currency::INR);
    const Money b(500, Currency::INR);
    EXPECT_EQ(a.Add(b).AmountMinor(), 1500);
    EXPECT_EQ(a.Multiply(1.5).AmountMinor(), 1500);
}

TEST(BookingStatePatternTest, EnforcesValidAndRejectsInvalidTransitions) {
    const UtcTimePoint now(std::chrono::seconds(1'700'000'000));
    std::vector<BookingItem> items = {
        BookingItem(SeatId("s-1"), "A-1", Money(10000, Currency::INR))};
    Booking booking(
        BookingId("b-1"), UserId("u-1"), ShowId("sh-1"), items, Money(10000, Currency::INR), now);

    EXPECT_EQ(booking.Status(), BookingStatus::Created);
    // Cannot confirm directly from CREATED
    EXPECT_EQ(booking.Confirm(now).Error().code, ErrorCode::InvalidStateTransition);
    // Cannot refund from CREATED
    EXPECT_EQ(booking.MarkRefundPending().Error().code, ErrorCode::InvalidStateTransition);

    ASSERT_TRUE(booking.MarkHeld(ReservationId("r-1"), now + std::chrono::seconds(300)).IsOk());
    EXPECT_EQ(booking.Status(), BookingStatus::Held);

    ASSERT_TRUE(booking.MarkPaymentPending().IsOk());
    EXPECT_EQ(booking.Status(), BookingStatus::PaymentPending);

    ASSERT_TRUE(booking.Confirm(now).IsOk());
    EXPECT_EQ(booking.Status(), BookingStatus::Confirmed);

    // Cannot expire after CONFIRMED
    EXPECT_EQ(booking.Expire().Error().code, ErrorCode::InvalidStateTransition);

    ASSERT_TRUE(booking.Cancel(now).IsOk());
    EXPECT_EQ(booking.Status(), BookingStatus::Cancelled);

    ASSERT_TRUE(booking.MarkRefundPending().IsOk());
    EXPECT_EQ(booking.Status(), BookingStatus::RefundPending);

    ASSERT_TRUE(booking.MarkRefunded().IsOk());
    EXPECT_EQ(booking.Status(), BookingStatus::Refunded);
}

TEST(PricingStrategyTest, AppliesTierPeakAndEarlyBirdStrategies) {
    DomainFixture fx;
    const auto show = fx.SetupPublishedShow();
    const auto seats = fx.inventory_svc.GetSeatMap(show.Id());
    const ShowSeat& vip_seat = seats.front();  // multiplier 1.5

    // Standard Tier: 10000 * 1.5 = 15000
    EXPECT_EQ(fx.pricing_svc.PriceSeat(show, vip_seat, {0.2, std::chrono::hours(24)}).AmountMinor(),
              15000);

    // Peak Occupancy (>= 90%): 15000 * 1.30 = 19500
    fx.pricing_svc.SetStrategy(std::make_shared<PeakOccupancyPricingStrategy>());
    EXPECT_EQ(fx.pricing_svc.PriceSeat(show, vip_seat, {0.92, std::chrono::hours(24)}).AmountMinor(),
              19500);

    // Early Bird (>= 72h): 15000 * 0.90 = 13500
    fx.pricing_svc.SetStrategy(std::make_shared<EarlyBirdPricingStrategy>());
    EXPECT_EQ(fx.pricing_svc.PriceSeat(show, vip_seat, {0.10, std::chrono::hours(96)}).AmountMinor(),
              13500);
}

TEST(SeatInventoryTest, PreventsDoubleHoldAndReleasesExpiredReservations) {
    DomainFixture fx;
    fx.SetupPublishedShow();

    // User 1 holds s-1 and s-2 (unsorted input order)
    auto r1 = fx.inventory_svc.HoldSeats(
        ReservationId("r-1"), ShowId("sh-1"), UserId("u-1"), {SeatId("s-2"), SeatId("s-1")});
    ASSERT_TRUE(r1.IsOk());
    EXPECT_EQ(r1.Value().SeatIds().size(), 2u);
    EXPECT_EQ(r1.Value().SeatIds()[0], SeatId("s-1"));  // sorted canonically

    // User 2 tries to hold overlapping seat s-2 -> rejected
    auto r2 = fx.inventory_svc.HoldSeats(
        ReservationId("r-2"), ShowId("sh-1"), UserId("u-2"), {SeatId("s-2"), SeatId("s-3")});
    ASSERT_TRUE(r2.IsErr());
    EXPECT_EQ(r2.Error().code, ErrorCode::SeatUnavailable);

    // Advance clock past 5-minute TTL -> sweeper releases seats
    fx.clock.Advance(std::chrono::seconds(301));
    const std::size_t released = fx.inventory_svc.ReleaseExpiredReservations();
    EXPECT_EQ(released, 2u);

    // Now User 2 can hold s-2 and s-3
    auto r2_retry = fx.inventory_svc.HoldSeats(
        ReservationId("r-2"), ShowId("sh-1"), UserId("u-2"), {SeatId("s-2"), SeatId("s-3")});
    EXPECT_TRUE(r2_retry.IsOk());
}

TEST(BookingWorkflowFacadeTest, EndToEndConfirmCancelRefundAndWaitlistNotification) {
    DomainFixture fx;
    fx.SetupPublishedShow();

    PaymentService pay_svc(
        fx.payment_repo,
        PaymentGatewayFactory::Create(PaymentGatewayMode::AlwaysSucceed),
        fx.clock,
        fx.event_bus);
    BookingWorkflowFacade facade(
        fx.event_repo, fx.inventory_svc, fx.pricing_svc, fx.booking_svc, pay_svc, fx.waitlist_svc, fx.clock);

    ASSERT_TRUE(facade
                    .SelectAndHoldSeats(BookingId("b-1"),
                                        ReservationId("r-1"),
                                        UserId("u-1"),
                                        ShowId("sh-1"),
                                        {SeatId("s-1"), SeatId("s-2")})
                    .IsOk());

    auto confirmed = facade.CheckoutAndPay(BookingId("b-1"), PaymentId("p-1"));
    ASSERT_TRUE(confirmed.IsOk());
    EXPECT_EQ(confirmed.Value().Status(), BookingStatus::Confirmed);

    ASSERT_TRUE(
        fx.waitlist_svc.JoinWaitlist(WaitlistEntryId("w-1"), ShowId("sh-1"), UserId("u-2"), 2)
            .IsOk());

    auto refunded =
        facade.CancelAndRefund(BookingId("b-1"), RefundId("rf-1"), PaymentId("p-1"), "Change of plan");
    ASSERT_TRUE(refunded.IsOk());
    EXPECT_EQ(refunded.Value().Status(), BookingStatus::Refunded);

    // Observer should have received BookingConfirmed, BookingCancelled, WaitlistNotified, RefundCompleted
    EXPECT_GE(fx.notifier->SentNotifications().size(), 4u);
}

TEST(BookingWorkflowFacadeTest, HandlesPaymentFailureWithoutConfirmingSeats) {
    DomainFixture fx;
    fx.SetupPublishedShow();

    PaymentService failing_pay_svc(
        fx.payment_repo,
        PaymentGatewayFactory::Create(PaymentGatewayMode::AlwaysFail),
        fx.clock,
        fx.event_bus);
    BookingWorkflowFacade facade(fx.event_repo,
                                 fx.inventory_svc,
                                 fx.pricing_svc,
                                 fx.booking_svc,
                                 failing_pay_svc,
                                 fx.waitlist_svc,
                                 fx.clock);

    ASSERT_TRUE(facade
                    .SelectAndHoldSeats(BookingId("b-2"),
                                        ReservationId("r-2"),
                                        UserId("u-1"),
                                        ShowId("sh-1"),
                                        {SeatId("s-3")})
                    .IsOk());

    auto failed_checkout = facade.CheckoutAndPay(BookingId("b-2"), PaymentId("p-2"));
    ASSERT_TRUE(failed_checkout.IsErr());
    EXPECT_EQ(failed_checkout.Error().code, ErrorCode::PaymentDeclined);

    auto booking = fx.booking_svc.GetBooking(BookingId("b-2"));
    ASSERT_TRUE(booking.IsOk());
    EXPECT_EQ(booking.Value().Status(), BookingStatus::PaymentFailed);
}

}  // namespace
