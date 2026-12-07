#pragma once

#include <chrono>
#include <compare>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>

namespace seatwise::domain {

// -----------------------------------------------------------------------------
// Explicit Domain Errors & Result<T>
// -----------------------------------------------------------------------------
enum class ErrorCode {
    ValidationError,
    NotFound,
    Conflict,
    SeatUnavailable,
    ReservationExpired,
    InvalidStateTransition,
    PaymentDeclined,
    Unauthorized
};

struct DomainError {
    ErrorCode code;
    std::string message;
};

template <typename T>
class Result {
  public:
    static Result Ok(T value) { return Result(std::move(value)); }
    static Result Err(DomainError error) { return Result(std::move(error)); }

    [[nodiscard]] bool IsOk() const noexcept { return std::holds_alternative<T>(storage_); }
    [[nodiscard]] bool IsErr() const noexcept { return std::holds_alternative<DomainError>(storage_); }

    [[nodiscard]] const T& Value() const& { return std::get<T>(storage_); }
    [[nodiscard]] T& Value() & { return std::get<T>(storage_); }
    [[nodiscard]] T&& Value() && { return std::get<T>(std::move(storage_)); }
    [[nodiscard]] const DomainError& Error() const& { return std::get<DomainError>(storage_); }

  private:
    explicit Result(T value) : storage_(std::move(value)) {}
    explicit Result(DomainError error) : storage_(std::move(error)) {}

    std::variant<T, DomainError> storage_;
};

template <>
class Result<void> {
  public:
    static Result Ok() { return Result(std::nullopt); }
    static Result Err(DomainError error) { return Result(std::move(error)); }

    [[nodiscard]] bool IsOk() const noexcept { return !error_.has_value(); }
    [[nodiscard]] bool IsErr() const noexcept { return error_.has_value(); }
    [[nodiscard]] const DomainError& Error() const& { return *error_; }

  private:
    explicit Result(std::nullopt_t) : error_(std::nullopt) {}
    explicit Result(DomainError error) : error_(std::move(error)) {}

    std::optional<DomainError> error_;
};

// -----------------------------------------------------------------------------
// Strong Identifiers
// -----------------------------------------------------------------------------
template <typename Tag>
class StrongId {
  public:
    StrongId() = default;
    explicit StrongId(std::string value) : value_(std::move(value)) {
        if (value_.empty()) {
            throw std::invalid_argument("Identifier cannot be empty");
        }
    }

    [[nodiscard]] const std::string& Value() const noexcept { return value_; }
    [[nodiscard]] bool IsEmpty() const noexcept { return value_.empty(); }

    auto operator<=>(const StrongId&) const = default;

  private:
    std::string value_;
};

using UserId = StrongId<struct UserTag>;
using VenueId = StrongId<struct VenueTag>;
using AuditoriumId = StrongId<struct AuditoriumTag>;
using SeatId = StrongId<struct SeatTag>;
using EventId = StrongId<struct EventTag>;
using ShowId = StrongId<struct ShowTag>;
using ShowSeatId = StrongId<struct ShowSeatTag>;
using BookingId = StrongId<struct BookingTag>;
using PaymentId = StrongId<struct PaymentTag>;
using RefundId = StrongId<struct RefundTag>;
using ReservationId = StrongId<struct ReservationTag>;
using WaitlistEntryId = StrongId<struct WaitlistEntryTag>;

// -----------------------------------------------------------------------------
// UTC Time & Clock Abstraction
// -----------------------------------------------------------------------------
using UtcTimePoint = std::chrono::sys_seconds;

class IClock {
  public:
    virtual ~IClock() = default;
    [[nodiscard]] virtual UtcTimePoint NowUtc() const = 0;
};

class SystemClock final : public IClock {
  public:
    [[nodiscard]] UtcTimePoint NowUtc() const override {
        return std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    }
};

// -----------------------------------------------------------------------------
// Money Value Object (Integer Minor Units)
// -----------------------------------------------------------------------------
enum class Currency { INR, USD, EUR };

[[nodiscard]] inline std::string ToString(Currency c) {
    switch (c) {
        case Currency::INR: return "INR";
        case Currency::USD: return "USD";
        case Currency::EUR: return "EUR";
    }
    return "INR";
}

class Money {
  public:
    Money() = default;
    Money(std::int64_t amount_minor, Currency currency)
        : amount_minor_(amount_minor), currency_(currency) {
        if (amount_minor_ < 0) {
            throw std::invalid_argument("Money amount cannot be negative");
        }
    }

    [[nodiscard]] std::int64_t AmountMinor() const noexcept { return amount_minor_; }
    [[nodiscard]] Currency GetCurrency() const noexcept { return currency_; }

    [[nodiscard]] Money Add(const Money& other) const {
        if (currency_ != other.currency_) {
            throw std::invalid_argument("Currency mismatch in Money::Add");
        }
        return Money(amount_minor_ + other.amount_minor_, currency_);
    }

    [[nodiscard]] Money Multiply(double factor) const {
        if (factor < 0.0) {
            throw std::invalid_argument("Multiplier cannot be negative");
        }
        const auto scaled = static_cast<std::int64_t>(
            static_cast<double>(amount_minor_) * factor + 0.5);
        return Money(scaled, currency_);
    }

    bool operator==(const Money&) const = default;

  private:
    std::int64_t amount_minor_{0};
    Currency currency_{Currency::INR};
};

// -----------------------------------------------------------------------------
// Email Value Object
// -----------------------------------------------------------------------------
class Email {
  public:
    Email() = default;
    explicit Email(std::string value) : value_(std::move(value)) {
        const auto at_pos = value_.find('@');
        const auto dot_pos = value_.find('.', at_pos == std::string::npos ? 0 : at_pos);
        if (at_pos == std::string::npos || at_pos == 0 || dot_pos == std::string::npos ||
            dot_pos == value_.size() - 1) {
            throw std::invalid_argument("Invalid email format: " + value_);
        }
    }

    [[nodiscard]] const std::string& Value() const noexcept { return value_; }
    bool operator==(const Email&) const = default;

  private:
    std::string value_;
};

}  // namespace seatwise::domain
