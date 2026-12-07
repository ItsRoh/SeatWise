#pragma once

#include <chrono>
#include <memory>
#include <string>
#include <vector>

#include "seatwise/domain/Events.hpp"
#include "seatwise/domain/PaymentGateway.hpp"
#include "seatwise/domain/PricingStrategy.hpp"
#include "seatwise/domain/Repositories.hpp"

namespace seatwise::domain {

// -----------------------------------------------------------------------------
// UserService
// -----------------------------------------------------------------------------
class UserService {
  public:
    UserService(IUserRepository& repo, const IClock& clock) : repo_(repo), clock_(clock) {}

    Result<User> RegisterUser(UserId id, Email email, std::string full_name, UserRole role);
    [[nodiscard]] Result<User> GetUser(const UserId& id) const;

  private:
    IUserRepository& repo_;
    const IClock& clock_;
};

// -----------------------------------------------------------------------------
// EventService
// -----------------------------------------------------------------------------
class EventService {
  public:
    EventService(IEventRepository& event_repo, ISeatInventoryRepository& inventory_repo)
        : event_repo_(event_repo), inventory_repo_(inventory_repo) {}

    Result<Venue> CreateVenue(Venue venue);
    Result<Auditorium> CreateAuditorium(Auditorium auditorium);
    Result<Event> CreateEvent(Event event);
    Result<Show> ScheduleShow(Show show);
    Result<Show> PublishShow(const ShowId& show_id);
    [[nodiscard]] std::vector<Event> ListActiveEvents() const;

  private:
    IEventRepository& event_repo_;
    ISeatInventoryRepository& inventory_repo_;
};

// -----------------------------------------------------------------------------
// PricingService (Strategy Pattern Consumer)
// -----------------------------------------------------------------------------
class PricingService {
  public:
    explicit PricingService(std::shared_ptr<const IPricingStrategy> strategy)
        : strategy_(std::move(strategy)) {}

    void SetStrategy(std::shared_ptr<const IPricingStrategy> strategy) {
        strategy_ = std::move(strategy);
    }

    [[nodiscard]] Money PriceSeat(const Show& show,
                                  const ShowSeat& seat,
                                  const PricingContext& ctx) const;
    [[nodiscard]] Money CalculateTotal(const Show& show,
                                       const std::vector<ShowSeat>& seats,
                                       const PricingContext& ctx) const;

  private:
    std::shared_ptr<const IPricingStrategy> strategy_;
};

// -----------------------------------------------------------------------------
// SeatInventoryService
// -----------------------------------------------------------------------------
class SeatInventoryService {
  public:
    SeatInventoryService(ISeatInventoryRepository& seat_repo,
                         IReservationRepository& res_repo,
                         const IClock& clock,
                         const DomainEventBus& event_bus)
        : seat_repo_(seat_repo),
          res_repo_(res_repo),
          clock_(clock),
          event_bus_(event_bus) {}

    [[nodiscard]] std::vector<ShowSeat> GetSeatMap(const ShowId& show_id) const;
    [[nodiscard]] double ComputeOccupancyRatio(const ShowId& show_id) const;

    Result<Reservation> HoldSeats(const ReservationId& reservation_id,
                                  const ShowId& show_id,
                                  const UserId& user_id,
                                  std::vector<SeatId> seat_ids,
                                  std::chrono::seconds ttl = std::chrono::seconds(300));

    Result<void> ConfirmReservationSeats(const ReservationId& reservation_id);
    Result<void> ReleaseReservationSeats(const ReservationId& reservation_id);
    std::size_t ReleaseExpiredReservations();

  private:
    ISeatInventoryRepository& seat_repo_;
    IReservationRepository& res_repo_;
    const IClock& clock_;
    const DomainEventBus& event_bus_;
};

// -----------------------------------------------------------------------------
// BookingService
// -----------------------------------------------------------------------------
class BookingService {
  public:
    BookingService(IBookingRepository& repo,
                   const IClock& clock,
                   const DomainEventBus& event_bus)
        : repo_(repo), clock_(clock), event_bus_(event_bus) {}

    Result<Booking> CreateBooking(BookingId id,
                                  UserId user_id,
                                  ShowId show_id,
                                  std::vector<BookingItem> items,
                                  Money total_amount);

