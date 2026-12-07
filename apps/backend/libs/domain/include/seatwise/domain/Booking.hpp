#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "seatwise/domain/Types.hpp"

namespace seatwise::domain {

enum class BookingStatus {
    Created,
    Held,
    PaymentPending,
    Confirmed,
    Expired,
    PaymentFailed,
    Cancelled,
    RefundPending,
    Refunded
};

[[nodiscard]] inline std::string ToString(BookingStatus status) {
    switch (status) {
        case BookingStatus::Created: return "CREATED";
        case BookingStatus::Held: return "HELD";
        case BookingStatus::PaymentPending: return "PAYMENT_PENDING";
        case BookingStatus::Confirmed: return "CONFIRMED";
        case BookingStatus::Expired: return "EXPIRED";
        case BookingStatus::PaymentFailed: return "PAYMENT_FAILED";
        case BookingStatus::Cancelled: return "CANCELLED";
        case BookingStatus::RefundPending: return "REFUND_PENDING";
        case BookingStatus::Refunded: return "REFUNDED";
    }
    return "UNKNOWN";
}

class BookingItem {
  public:
    BookingItem(SeatId seat_id, std::string seat_label, Money price)
        : seat_id_(std::move(seat_id)),
          seat_label_(std::move(seat_label)),
          price_(price) {
        if (seat_label_.empty()) {
            throw std::invalid_argument("BookingItem seat_label cannot be empty");
        }
    }

    [[nodiscard]] const SeatId& GetSeatId() const noexcept { return seat_id_; }
    [[nodiscard]] const std::string& SeatLabel() const noexcept { return seat_label_; }
    [[nodiscard]] const Money& Price() const noexcept { return price_; }

  private:
    SeatId seat_id_;
    std::string seat_label_;
    Money price_;
};

// State Pattern interface for Booking lifecycle transitions.
class IBookingState {
  public:
    virtual ~IBookingState() = default;
    [[nodiscard]] virtual BookingStatus Status() const noexcept = 0;

    [[nodiscard]] virtual Result<std::shared_ptr<const IBookingState>> Hold() const;
    [[nodiscard]] virtual Result<std::shared_ptr<const IBookingState>> StartPayment() const;
    [[nodiscard]] virtual Result<std::shared_ptr<const IBookingState>> Confirm() const;
    [[nodiscard]] virtual Result<std::shared_ptr<const IBookingState>> FailPayment() const;
    [[nodiscard]] virtual Result<std::shared_ptr<const IBookingState>> Expire() const;
    [[nodiscard]] virtual Result<std::shared_ptr<const IBookingState>> Cancel() const;
    [[nodiscard]] virtual Result<std::shared_ptr<const IBookingState>> StartRefund() const;
    [[nodiscard]] virtual Result<std::shared_ptr<const IBookingState>> CompleteRefund() const;
};

class Booking {
  public:
    Booking(BookingId id,
            UserId user_id,
            ShowId show_id,
            std::vector<BookingItem> items,
            Money total_amount,
            UtcTimePoint created_at);

    [[nodiscard]] const BookingId& Id() const noexcept { return id_; }
    [[nodiscard]] const UserId& GetUserId() const noexcept { return user_id_; }
    [[nodiscard]] const ShowId& GetShowId() const noexcept { return show_id_; }
    [[nodiscard]] const std::vector<BookingItem>& Items() const noexcept { return items_; }
    [[nodiscard]] const Money& TotalAmount() const noexcept { return total_amount_; }
    [[nodiscard]] BookingStatus Status() const noexcept { return state_->Status(); }
    [[nodiscard]] const std::optional<ReservationId>& GetReservationId() const noexcept {
        return reservation_id_;
    }
    [[nodiscard]] std::optional<UtcTimePoint> ExpiresAt() const noexcept { return expires_at_; }
    [[nodiscard]] UtcTimePoint CreatedAt() const noexcept { return created_at_; }
    [[nodiscard]] std::optional<UtcTimePoint> ConfirmedAt() const noexcept { return confirmed_at_; }
    [[nodiscard]] std::optional<UtcTimePoint> CancelledAt() const noexcept { return cancelled_at_; }

    Result<void> MarkHeld(ReservationId reservation_id, UtcTimePoint expires_at);
    Result<void> MarkPaymentPending();
    Result<void> Confirm(UtcTimePoint now);
    Result<void> MarkPaymentFailed();
    Result<void> Expire();
    Result<void> Cancel(UtcTimePoint now);
    Result<void> MarkRefundPending();
    Result<void> MarkRefunded();

  private:
    BookingId id_;
    UserId user_id_;
    ShowId show_id_;
    std::vector<BookingItem> items_;
    Money total_amount_;
    std::shared_ptr<const IBookingState> state_;
    std::optional<ReservationId> reservation_id_;
    std::optional<UtcTimePoint> expires_at_;
    UtcTimePoint created_at_;
    std::optional<UtcTimePoint> confirmed_at_;
    std::optional<UtcTimePoint> cancelled_at_;
};

}  // namespace seatwise::domain
