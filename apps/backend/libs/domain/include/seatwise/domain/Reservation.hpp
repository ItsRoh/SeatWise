#pragma once

#include <vector>

#include "seatwise/domain/Types.hpp"

namespace seatwise::domain {

enum class ReservationStatus { Active, Confirmed, Expired, Released };

class Reservation {
  public:
    Reservation(ReservationId id,
                ShowId show_id,
                UserId user_id,
                std::vector<SeatId> seat_ids,
                UtcTimePoint created_at,
                UtcTimePoint expires_at)
        : id_(std::move(id)),
          show_id_(std::move(show_id)),
          user_id_(std::move(user_id)),
          seat_ids_(std::move(seat_ids)),
          created_at_(created_at),
          expires_at_(expires_at) {
        if (seat_ids_.empty() || seat_ids_.size() > 10 || expires_at_ <= created_at_) {
            throw std::invalid_argument("Invalid Reservation: 1-10 seats and expires_at > created_at");
        }
    }

    [[nodiscard]] const ReservationId& Id() const noexcept { return id_; }
    [[nodiscard]] const ShowId& GetShowId() const noexcept { return show_id_; }
    [[nodiscard]] const UserId& GetUserId() const noexcept { return user_id_; }
    [[nodiscard]] const std::vector<SeatId>& SeatIds() const noexcept { return seat_ids_; }
    [[nodiscard]] UtcTimePoint CreatedAt() const noexcept { return created_at_; }
    [[nodiscard]] UtcTimePoint ExpiresAt() const noexcept { return expires_at_; }
    [[nodiscard]] ReservationStatus Status() const noexcept { return status_; }

    [[nodiscard]] bool IsExpiredAt(UtcTimePoint now) const noexcept {
        return status_ == ReservationStatus::Active && now >= expires_at_;
    }

    Result<void> MarkConfirmed(UtcTimePoint now) {
        if (status_ != ReservationStatus::Active) {
            return Result<void>::Err(
                {ErrorCode::InvalidStateTransition, "Reservation is not active"});
        }
        if (now >= expires_at_) {
            status_ = ReservationStatus::Expired;
            return Result<void>::Err(
                {ErrorCode::ReservationExpired, "Reservation has already expired"});
        }
        status_ = ReservationStatus::Confirmed;
        return Result<void>::Ok();
    }

    Result<void> MarkExpired() {
        if (status_ != ReservationStatus::Active) {
            return Result<void>::Err(
                {ErrorCode::InvalidStateTransition, "Only active reservations can expire"});
        }
        status_ = ReservationStatus::Expired;
        return Result<void>::Ok();
    }

    Result<void> Release() {
        if (status_ == ReservationStatus::Released) {
            return Result<void>::Ok();
        }
        if (status_ == ReservationStatus::Expired) {
            return Result<void>::Err(
                {ErrorCode::InvalidStateTransition, "Expired reservation cannot be released"});
        }
        status_ = ReservationStatus::Released;
        return Result<void>::Ok();
    }

  private:
    ReservationId id_;
    ShowId show_id_;
    UserId user_id_;
    std::vector<SeatId> seat_ids_;
    UtcTimePoint created_at_;
    UtcTimePoint expires_at_;
    ReservationStatus status_{ReservationStatus::Active};
};

}  // namespace seatwise::domain