    Result<Booking> AttachHold(const BookingId& booking_id,
                               const ReservationId& reservation_id,
                               UtcTimePoint expires_at);
    Result<Booking> MarkPaymentPending(const BookingId& booking_id);
    Result<Booking> ConfirmBooking(const BookingId& booking_id);
    Result<Booking> MarkPaymentFailed(const BookingId& booking_id);
    Result<Booking> ExpireBooking(const BookingId& booking_id);
    Result<Booking> CancelBooking(const BookingId& booking_id);
    Result<Booking> MarkRefundPending(const BookingId& booking_id);
    Result<Booking> MarkRefunded(const BookingId& booking_id);
    [[nodiscard]] Result<Booking> GetBooking(const BookingId& booking_id) const;

  private:
    IBookingRepository& repo_;
    const IClock& clock_;
    const DomainEventBus& event_bus_;
};

// -----------------------------------------------------------------------------
// PaymentService (Adapter + Factory Consumer)
// -----------------------------------------------------------------------------
class PaymentService {
  public:
    PaymentService(IPaymentRepository& repo,
                   std::unique_ptr<IPaymentGateway> gateway,
                   const IClock& clock,
                   const DomainEventBus& event_bus)
        : repo_(repo),
          gateway_(std::move(gateway)),
          clock_(clock),
          event_bus_(event_bus) {}

    Result<Payment> ProcessPayment(PaymentId payment_id,
                                   const BookingId& booking_id,
                                   const UserId& user_id,
                                   Money amount);

    Result<Refund> InitiateAndCompleteRefund(RefundId refund_id,
                                             const PaymentId& payment_id,
                                             std::string reason);

  private:
    IPaymentRepository& repo_;
    std::unique_ptr<IPaymentGateway> gateway_;
    const IClock& clock_;
    const DomainEventBus& event_bus_;
};

// -----------------------------------------------------------------------------
// WaitlistService
// -----------------------------------------------------------------------------
class WaitlistService {
  public:
    WaitlistService(IWaitlistRepository& repo,
                    const IClock& clock,
                    const DomainEventBus& event_bus)
        : repo_(repo), clock_(clock), event_bus_(event_bus) {}

    Result<WaitlistEntry> JoinWaitlist(WaitlistEntryId id,
                                       const ShowId& show_id,
                                       const UserId& user_id,
                                       int desired_seats);

    std::vector<WaitlistEntry> NotifyEligibleWaiters(const ShowId& show_id,
                                                     std::size_t available_seats);

  private:
    IWaitlistRepository& repo_;
    const IClock& clock_;
    const DomainEventBus& event_bus_;
};

// -----------------------------------------------------------------------------
// NotificationService (Observer Pattern)
// -----------------------------------------------------------------------------
struct NotificationRecord {
    UserId user_id;
    std::string event_name;
    std::string message;
};

class NotificationService final : public IDomainEventObserver {
  public:
    void OnEvent(const DomainEvent& event) override;
    [[nodiscard]] const std::vector<NotificationRecord>& SentNotifications() const noexcept {
        return records_;
    }

  private:
    std::vector<NotificationRecord> records_;
};

// -----------------------------------------------------------------------------
// BookingWorkflowFacade (Facade Pattern)
// -----------------------------------------------------------------------------
class BookingWorkflowFacade {
  public:
    BookingWorkflowFacade(IEventRepository& event_repo,
                          SeatInventoryService& inventory_svc,
                          PricingService& pricing_svc,
                          BookingService& booking_svc,
                          PaymentService& payment_svc,
                          WaitlistService& waitlist_svc,
                          const IClock& clock)
        : event_repo_(event_repo),
          inventory_svc_(inventory_svc),
          pricing_svc_(pricing_svc),
          booking_svc_(booking_svc),
          payment_svc_(payment_svc),
          waitlist_svc_(waitlist_svc),
          clock_(clock) {}

    Result<Booking> SelectAndHoldSeats(BookingId booking_id,
                                       ReservationId reservation_id,
                                       const UserId& user_id,
                                       const ShowId& show_id,
                                       std::vector<SeatId> seat_ids);

    Result<Booking> CheckoutAndPay(const BookingId& booking_id, PaymentId payment_id);

    Result<Booking> CancelAndRefund(const BookingId& booking_id,
                                    RefundId refund_id,
                                    const PaymentId& payment_id,
                                    std::string reason);

    std::size_t SweepExpiredReservations();

  private:
    IEventRepository& event_repo_;
    SeatInventoryService& inventory_svc_;
    PricingService& pricing_svc_;
    BookingService& booking_svc_;
    PaymentService& payment_svc_;
    WaitlistService& waitlist_svc_;
    const IClock& clock_;
};

}  // namespace seatwise::domain
