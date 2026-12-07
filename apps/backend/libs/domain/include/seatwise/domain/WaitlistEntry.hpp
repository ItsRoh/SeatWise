#pragma once

#include <optional>

#include "seatwise/domain/Types.hpp"

namespace seatwise::domain {

enum class WaitlistStatus { Waiting, Notified, Fulfilled, Cancelled };

class WaitlistEntry {
  public:
    WaitlistEntry(WaitlistEntryId id,
                  ShowId show_id,
                  UserId user_id,
                  int desired_seats,
                  UtcTimePoint created_at)
        : id_(std::move(id)),
          show_id_(std::move(show_id)),
          user_id_(std::move(user_id)),
          desired_seats_(desired_seats),
          created_at_(created_at) {
        if (desired_seats_ < 1 || desired_seats_ > 10) {
            throw std::invalid_argument("desired_seats must be between 1 and 10");
        }
    }

    [[nodiscard]] const WaitlistEntryId& Id() const noexcept { return id_; }
    [[nodiscard]] const ShowId& GetShowId() const noexcept { return show_id_; }
    [[nodiscard]] const UserId& GetUserId() const noexcept { return user_id_; }
    [[nodiscard]] int DesiredSeats() const noexcept { return desired_seats_; }
    [[nodiscard]] WaitlistStatus Status() const noexcept { return status_; }
    [[nodiscard]] UtcTimePoint CreatedAt() const noexcept { return created_at_; }
    [[nodiscard]] std::optional<UtcTimePoint> NotifiedAt() const noexcept { return notified_at_; }

    Result<void> MarkNotified(UtcTimePoint now) {
        if (status_ != WaitlistStatus::Waiting) {
            return Result<void>::Err(
                {ErrorCode::InvalidStateTransition, "Only WAITING entries can be notified"});
        }
        status_ = WaitlistStatus::Notified;
        notified_at_ = now;
        return Result<void>::Ok();
    }

    Result<void> MarkFulfilled() {
        if (status_ != WaitlistStatus::Waiting && status_ != WaitlistStatus::Notified) {
            return Result<void>::Err(
                {ErrorCode::InvalidStateTransition, "Entry cannot be fulfilled from current state"});
        }
        status_ = WaitlistStatus::Fulfilled;
        return Result<void>::Ok();
    }

    Result<void> Cancel() {
        if (status_ == WaitlistStatus::Fulfilled) {
            return Result<void>::Err(
                {ErrorCode::InvalidStateTransition, "Fulfilled waitlist entry cannot be cancelled"});
        }
        status_ = WaitlistStatus::Cancelled;
        return Result<void>::Ok();
    }

  private:
    WaitlistEntryId id_;
    ShowId show_id_;
    UserId user_id_;
    int desired_seats_;
    WaitlistStatus status_{WaitlistStatus::Waiting};
    UtcTimePoint created_at_;
    std::optional<UtcTimePoint> notified_at_;
};

}  // namespace seatwise::domain
