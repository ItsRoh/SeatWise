#include <iostream>
#include <memory>

#include "seatwise/domain/InMemoryRepositories.hpp"
#include "seatwise/domain/Services.hpp"

using namespace seatwise::domain;

int main() {
    SystemClock clock;
    DomainEventBus event_bus;
    auto notifier = std::make_shared<NotificationService>();
    event_bus.Subscribe(notifier);

    InMemoryUserRepository user_repo;
    InMemoryEventRepository event_repo;
    InMemorySeatInventoryRepository seat_repo;
    InMemoryReservationRepository res_repo;
    InMemoryBookingRepository booking_repo;
    InMemoryPaymentRepository payment_repo;
    InMemoryWaitlistRepository waitlist_repo;

    UserService user_svc(user_repo, clock);
    EventService event_svc(event_repo, seat_repo);
    PricingService pricing_svc(std::make_shared<PeakOccupancyPricingStrategy>());
    SeatInventoryService inventory_svc(seat_repo, res_repo, clock, event_bus);
    BookingService booking_svc(booking_repo, clock, event_bus);
    PaymentService payment_svc(
        payment_repo, PaymentGatewayFactory::Create(PaymentGatewayMode::AlwaysSucceed), clock, event_bus);
    WaitlistService waitlist_svc(waitlist_repo, clock, event_bus);

    BookingWorkflowFacade facade(
        event_repo, inventory_svc, pricing_svc, booking_svc, payment_svc, waitlist_svc, clock);

    // 1. Register Organizer & Customer
    auto org = user_svc.RegisterUser(
        UserId("org-1"), Email("org@seatwise.dev"), "Cinema Corp", UserRole::Organizer);
    auto cust = user_svc.RegisterUser(
        UserId("user-1"), Email("alice@example.com"), "Alice", UserRole::Customer);
    auto waiter = user_svc.RegisterUser(
        UserId("user-2"), Email("bob@example.com"), "Bob", UserRole::Customer);
    if (org.IsErr() || cust.IsErr() || waiter.IsErr()) return 1;

    // 2. Setup Venue, Auditorium, Event, Show & Publish
    (void)event_svc.CreateVenue(
        Venue(VenueId("v-1"), UserId("org-1"), "Grand Arena", "Bengaluru", "MG Road"));
    std::vector<Seat> seats = {
        Seat(SeatId("s-1"), AuditoriumId("a-1"), SeatTier::Vip, "A", 1, 1.5),
        Seat(SeatId("s-2"), AuditoriumId("a-1"), SeatTier::Vip, "A", 2, 1.5),
        Seat(SeatId("s-3"), AuditoriumId("a-1"), SeatTier::Regular, "B", 1, 1.0),
    };
    (void)event_svc.CreateAuditorium(
        Auditorium(AuditoriumId("a-1"), VenueId("v-1"), "IMAX 1", seats));
    (void)event_svc.CreateEvent(Event(EventId("ev-1"),
                                      UserId("org-1"),
                                      "Interstellar IMAX",
                                      EventCategory::Movie,
                                      "Sci-fi classic",
                                      std::chrono::minutes(169)));
    const auto now = clock.NowUtc();
    (void)event_svc.ScheduleShow(Show(ShowId("sh-1"),
                                      EventId("ev-1"),
                                      AuditoriumId("a-1"),
                                      now + std::chrono::hours(24),
                                      now + std::chrono::hours(27),
                                      Money(50000, Currency::INR)));
    (void)event_svc.PublishShow(ShowId("sh-1"));

    // 3. Alice holds 2 VIP seats & checks out
    auto held = facade.SelectAndHoldSeats(BookingId("bk-1"),
                                          ReservationId("res-1"),
                                          UserId("user-1"),
                                          ShowId("sh-1"),
                                          {SeatId("s-2"), SeatId("s-1")});
    if (held.IsErr()) {
        std::cerr << "Hold failed: " << held.Error().message << '\n';
        return 1;
    }
    std::cout << "Held booking " << held.Value().Id().Value()
              << " status=" << ToString(held.Value().Status())
              << " total_minor=" << held.Value().TotalAmount().AmountMinor() << '\n';

    auto confirmed = facade.CheckoutAndPay(BookingId("bk-1"), PaymentId("pay-1"));
    if (confirmed.IsErr()) {
        std::cerr << "Checkout failed: " << confirmed.Error().message << '\n';
        return 1;
    }
    std::cout << "Confirmed booking " << confirmed.Value().Id().Value()
              << " status=" << ToString(confirmed.Value().Status()) << '\n';

    // 4. Bob joins waitlist, Alice cancels & gets refunded -> Bob notified
    (void)waitlist_svc.JoinWaitlist(WaitlistEntryId("wl-1"), ShowId("sh-1"), UserId("user-2"), 2);
    auto refunded = facade.CancelAndRefund(
        BookingId("bk-1"), RefundId("rf-1"), PaymentId("pay-1"), "Customer requested");
    if (refunded.IsErr()) {
        std::cerr << "Refund failed: " << refunded.Error().message << '\n';
        return 1;
    }
    std::cout << "Final booking status=" << ToString(refunded.Value().Status()) << '\n';
    std::cout << "Notifications dispatched: " << notifier->SentNotifications().size() << '\n';
    for (const auto& n : notifier->SentNotifications()) {
        std::cout << "  [" << n.user_id.Value() << "] " << n.event_name << ": " << n.message << '\n';
    }
    return 0;
}
