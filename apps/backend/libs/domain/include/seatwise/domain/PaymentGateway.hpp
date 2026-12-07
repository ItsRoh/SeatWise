#pragma once

#include <memory>
#include <string>

#include "seatwise/domain/Types.hpp"

namespace seatwise::domain {

enum class GatewayOutcome { Succeeded, Failed, Timeout };

struct GatewayChargeResult {
    GatewayOutcome outcome{GatewayOutcome::Failed};
    bool succeeded{false};
    std::string provider_tx_id;
    std::string failure_reason;
};

struct GatewayStatusResult {
    GatewayOutcome outcome{GatewayOutcome::Timeout};
    std::string provider_tx_id;
    std::string failure_reason;
};

struct GatewayRefundResult {
    bool succeeded{false};
    std::string provider_refund_id;
    std::string failure_reason;
};

// Adapter Pattern target interface for external payment providers.
class IPaymentGateway {
  public:
    virtual ~IPaymentGateway() = default;
    [[nodiscard]] virtual std::string Name() const = 0;
    [[nodiscard]] virtual GatewayChargeResult Charge(const PaymentId& payment_id,
                                                     Money amount) = 0;
    [[nodiscard]] virtual GatewayStatusResult QueryStatus(const std::string& provider_tx_id) = 0;
    [[nodiscard]] virtual GatewayRefundResult Refund(const std::string& provider_tx_id,
                                                     Money amount) = 0;
};

// Simulated third-party gateway SDK model (adapted by Mock*Gateway classes).
class SimulatedThirdPartySdk {
  public:
    explicit SimulatedThirdPartySdk(bool should_succeed) : should_succeed_(should_succeed) {}

    [[nodiscard]] std::pair<int, std::string> ExecuteCardCharge(
        const std::string& reference, std::int64_t minor_units) const {
        if (!should_succeed_ || minor_units <= 0) {
            return {402, "DECLINED_BY_ISSUER"};
        }
        return {200, "sim_tx_" + reference};
    }

    [[nodiscard]] std::pair<int, std::string> ExecuteRefund(
        const std::string& tx_ref, std::int64_t minor_units) const {
        if (!should_succeed_ || minor_units <= 0) {
            return {502, "GATEWAY_REFUND_ERROR"};
        }
        return {200, "sim_rf_" + tx_ref};
    }

  private:
    bool should_succeed_;
};

class MockUPIGateway final : public IPaymentGateway {
  public:
    [[nodiscard]] std::string Name() const override { return "MockUPIGateway"; }

    [[nodiscard]] GatewayChargeResult Charge(const PaymentId& payment_id,
                                             Money amount) override {
        if (amount.AmountMinor() <= 0) {
            return {GatewayOutcome::Failed, false, "", "INVALID_AMOUNT"};
        }
        return {GatewayOutcome::Succeeded, true, "upi_tx_" + payment_id.Value(), ""};
    }

    [[nodiscard]] GatewayStatusResult QueryStatus(const std::string& provider_tx_id) override {
        return {GatewayOutcome::Succeeded, provider_tx_id, ""};
    }

    [[nodiscard]] GatewayRefundResult Refund(const std::string& provider_tx_id,
                                             Money amount) override {
        if (amount.AmountMinor() <= 0) return {false, "", "INVALID_AMOUNT"};
        return {true, "upi_rf_" + provider_tx_id, ""};
    }
};

class MockCardGateway final : public IPaymentGateway {
  public:
    explicit MockCardGateway(SimulatedThirdPartySdk sdk = SimulatedThirdPartySdk(true))
        : sdk_(sdk) {}

    [[nodiscard]] std::string Name() const override { return "MockCardGateway"; }

    [[nodiscard]] GatewayChargeResult Charge(const PaymentId& payment_id,
                                             Money amount) override {
        const auto [code, payload] = sdk_.ExecuteCardCharge(payment_id.Value(), amount.AmountMinor());
        if (code == 200) {
            return {GatewayOutcome::Succeeded, true, payload, ""};
        }
        return {GatewayOutcome::Failed, false, "", payload};
    }

