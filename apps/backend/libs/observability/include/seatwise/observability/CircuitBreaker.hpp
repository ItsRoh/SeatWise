#pragma once

#include <chrono>
#include <functional>
#include <mutex>
#include <string_view>

#include "seatwise/domain/Types.hpp"

namespace seatwise::observability {

enum class CircuitState { Closed, Open, HalfOpen };

// Protects inter-service gRPC and external gateway calls against cascading failures.
class CircuitBreaker {
  public:
    CircuitBreaker(const domain::IClock& clock,
                   int failure_threshold = 5,
                   std::chrono::seconds cooldown = std::chrono::seconds(15))
        : clock_(clock), failure_threshold_(failure_threshold), cooldown_(cooldown) {}

    [[nodiscard]] CircuitState State() const {
        std::lock_guard<std::mutex> lk(mtx_);
        if (state_ == CircuitState::Open &&
            (clock_.NowUtc() - opened_at_) >= cooldown_) {
            return CircuitState::HalfOpen;
        }
        return state_;
    }

    template <typename Fn>
    auto Execute(Fn&& fn) -> decltype(fn()) {
        using Ret = decltype(fn());
        {
            std::lock_guard<std::mutex> lk(mtx_);
            if (state_ == CircuitState::Open) {
                if ((clock_.NowUtc() - opened_at_) >= cooldown_) {
                    state_ = CircuitState::HalfOpen;
                } else {
                    return Ret::Err(
                        {domain::ErrorCode::Conflict, "Circuit breaker is OPEN; failing fast"});
                }
            }
        }

        auto res = fn();
        std::lock_guard<std::mutex> lk(mtx_);
        if (res.IsOk()) {
            consecutive_failures_ = 0;
            state_ = CircuitState::Closed;
        } else {
            ++consecutive_failures_;
            if (state_ == CircuitState::HalfOpen || consecutive_failures_ >= failure_threshold_) {
                state_ = CircuitState::Open;
                opened_at_ = clock_.NowUtc();
            }
        }
        return res;
    }

  private:
    const domain::IClock& clock_;
    int failure_threshold_;
    std::chrono::seconds cooldown_;
    mutable std::mutex mtx_;
    CircuitState state_{CircuitState::Closed};
    int consecutive_failures_{0};
    domain::UtcTimePoint opened_at_{};
};

class InputValidator {
  public:
    [[nodiscard]] static bool IsValidUuid(std::string_view s) noexcept {
        if (s.size() != 36) return false;
        for (std::size_t i = 0; i < 36; ++i) {
            if (i == 8 || i == 13 || i == 18 || i == 23) {
                if (s[i] != '-') return false;
            } else {
                const unsigned char c = static_cast<unsigned char>(s[i]);
                if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                      (c >= 'A' && c <= 'F'))) {
                    return false;
                }
            }
        }
        return true;
    }
};

}  // namespace seatwise::observability
