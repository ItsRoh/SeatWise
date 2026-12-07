#pragma once

#include <chrono>
#include <string>

#include "seatwise/domain/Types.hpp"
#include "seatwise/domain/VenueAndSeat.hpp"

namespace seatwise::domain {

enum class EventCategory { Movie, Concert, Theater, Sports };
enum class EventStatus { Draft, Active, Archived };
enum class ShowStatus { Draft, Published, Cancelled, Completed };

class Event {
  public:
    Event(EventId id,
          UserId organizer_id,
          std::string title,
          EventCategory category,
          std::string description,
          std::chrono::minutes duration,
          std::string language = "English")
        : id_(std::move(id)),
          organizer_id_(std::move(organizer_id)),
          title_(std::move(title)),
          category_(category),
          description_(std::move(description)),
          duration_(duration),
          language_(std::move(language)) {
        if (title_.empty() || duration_.count() <= 0) {
            throw std::invalid_argument("Event requires a non-empty title and positive duration");
        }
    }

    [[nodiscard]] const EventId& Id() const noexcept { return id_; }
    [[nodiscard]] const UserId& OrganizerId() const noexcept { return organizer_id_; }
    [[nodiscard]] const std::string& Title() const noexcept { return title_; }
    [[nodiscard]] EventCategory Category() const noexcept { return category_; }
    [[nodiscard]] const std::string& Description() const noexcept { return description_; }
    [[nodiscard]] std::chrono::minutes Duration() const noexcept { return duration_; }
    [[nodiscard]] const std::string& Language() const noexcept { return language_; }
    [[nodiscard]] EventStatus Status() const noexcept { return status_; }

    void Activate() noexcept { status_ = EventStatus::Active; }
    void Archive() noexcept { status_ = EventStatus::Archived; }

  private:
    EventId id_;
    UserId organizer_id_;
    std::string title_;
    EventCategory category_;
    std::string description_;
    std::chrono::minutes duration_;
    std::string language_;
    EventStatus status_{EventStatus::Active};
};

class Show {
  public:
    Show(ShowId id,
         EventId event_id,
         AuditoriumId auditorium_id,
         UtcTimePoint start_time,
         UtcTimePoint end_time,
         Money base_price)
        : id_(std::move(id)),
          event_id_(std::move(event_id)),
          auditorium_id_(std::move(auditorium_id)),
          start_time_(start_time),
          end_time_(end_time),
          base_price_(base_price) {
        if (end_time_ <= start_time_ || base_price_.AmountMinor() <= 0) {
            throw std::invalid_argument("Show end_time must exceed start_time and price > 0");
        }
    }

    [[nodiscard]] const ShowId& Id() const noexcept { return id_; }
    [[nodiscard]] const EventId& GetEventId() const noexcept { return event_id_; }
    [[nodiscard]] const AuditoriumId& GetAuditoriumId() const noexcept { return auditorium_id_; }
    [[nodiscard]] UtcTimePoint StartTime() const noexcept { return start_time_; }
    [[nodiscard]] UtcTimePoint EndTime() const noexcept { return end_time_; }
    [[nodiscard]] const Money& BasePrice() const noexcept { return base_price_; }
    [[nodiscard]] ShowStatus Status() const noexcept { return status_; }

    Result<void> Publish() {
        if (status_ != ShowStatus::Draft) {
            return Result<void>::Err(
                {ErrorCode::InvalidStateTransition, "Only DRAFT shows can be published"});
        }
        status_ = ShowStatus::Published;
        return Result<void>::Ok();
    }

    Result<void> Cancel() {
        if (status_ == ShowStatus::Completed || status_ == ShowStatus::Cancelled) {
            return Result<void>::Err(
                {ErrorCode::InvalidStateTransition, "Show is already completed or cancelled"});
        }
        status_ = ShowStatus::Cancelled;
        return Result<void>::Ok();
    }