    [[nodiscard]] GatewayStatusResult QueryStatus(const std::string& provider_tx_id) override {
        return {GatewayOutcome::Succeeded, provider_tx_id, ""};
    }

    [[nodiscard]] GatewayRefundResult Refund(const std::string& provider_tx_id,
                                             Money amount) override {
        const auto [code, payload] = sdk_.ExecuteRefund(provider_tx_id, amount.AmountMinor());
        if (code == 200) {
            return {true, payload, ""};
        }
        return {false, "", payload};
    }

  private:
    SimulatedThirdPartySdk sdk_;
};

class MockPaymentFailureGateway final : public IPaymentGateway {
  public:
    [[nodiscard]] std::string Name() const override { return "MockPaymentFailureGateway"; }

    [[nodiscard]] GatewayChargeResult Charge(const PaymentId& /*payment_id*/,
                                             Money /*amount*/) override {
        return {GatewayOutcome::Failed, false, "", "DECLINED_BY_ISSUER"};
    }

    [[nodiscard]] GatewayStatusResult QueryStatus(const std::string& provider_tx_id) override {
        return {GatewayOutcome::Failed, provider_tx_id, "DECLINED_BY_ISSUER"};
    }

    [[nodiscard]] GatewayRefundResult Refund(const std::string& /*provider_tx_id*/,
                                             Money /*amount*/) override {
        return {false, "", "REFUND_REJECTED"};
    }
};

// Simulates an external gateway timeout on Charge, later resolved via QueryStatus reconciliation.
class MockPaymentTimeoutGateway final : public IPaymentGateway {
  public:
    explicit MockPaymentTimeoutGateway(GatewayOutcome reconciled_outcome = GatewayOutcome::Succeeded)
        : reconciled_outcome_(reconciled_outcome) {}

    [[nodiscard]] std::string Name() const override { return "MockPaymentTimeoutGateway"; }

    [[nodiscard]] GatewayChargeResult Charge(const PaymentId& payment_id,
                                             Money /*amount*/) override {
        return {GatewayOutcome::Timeout, false, "timeout_tx_" + payment_id.Value(), "GATEWAY_TIMEOUT"};
    }

    [[nodiscard]] GatewayStatusResult QueryStatus(const std::string& provider_tx_id) override {
        return {reconciled_outcome_,
                provider_tx_id,
                reconciled_outcome_ == GatewayOutcome::Succeeded ? "" : "DECLINED_AFTER_TIMEOUT"};
    }

    [[nodiscard]] GatewayRefundResult Refund(const std::string& provider_tx_id,
                                             Money /*amount*/) override {
        return {true, "rf_" + provider_tx_id, ""};
    }

  private:
    GatewayOutcome reconciled_outcome_;
};

using MockPaymentGatewayAdapter = MockCardGateway;

enum class PaymentGatewayMode { AlwaysSucceed, AlwaysFail, Upi, Card, TimeoutThenSucceed, TimeoutThenFail };

// Factory Pattern for constructing configured payment gateway adapters.
class PaymentGatewayFactory {
  public:
    [[nodiscard]] static std::unique_ptr<IPaymentGateway> Create(PaymentGatewayMode mode) {
        switch (mode) {
            case PaymentGatewayMode::Upi:
                return std::make_unique<MockUPIGateway>();
            case PaymentGatewayMode::AlwaysSucceed:
            case PaymentGatewayMode::Card:
                return std::make_unique<MockCardGateway>(SimulatedThirdPartySdk(true));
            case PaymentGatewayMode::AlwaysFail:
                return std::make_unique<MockPaymentFailureGateway>();
            case PaymentGatewayMode::TimeoutThenSucceed:
                return std::make_unique<MockPaymentTimeoutGateway>(GatewayOutcome::Succeeded);
            case PaymentGatewayMode::TimeoutThenFail:
                return std::make_unique<MockPaymentTimeoutGateway>(GatewayOutcome::Failed);
        }
        return std::make_unique<MockCardGateway>(SimulatedThirdPartySdk(true));
    }
};

}  // namespace seatwise::domain
