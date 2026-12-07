#include "seatwise/domain/BookingSaga.hpp"

namespace seatwise::domain {
namespace {

std::string PaymentStatusStr(PaymentStatus s) {
    switch (s) {
        case PaymentStatus::Initiated: return "INITIATED";
        case PaymentStatus::Processing: return "PROCESSING";
        case PaymentStatus::Succeeded: return "SUCCEEDED";
        case PaymentStatus::Failed: return "FAILED";
        case PaymentStatus::RefundPending: return "REFUND_PENDING";
        case PaymentStatus::Refunded: return "REFUNDED";
    }
    return "UNKNOWN";
}

}  // namespace

Result<Payment> BookingSagaOrchestrator::ExecutePaymentStep(const BookingId& booking_id,
                                                              PaymentId payment_id,
                                                              const std::string& idempotency_key) {
    if (idempotency_key.empty()) {
        return Result<Payment>::Err({ErrorCode::ValidationError, "Idempotency-Key is required"});
    }

    // 1. Idempotency check: repeated request never creates a second logical payment.
    if (const auto existing_pid = idempotency_store_.FindPaymentForKey(idempotency_key)) {
        auto existing_payment = payment_repo_.FindPaymentById(*existing_pid);
        if (existing_payment.has_value()) {
            return Result<Payment>::Ok(std::move(*existing_payment));
        }
    }

    // 2. Short local persistence step: transition booking to PAYMENT_PENDING & record INITIATED/PROCESSING.
    auto booking_res = booking_svc_.GetBooking(booking_id);
    if (booking_res.IsErr()) return Result<Payment>::Err(booking_res.Error());

    auto pending_booking = booking_svc_.MarkPaymentPending(booking_id);
    if (pending_booking.IsErr()) return Result<Payment>::Err(pending_booking.Error());

    Payment payment(payment_id,
                    booking_id,
                    pending_booking.Value().GetUserId(),
                    pending_booking.Value().TotalAmount(),
                    clock_.NowUtc());
    (void)payment.MarkProcessing("pending_" + payment_id.Value());
    (void)payment_repo_.SavePayment(payment);
    idempotency_store_.SaveKey(idempotency_key, payment_id);

    audit_log_.Record({payment_id,
                       booking_id,
                       "INITIATED",
                       "PROCESSING",
                       "BookingSaga",
                       "Payment initiated before external gateway call",
                       clock_.NowUtc()});

    // 3. External gateway call executes OUTSIDE any database transaction.
    const auto charge = gateway_->Charge(payment_id, payment.Amount());

    // 4. Persist outcome & drive Saga forward or compensate.
    if (charge.outcome == GatewayOutcome::Succeeded) {
        (void)FinalizeSuccess(payment, charge.provider_tx_id, "BookingSaga");
        return Result<Payment>::Ok(std::move(payment));
    }

    if (charge.outcome == GatewayOutcome::Timeout) {
        // Leave payment in PROCESSING (uncertain) so reconciliation resolves it without double-charging.
        audit_log_.Record({payment_id,
                           booking_id,
                           "PROCESSING",
                           "PROCESSING",
                           "BookingSaga",
                           "Gateway timeout; awaiting reconciliation",
                           clock_.NowUtc()});
        return Result<Payment>::Ok(std::move(payment));
    }

    (void)CompensateFailure(payment, charge.failure_reason, "BookingSaga");
    return Result<Payment>::Err({ErrorCode::PaymentDeclined, charge.failure_reason});
}

Result<void> BookingSagaOrchestrator::ProcessWebhook(const std::string& provider_event_id,
                                                     const PaymentId& payment_id,
                                                     GatewayOutcome outcome,
                                                     const std::string& provider_tx_id,
                                                     const std::string& failure_reason) {
    if (provider_event_id.empty()) {
        return Result<void>::Err({ErrorCode::ValidationError, "provider_event_id is required"});
    }
    if (!webhook_dedup_.TryMarkProcessed(provider_event_id)) {
        return Result<void>::Ok();  // Idempotent duplicate webhook
    }

    auto payment_opt = payment_repo_.FindPaymentById(payment_id);
    if (!payment_opt.has_value()) {
        return Result<void>::Err({ErrorCode::NotFound, "Payment not found"});
    }
    Payment payment = std::move(*payment_opt);
    if (payment.Status() == PaymentStatus::Succeeded ||
        payment.Status() == PaymentStatus::Refunded) {
        return Result<void>::Ok();
    }

    if (outcome == GatewayOutcome::Succeeded) {
        return FinalizeSuccess(payment, provider_tx_id, "Webhook");
    }
    if (outcome == GatewayOutcome::Failed) {
        return CompensateFailure(payment, failure_reason, "Webhook");
    }
    return Result<void>::Ok();
}

Result<Payment> BookingSagaOrchestrator::ReconcileUncertainPayment(const PaymentId& payment_id) {
    auto payment_opt = payment_repo_.FindPaymentById(payment_id);
    if (!payment_opt.has_value()) {
        return Result<Payment>::Err({ErrorCode::NotFound, "Payment not found"});
    }
    Payment payment = std::move(*payment_opt);
    if (payment.Status() != PaymentStatus::Processing) {
        return Result<Payment>::Ok(std::move(payment));  // Already finalized
    }

    const auto status_res =
        gateway_->QueryStatus(payment.ProviderTxId().value_or(payment_id.Value()));
    if (status_res.outcome == GatewayOutcome::Succeeded) {
        (void)FinalizeSuccess(payment, status_res.provider_tx_id, "Reconciliation");
    } else if (status_res.outcome == GatewayOutcome::Failed) {
        (void)CompensateFailure(payment, status_res.failure_reason, "Reconciliation");
    }
    return Result<Payment>::Ok(std::move(payment));
}

Result<Refund> BookingSagaOrchestrator::RefundConfirmedBooking(const BookingId& booking_id,
                                                               RefundId refund_id,
                                                               std::string reason) {
    auto payment_opt = payment_repo_.FindPaymentByBookingId(booking_id);
    if (!payment_opt.has_value()) {
        return Result<Refund>::Err({ErrorCode::NotFound, "Payment for booking not found"});
    }
    Payment payment = std::move(*payment_opt);
    auto pend = payment.MarkRefundPending();
    if (pend.IsErr()) return Result<Refund>::Err(pend.Error());
    (void)payment_repo_.SavePayment(payment);
    (void)booking_svc_.MarkRefundPending(booking_id);

    const auto gw_rf = gateway_->Refund(payment.ProviderTxId().value_or(""), payment.Amount());
    Refund refund(refund_id, payment.Id(), payment.Amount(), std::move(reason), clock_.NowUtc());
    if (!gw_rf.succeeded) {
        (void)refund.MarkFailed();
        (void)payment_repo_.SaveRefund(refund);
        return Result<Refund>::Err({ErrorCode::PaymentDeclined, gw_rf.failure_reason});
    }

    (void)refund.MarkSucceeded(gw_rf.provider_refund_id);
    (void)payment.MarkRefunded();
    (void)payment_repo_.SaveRefund(refund);
    (void)payment_repo_.SavePayment(payment);
    (void)booking_svc_.MarkRefunded(booking_id);

    audit_log_.Record({payment.Id(),
                       booking_id,
                       "REFUND_PENDING",
                       "REFUNDED",
                       "BookingSaga",
                       refund.Reason(),
                       clock_.NowUtc()});

    event_bus_.Publish(RefundCompletedEvent{
        refund_id, payment.Id(), booking_id, payment.GetUserId(), payment.Amount()});
    return Result<Refund>::Ok(std::move(refund));
}

Result<void> BookingSagaOrchestrator::FinalizeSuccess(Payment& payment,
                                                      const std::string& provider_tx_id,
                                                      const std::string& actor) {
    const std::string prev = PaymentStatusStr(payment.Status());
    (void)payment.MarkSucceeded(provider_tx_id);
    (void)payment_repo_.SavePayment(payment);

    audit_log_.Record({payment.Id(),
                       payment.GetBookingId(),
                       prev,
                       "SUCCEEDED",
                       actor,
                       "Gateway confirmed payment",
                       clock_.NowUtc()});

    // Bounded retry for booking/seat confirmation
    auto booking_res = booking_svc_.GetBooking(payment.GetBookingId());
    if (booking_res.IsErr()) return Result<void>::Err(booking_res.Error());

    Result<void> inv_confirm = Result<void>::Ok();
    if (booking_res.Value().GetReservationId().has_value()) {
        for (int attempt = 0; attempt < retry_policy_.max_attempts; ++attempt) {
            inv_confirm =
                inventory_svc_.ConfirmReservationSeats(*booking_res.Value().GetReservationId());
            if (inv_confirm.IsOk() ||
                inv_confirm.Error().code == ErrorCode::ReservationExpired) {
                break;
            }
        }
    }

    if (inv_confirm.IsErr()) {
        // Hold expired before confirmation succeeded -> compensate with automatic refund
        (void)payment.MarkRefundPending();
        const auto gw_rf = gateway_->Refund(provider_tx_id, payment.Amount());
        if (gw_rf.succeeded) {
            (void)payment.MarkRefunded();
        }
        (void)payment_repo_.SavePayment(payment);
        audit_log_.Record({payment.Id(),
                           payment.GetBookingId(),
                           "SUCCEEDED",
                           PaymentStatusStr(payment.Status()),
                           actor,
                           "Automatic compensation refund due to expired hold",
                           clock_.NowUtc()});
        return inv_confirm;
    }

    (void)booking_svc_.ConfirmBooking(payment.GetBookingId());
    return Result<void>::Ok();
}

Result<void> BookingSagaOrchestrator::CompensateFailure(Payment& payment,
                                                        const std::string& reason,
                                                        const std::string& actor) {
    const std::string prev = PaymentStatusStr(payment.Status());
    (void)payment.MarkFailed(reason);
    (void)payment_repo_.SavePayment(payment);

    audit_log_.Record({payment.Id(),
                       payment.GetBookingId(),
                       prev,
                       "FAILED",
                       actor,
                       reason,
                       clock_.NowUtc()});

    (void)booking_svc_.MarkPaymentFailed(payment.GetBookingId());
    auto booking_res = booking_svc_.GetBooking(payment.GetBookingId());
    if (booking_res.IsOk() && booking_res.Value().GetReservationId().has_value()) {
        (void)inventory_svc_.ReleaseReservationSeats(*booking_res.Value().GetReservationId());
    }

    event_bus_.Publish(
        PaymentFailedEvent{payment.Id(), payment.GetBookingId(), payment.GetUserId(), reason});
    return Result<void>::Ok();
}

}  // namespace seatwise::domain
