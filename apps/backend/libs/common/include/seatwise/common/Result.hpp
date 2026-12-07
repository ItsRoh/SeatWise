#pragma once

#include <optional>
#include <string>
#include <variant>

namespace seatwise::common {

enum class ErrorCode {
    InvalidArgument,
    Unauthorized,
    Forbidden,
    NotFound,
    Conflict,
    SeatUnavailable,
    ReservationExpired,
    TransientDbError,
    ServiceUnavailable,
    InternalError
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

}  // namespace seatwise::common
