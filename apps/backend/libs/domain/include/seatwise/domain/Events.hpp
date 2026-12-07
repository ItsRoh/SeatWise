#pragma once

#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "seatwise/domain/Types.hpp"

namespace seatwise::domain {

struct SeatsHeldEvent {
    ReservationId reservation_id;
    ShowId show_id;
    UserId user_id;
    std::size_t seat_count;
    UtcTimePoint expires_at;
};

struct BookingConfirmedEvent {
    BookingId booking_id;
    UserId user_id;
    ShowId show_id;
    Money total_amount;
    UtcTimePoint confirmed_at;
};

struct BookingCancelledEvent {
    BookingId booking_id;
    UserId user_id;
    ShowId show_id;
    UtcTimePoint cancelled_at;
};

struct PaymentFailedEvent {
    PaymentId payment_id;
    BookingId booking_id;
    UserId user_id;
    std::string reason;
};

struct RefundCompletedEvent {
    RefundId refund_id;
    PaymentId payment_id;
    BookingId booking_id;
    UserId user_id;
    Money amount;
};

struct SeatsReleasedEvent {
    ShowId show_id;
    std::size_t released_count;
    UtcTimePoint released_at;
};

struct WaitlistNotifiedEvent {
    WaitlistEntryId entry_id;
    ShowId show_id;
    UserId user_id;
    int desired_seats;
};

using DomainEvent = std::variant<SeatsHeldEvent,
                                 BookingConfirmedEvent,
                                 BookingCancelledEvent,
                                 PaymentFailedEvent,
                                 RefundCompletedEvent,
                                 SeatsReleasedEvent,
                                 WaitlistNotifiedEvent>;

// Observer Pattern interface for domain notifications and side effects.
class IDomainEventObserver {
  public:
    virtual ~IDomainEventObserver() = default;
    virtual void OnEvent(const DomainEvent& event) = 0;
};

class DomainEventBus {
  public:
    void Subscribe(std::shared_ptr<IDomainEventObserver> observer) {
        observers_.push_back(std::move(observer));
    }

    void Publish(const DomainEvent& event) const {
        for (const auto& observer : observers_) {
            if (observer) {
                observer->OnEvent(event);
            }
        }
    }

  private:
    std::vector<std::shared_ptr<IDomainEventObserver>> observers_;
};

}  // namespace seatwise::domain
