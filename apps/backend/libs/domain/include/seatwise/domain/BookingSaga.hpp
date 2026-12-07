#pragma once

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "seatwise/domain/PaymentGateway.hpp"
#include "seatwise/domain/Services.hpp"

namespace seatwise::domain {

struct PaymentAuditEntry {
    PaymentId payment_id;
    BookingId booking_id;
    std::string from_status;
    std::string to_status;
    std::string actor;
    std::string reason;
    UtcTimePoint occurred_at;
};

class IPaymentAuditLog {
  public:
    virtual ~IPaymentAuditLog() = default;
    virtual void Record(PaymentAuditEntry entry) = 0;
    [[nodiscard]] virtual std::vector<PaymentAuditEntry> FindByPayment(
        const PaymentId& payment_id) const = 0;
};

class InMemoryPaymentAuditLog final : public IPaymentAuditLog {
  public:
    void Record(PaymentAuditEntry entry) override { entries_.push_back(std::move(entry)); }
    [[nodiscard]] std::vector<PaymentAuditEntry> FindByPayment(
        const PaymentId& payment_id) const override {
        std::vector<PaymentAuditEntry> out;
        for (const auto& e : entries_) {
            if (e.payment_id == payment_id) out.push_back(e);
        }
        return out;
    }

  private:
    std::vector<PaymentAuditEntry> entries_;
};

class IIdempotencyStore {
  public:
    virtual ~IIdempotencyStore() = default;
    [[nodiscard]] virtual std::optional<PaymentId> FindPaymentForKey(
        const std::string& idempotency_key) const = 0;
    virtual void SaveKey(const std::string& idempotency_key, const PaymentId& payment_id) = 0;
};

class InMemoryIdempotencyStore final : public IIdempotencyStore {
  public:
    [[nodiscard]] std::optional<PaymentId> FindPaymentForKey(
        const std::string& idempotency_key) const override {
        auto it = keys_.find(idempotency_key);
        return it == keys_.end() ? std::nullopt : std::optional<PaymentId>(it->second);
    }
    void SaveKey(const std::string& idempotency_key, const PaymentId& payment_id) override {
        keys_.insert_or_assign(idempotency_key, payment_id);
    }

  private:
    std::map<std::string, PaymentId> keys_;
};

class IWebhookDeduplicator {
  public:
    virtual ~IWebhookDeduplicator() = default;
    // Returns true if event_id is new and marked; false if already processed.
    virtual bool TryMarkProcessed(const std::string& provider_event_id) = 0;
};

class InMemoryWebhookDeduplicator final : public IWebhookDeduplicator {
  public:
    bool TryMarkProcessed(const std::string& provider_event_id) override {
        return seen_.insert(provider_event_id).second;
    }

  private:
    std::set<std::string> seen_;
};

struct RetryPolicy {
    int max_attempts{3};
};

// Distributed Transaction Coordinator (Saga Pattern):
// Ensures no DB transaction is held open during external gateway calls,
// supports idempotent retries, compensation on failure, webhook deduplication,
// and status reconciliation for timed-out/uncertain payments.
class BookingSagaOrchestrator {
  public:
    BookingSagaOrchestrator(IPaymentRepository& payment_repo,
                            std::unique_ptr<IPaymentGateway> gateway,
                            BookingService& booking_svc,
                            SeatInventoryService& inventory_svc,
                            IIdempotencyStore& idempotency_store,
                            IWebhookDeduplicator& webhook_dedup,
                            IPaymentAuditLog& audit_log,
                            const IClock& clock,
                            const DomainEventBus& event_bus,
                            RetryPolicy retry_policy = {})
        : payment_repo_(payment_repo),
          gateway_(std::move(gateway)),
          booking_svc_(booking_svc),
          inventory_svc_(inventory_svc),
          idempotency_store_(idempotency_store),
          webhook_dedup_(webhook_dedup),
          audit_log_(audit_log),
          clock_(clock),
          event_bus_(event_bus),
          retry_policy_(retry_policy) {}

    Result<Payment> ExecutePaymentStep(const BookingId& booking_id,
                                       PaymentId payment_id,
                                       const std::string& idempotency_key);

    Result<void> ProcessWebhook(const std::string& provider_event_id,
                                const PaymentId& payment_id,
                                GatewayOutcome outcome,
                                const std::string& provider_tx_id,
                                const std::string& failure_reason = "");

    Result<Payment> ReconcileUncertainPayment(const PaymentId& payment_id);

    Result<Refund> RefundConfirmedBooking(const BookingId& booking_id,
                                          RefundId refund_id,
                                          std::string reason);

  private:
    Result<void> FinalizeSuccess(Payment& payment,
                                 const std::string& provider_tx_id,
                                 const std::string& actor);
    Result<void> CompensateFailure(Payment& payment,
                                   const std::string& reason,
                                   const std::string& actor);

    IPaymentRepository& payment_repo_;
    std::unique_ptr<IPaymentGateway> gateway_;
    BookingService& booking_svc_;
    SeatInventoryService& inventory_svc_;
    IIdempotencyStore& idempotency_store_;
    IWebhookDeduplicator& webhook_dedup_;
    IPaymentAuditLog& audit_log_;
    const IClock& clock_;
    const DomainEventBus& event_bus_;
    RetryPolicy retry_policy_;
};

}  // namespace seatwise::domain
