#include "seatwise/domain/Booking.hpp"

namespace seatwise::domain {
namespace {

Result<std::shared_ptr<const IBookingState>> InvalidTransition(BookingStatus from,
                                                               const char* action) {
    return Result<std::shared_ptr<const IBookingState>>::Err(
        {ErrorCode::InvalidStateTransition,
         "Cannot perform '" + std::string(action) + "' from booking state " + ToString(from)});
}

class CreatedState;
class HeldState;
class PaymentPendingState;
class ConfirmedState;
class ExpiredState;
class PaymentFailedState;
class CancelledState;
class RefundPendingState;
class RefundedState;

class CreatedState final : public IBookingState {
  public:
    [[nodiscard]] BookingStatus Status() const noexcept override { return BookingStatus::Created; }
    [[nodiscard]] Result<std::shared_ptr<const IBookingState>> Hold() const override;
    [[nodiscard]] Result<std::shared_ptr<const IBookingState>> Cancel() const override;
};

class HeldState final : public IBookingState {
  public:
    [[nodiscard]] BookingStatus Status() const noexcept override { return BookingStatus::Held; }
    [[nodiscard]] Result<std::shared_ptr<const IBookingState>> StartPayment() const override;
    [[nodiscard]] Result<std::shared_ptr<const IBookingState>> Expire() const override;
    [[nodiscard]] Result<std::shared_ptr<const IBookingState>> Cancel() const override;
};

class PaymentPendingState final : public IBookingState {
  public:
    [[nodiscard]] BookingStatus Status() const noexcept override {
        return BookingStatus::PaymentPending;
    }
    [[nodiscard]] Result<std::shared_ptr<const IBookingState>> Confirm() const override;
    [[nodiscard]] Result<std::shared_ptr<const IBookingState>> FailPayment() const override;
    [[nodiscard]] Result<std::shared_ptr<const IBookingState>> Expire() const override;
    [[nodiscard]] Result<std::shared_ptr<const IBookingState>> Cancel() const override;
};

class ConfirmedState final : public IBookingState {
  public:
    [[nodiscard]] BookingStatus Status() const noexcept override { return BookingStatus::Confirmed; }
    [[nodiscard]] Result<std::shared_ptr<const IBookingState>> Cancel() const override;
    [[nodiscard]] Result<std::shared_ptr<const IBookingState>> StartRefund() const override;
};

class ExpiredState final : public IBookingState {
  public:
    [[nodiscard]] BookingStatus Status() const noexcept override { return BookingStatus::Expired; }
};

class PaymentFailedState final : public IBookingState {
  public:
    [[nodiscard]] BookingStatus Status() const noexcept override {
        return BookingStatus::PaymentFailed;
    }
    [[nodiscard]] Result<std::shared_ptr<const IBookingState>> StartPayment() const override;
    [[nodiscard]] Result<std::shared_ptr<const IBookingState>> Expire() const override;
    [[nodiscard]] Result<std::shared_ptr<const IBookingState>> Cancel() const override;
};

class CancelledState final : public IBookingState {
  public:
    [[nodiscard]] BookingStatus Status() const noexcept override { return BookingStatus::Cancelled; }
    [[nodiscard]] Result<std::shared_ptr<const IBookingState>> StartRefund() const override;
};

class RefundPendingState final : public IBookingState {
  public:
    [[nodiscard]] BookingStatus Status() const noexcept override {
        return BookingStatus::RefundPending;
    }
    [[nodiscard]] Result<std::shared_ptr<const IBookingState>> CompleteRefund() const override;
};

class RefundedState final : public IBookingState {
  public:
    [[nodiscard]] BookingStatus Status() const noexcept override { return BookingStatus::Refunded; }
};

Result<std::shared_ptr<const IBookingState>> CreatedState::Hold() const {
    return Result<std::shared_ptr<const IBookingState>>::Ok(std::make_shared<HeldState>());
}
Result<std::shared_ptr<const IBookingState>> CreatedState::Cancel() const {
    return Result<std::shared_ptr<const IBookingState>>::Ok(std::make_shared<CancelledState>());
}

Result<std::shared_ptr<const IBookingState>> HeldState::StartPayment() const {
    return Result<std::shared_ptr<const IBookingState>>::Ok(
        std::make_shared<PaymentPendingState>());
}
Result<std::shared_ptr<const IBookingState>> HeldState::Expire() const {
    return Result<std::shared_ptr<const IBookingState>>::Ok(std::make_shared<ExpiredState>());
}
Result<std::shared_ptr<const IBookingState>> HeldState::Cancel() const {
    return Result<std::shared_ptr<const IBookingState>>::Ok(std::make_shared<CancelledState>());
}

Result<std::shared_ptr<const IBookingState>> PaymentPendingState::Confirm() const {
    return Result<std::shared_ptr<const IBookingState>>::Ok(std::make_shared<ConfirmedState>());
}
Result<std::shared_ptr<const IBookingState>> PaymentPendingState::FailPayment() const {
    return Result<std::shared_ptr<const IBookingState>>::Ok(std::make_shared<PaymentFailedState>());
}
Result<std::shared_ptr<const IBookingState>> PaymentPendingState::Expire() const {
    return Result<std::shared_ptr<const IBookingState>>::Ok(std::make_shared<ExpiredState>());
}
Result<std::shared_ptr<const IBookingState>> PaymentPendingState::Cancel() const {
    return Result<std::shared_ptr<const IBookingState>>::Ok(std::make_shared<CancelledState>());
}

Result<std::shared_ptr<const IBookingState>> ConfirmedState::Cancel() const {
    return Result<std::shared_ptr<const IBookingState>>::Ok(std::make_shared<CancelledState>());
}
Result<std::shared_ptr<const IBookingState>> ConfirmedState::StartRefund() const {
    return Result<std::shared_ptr<const IBookingState>>::Ok(std::make_shared<RefundPendingState>());
}

Result<std::shared_ptr<const IBookingState>> PaymentFailedState::StartPayment() const {
    return Result<std::shared_ptr<const IBookingState>>::Ok(
        std::make_shared<PaymentPendingState>());
}
Result<std::shared_ptr<const IBookingState>> PaymentFailedState::Expire() const {
    return Result<std::shared_ptr<const IBookingState>>::Ok(std::make_shared<ExpiredState>());
}
Result<std::shared_ptr<const IBookingState>> PaymentFailedState::Cancel() const {
    return Result<std::shared_ptr<const IBookingState>>::Ok(std::make_shared<CancelledState>());
}

Result<std::shared_ptr<const IBookingState>> CancelledState::StartRefund() const {
    return Result<std::shared_ptr<const IBookingState>>::Ok(std::make_shared<RefundPendingState>());
}

Result<std::shared_ptr<const IBookingState>> RefundPendingState::CompleteRefund() const {
    return Result<std::shared_ptr<const IBookingState>>::Ok(std::make_shared<RefundedState>());
}

}  // namespace

Result<std::shared_ptr<const IBookingState>> IBookingState::Hold() const {
    return InvalidTransition(Status(), "Hold");
}
Result<std::shared_ptr<const IBookingState>> IBookingState::StartPayment() const {
    return InvalidTransition(Status(), "StartPayment");
}
Result<std::shared_ptr<const IBookingState>> IBookingState::Confirm() const {
    return InvalidTransition(Status(), "Confirm");
}
Result<std::shared_ptr<const IBookingState>> IBookingState::FailPayment() const {
    return InvalidTransition(Status(), "FailPayment");
}
Result<std::shared_ptr<const IBookingState>> IBookingState::Expire() const {
    return InvalidTransition(Status(), "Expire");
}
Result<std::shared_ptr<const IBookingState>> IBookingState::Cancel() const {
    return InvalidTransition(Status(), "Cancel");
}
Result<std::shared_ptr<const IBookingState>> IBookingState::StartRefund() const {
    return InvalidTransition(Status(), "StartRefund");
}
Result<std::shared_ptr<const IBookingState>> IBookingState::CompleteRefund() const {
    return InvalidTransition(Status(), "CompleteRefund");
}

Booking::Booking(BookingId id,
                 UserId user_id,
                 ShowId show_id,
                 std::vector<BookingItem> items,
                 Money total_amount,
                 UtcTimePoint created_at)
    : id_(std::move(id)),
      user_id_(std::move(user_id)),
      show_id_(std::move(show_id)),
      items_(std::move(items)),
      total_amount_(total_amount),
      state_(std::make_shared<CreatedState>()),
      created_at_(created_at) {
    if (items_.empty() || items_.size() > 10) {
        throw std::invalid_argument("Booking must contain between 1 and 10 items");
    }
}

Result<void> Booking::MarkHeld(ReservationId reservation_id, UtcTimePoint expires_at) {
    auto next = state_->Hold();
    if (next.IsErr()) return Result<void>::Err(next.Error());
    state_ = next.Value();
    reservation_id_ = std::move(reservation_id);
    expires_at_ = expires_at;
    return Result<void>::Ok();
}

Result<void> Booking::MarkPaymentPending() {
    auto next = state_->StartPayment();
    if (next.IsErr()) return Result<void>::Err(next.Error());
    state_ = next.Value();
    return Result<void>::Ok();
}

Result<void> Booking::Confirm(UtcTimePoint now) {
    auto next = state_->Confirm();
    if (next.IsErr()) return Result<void>::Err(next.Error());
    state_ = next.Value();
    confirmed_at_ = now;
    return Result<void>::Ok();
}

Result<void> Booking::MarkPaymentFailed() {
    auto next = state_->FailPayment();
    if (next.IsErr()) return Result<void>::Err(next.Error());
    state_ = next.Value();
    return Result<void>::Ok();
}

Result<void> Booking::Expire() {
    auto next = state_->Expire();
    if (next.IsErr()) return Result<void>::Err(next.Error());
    state_ = next.Value();
    return Result<void>::Ok();
}

Result<void> Booking::Cancel(UtcTimePoint now) {
    auto next = state_->Cancel();
    if (next.IsErr()) return Result<void>::Err(next.Error());
    state_ = next.Value();
    cancelled_at_ = now;
    return Result<void>::Ok();
}

Result<void> Booking::MarkRefundPending() {
    auto next = state_->StartRefund();
    if (next.IsErr()) return Result<void>::Err(next.Error());
    state_ = next.Value();
    return Result<void>::Ok();
}

Result<void> Booking::MarkRefunded() {
    auto next = state_->CompleteRefund();
    if (next.IsErr()) return Result<void>::Err(next.Error());
    state_ = next.Value();
    return Result<void>::Ok();
}

}  // namespace seatwise::domain
