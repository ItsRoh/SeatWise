#pragma once

#include <optional>
#include <string>

#include "seatwise/domain/Types.hpp"

namespace seatwise::domain {

enum class PaymentStatus { Initiated, Processing, Succeeded, Failed, RefundPending, Refunded };
enum class RefundStatus { Pending, Succeeded, Failed };

class Payment {
  public:
    Payment(PaymentId id, BookingId booking_id, UserId user_id, Money amount, UtcTimePoint created_at)
        : id_(std::move(id)),
          booking_id_(std::move(booking_id)),
          user_id_(std::move(user_id)),
          amount_(amount),
          created_at_(created_at) {
        if (amount_.AmountMinor() <= 0) {
            throw std::invalid_argument("Payment amount must be positive");
        }
    }

    [[nodiscard]] const PaymentId& Id() const noexcept { return id_; }
    [[nodiscard]] const BookingId& GetBookingId() const noexcept { return booking_id_; }
    [[nodiscard]] const UserId& GetUserId() const noexcept { return user_id_; }
    [[nodiscard]] const Money& Amount() const noexcept { return amount_; }
    [[nodiscard]] PaymentStatus Status() const noexcept { return status_; }
    [[nodiscard]] const std::optional<std::string>& ProviderTxId() const noexcept {
        return provider_tx_id_;
    }
    [[nodiscard]] const std::optional<std::string>& FailureReason() const noexcept {
        return failure_reason_;
    }
    [[nodiscard]] UtcTimePoint CreatedAt() const noexcept { return created_at_; }

    Result<void> MarkProcessing(std::string provider_tx_id) {
        if (status_ != PaymentStatus::Initiated) {
            return Result<void>::Err(
                {ErrorCode::InvalidStateTransition, "Payment must be INITIATED to process"});
        }
        status_ = PaymentStatus::Processing;
        provider_tx_id_ = std::move(provider_tx_id);
        return Result<void>::Ok();
    }

    Result<void> MarkSucceeded(const std::string& provider_tx_id) {
        if (status_ != PaymentStatus::Initiated && status_ != PaymentStatus::Processing) {
            return Result<void>::Err(
                {ErrorCode::InvalidStateTransition, "Invalid transition to SUCCEEDED"});
        }
        status_ = PaymentStatus::Succeeded;
        if (!provider_tx_id.empty()) {
            provider_tx_id_ = provider_tx_id;
        }
        return Result<void>::Ok();
    }

    Result<void> MarkFailed(std::string reason) {
        if (status_ != PaymentStatus::Initiated && status_ != PaymentStatus::Processing) {
            return Result<void>::Err(
                {ErrorCode::InvalidStateTransition, "Invalid transition to FAILED"});
        }
        status_ = PaymentStatus::Failed;
        failure_reason_ = std::move(reason);
        return Result<void>::Ok();
    }

    Result<void> MarkRefundPending() {
        if (status_ != PaymentStatus::Succeeded) {
            return Result<void>::Err(
                {ErrorCode::InvalidStateTransition, "Only SUCCEEDED payments can be refunded"});
        }
        status_ = PaymentStatus::RefundPending;
        return Result<void>::Ok();
    }

    Result<void> MarkRefunded() {
        if (status_ != PaymentStatus::RefundPending) {
            return Result<void>::Err(
                {ErrorCode::InvalidStateTransition, "Payment must be REFUND_PENDING"});
        }
        status_ = PaymentStatus::Refunded;
        return Result<void>::Ok();
    }

  private:
    PaymentId id_;
    BookingId booking_id_;
    UserId user_id_;
    Money amount_;
    PaymentStatus status_{PaymentStatus::Initiated};
    std::optional<std::string> provider_tx_id_;
    std::optional<std::string> failure_reason_;
    UtcTimePoint created_at_;
};

class Refund {
  public:
    Refund(RefundId id,
           PaymentId payment_id,
           Money amount,
           std::string reason,
           UtcTimePoint created_at)
        : id_(std::move(id)),
          payment_id_(std::move(payment_id)),
          amount_(amount),
          reason_(std::move(reason)),
          created_at_(created_at) {
        if (amount_.AmountMinor() <= 0 || reason_.empty()) {
            throw std::invalid_argument("Refund requires positive amount and reason");
        }
    }

    [[nodiscard]] const RefundId& Id() const noexcept { return id_; }
    [[nodiscard]] const PaymentId& GetPaymentId() const noexcept { return payment_id_; }
    [[nodiscard]] const Money& Amount() const noexcept { return amount_; }
    [[nodiscard]] const std::string& Reason() const noexcept { return reason_; }
    [[nodiscard]] RefundStatus Status() const noexcept { return status_; }
    [[nodiscard]] const std::optional<std::string>& ProviderRefundId() const noexcept {
        return provider_refund_id_;
    }

    Result<void> MarkSucceeded(std::string provider_refund_id) {
        if (status_ != RefundStatus::Pending) {
            return Result<void>::Err(
                {ErrorCode::InvalidStateTransition, "Only PENDING refunds can succeed"});
        }
        status_ = RefundStatus::Succeeded;
        provider_refund_id_ = std::move(provider_refund_id);
        return Result<void>::Ok();
    }

    Result<void> MarkFailed() {
        if (status_ != RefundStatus::Pending) {
            return Result<void>::Err(
                {ErrorCode::InvalidStateTransition, "Only PENDING refunds can fail"});
        }
        status_ = RefundStatus::Failed;
        return Result<void>::Ok();
    }

  private:
    RefundId id_;
    PaymentId payment_id_;
    Money amount_;
    std::string reason_;
    RefundStatus status_{RefundStatus::Pending};
    std::optional<std::string> provider_refund_id_;
    UtcTimePoint created_at_;
};

}  // namespace seatwise::domain