  private:
    ShowId id_;
    EventId event_id_;
    AuditoriumId auditorium_id_;
    UtcTimePoint start_time_;
    UtcTimePoint end_time_;
    Money base_price_;
    ShowStatus status_{ShowStatus::Draft};
};

enum class ShowSeatStatus { Available, Held, Booked, Blocked };

class ShowSeat {
  public:
    ShowSeat(ShowSeatId id,
             ShowId show_id,
             SeatId seat_id,
             SeatTier tier,
             std::string label,
             double price_multiplier,
             Money base_price)
        : id_(std::move(id)),
          show_id_(std::move(show_id)),
          seat_id_(std::move(seat_id)),
          tier_(tier),
          label_(std::move(label)),
          price_multiplier_(price_multiplier),
          price_(base_price.Multiply(price_multiplier)) {}

    [[nodiscard]] const ShowSeatId& Id() const noexcept { return id_; }
    [[nodiscard]] const ShowId& GetShowId() const noexcept { return show_id_; }
    [[nodiscard]] const SeatId& GetSeatId() const noexcept { return seat_id_; }
    [[nodiscard]] SeatTier Tier() const noexcept { return tier_; }
    [[nodiscard]] const std::string& Label() const noexcept { return label_; }
    [[nodiscard]] double PriceMultiplier() const noexcept { return price_multiplier_; }
    [[nodiscard]] const Money& Price() const noexcept { return price_; }
    [[nodiscard]] ShowSeatStatus Status() const noexcept { return status_; }
    [[nodiscard]] const std::optional<ReservationId>& HeldByReservation() const noexcept {
        return reservation_id_;
    }
    [[nodiscard]] std::optional<UtcTimePoint> HeldUntil() const noexcept { return held_until_; }
    [[nodiscard]] int Version() const noexcept { return version_; }

    [[nodiscard]] bool IsAvailableAt(UtcTimePoint now) const noexcept {
        if (status_ == ShowSeatStatus::Available) {
            return true;
        }
        if (status_ == ShowSeatStatus::Held && held_until_.has_value() && *held_until_ <= now) {
            return true;
        }
        return false;
    }

    Result<void> Hold(const ReservationId& res_id, UtcTimePoint now, UtcTimePoint expires_at) {
        if (!IsAvailableAt(now)) {
            return Result<void>::Err(
                {ErrorCode::SeatUnavailable, "Seat " + label_ + " is not available"});
        }
        status_ = ShowSeatStatus::Held;
        reservation_id_ = res_id;
        held_until_ = expires_at;
        ++version_;
        return Result<void>::Ok();
    }

    Result<void> ConfirmBooking(const ReservationId& res_id, UtcTimePoint now) {
        if (status_ != ShowSeatStatus::Held || reservation_id_ != res_id) {
            return Result<void>::Err(
                {ErrorCode::InvalidStateTransition, "Seat " + label_ + " is not held by reservation"});
        }
        if (held_until_.has_value() && *held_until_ <= now) {
            return Result<void>::Err(
                {ErrorCode::ReservationExpired, "Hold expired for seat " + label_});
        }
        status_ = ShowSeatStatus::Booked;
        held_until_.reset();
        ++version_;
        return Result<void>::Ok();
    }

    void Release() noexcept {
        status_ = ShowSeatStatus::Available;
        reservation_id_.reset();
        held_until_.reset();
        ++version_;
    }

    void Block() noexcept {
        status_ = ShowSeatStatus::Blocked;
        reservation_id_.reset();
        held_until_.reset();
        ++version_;
    }

  private:
    ShowSeatId id_;
    ShowId show_id_;
    SeatId seat_id_;
    SeatTier tier_;
    std::string label_;
    double price_multiplier_;
    Money price_;
    ShowSeatStatus status_{ShowSeatStatus::Available};
    std::optional<ReservationId> reservation_id_;
    std::optional<UtcTimePoint> held_until_;
    int version_{1};
};

}  // namespace seatwise::domain
