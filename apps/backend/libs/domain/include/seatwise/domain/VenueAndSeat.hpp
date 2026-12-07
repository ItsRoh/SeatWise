#pragma once

#include <string>
#include <vector>

#include "seatwise/domain/Types.hpp"

namespace seatwise::domain {

enum class SeatTier { Regular, Premium, Vip };

class Seat {
  public:
    Seat(SeatId id,
         AuditoriumId auditorium_id,
         SeatTier tier,
         std::string row_label,
         int seat_number,
         double price_multiplier)
        : id_(std::move(id)),
          auditorium_id_(std::move(auditorium_id)),
          tier_(tier),
          row_label_(std::move(row_label)),
          seat_number_(seat_number),
          price_multiplier_(price_multiplier) {
        if (row_label_.empty() || seat_number_ <= 0 || price_multiplier_ <= 0.0) {
            throw std::invalid_argument("Invalid Seat attributes");
        }
    }

    [[nodiscard]] const SeatId& Id() const noexcept { return id_; }
    [[nodiscard]] const AuditoriumId& GetAuditoriumId() const noexcept { return auditorium_id_; }
    [[nodiscard]] SeatTier Tier() const noexcept { return tier_; }
    [[nodiscard]] const std::string& RowLabel() const noexcept { return row_label_; }
    [[nodiscard]] int SeatNumber() const noexcept { return seat_number_; }
    [[nodiscard]] double PriceMultiplier() const noexcept { return price_multiplier_; }

    [[nodiscard]] std::string Label() const {
        return row_label_ + "-" + std::to_string(seat_number_);
    }

  private:
    SeatId id_;
    AuditoriumId auditorium_id_;
    SeatTier tier_;
    std::string row_label_;
    int seat_number_;
    double price_multiplier_;
};

class Auditorium {
  public:
    Auditorium(AuditoriumId id, VenueId venue_id, std::string name, std::vector<Seat> seats)
        : id_(std::move(id)),
          venue_id_(std::move(venue_id)),
          name_(std::move(name)),
          seats_(std::move(seats)) {
        if (name_.empty() || seats_.empty()) {
            throw std::invalid_argument("Auditorium requires a name and at least one seat");
        }
    }

    [[nodiscard]] const AuditoriumId& Id() const noexcept { return id_; }
    [[nodiscard]] const VenueId& GetVenueId() const noexcept { return venue_id_; }
    [[nodiscard]] const std::string& Name() const noexcept { return name_; }
    [[nodiscard]] const std::vector<Seat>& Seats() const noexcept { return seats_; }
    [[nodiscard]] std::size_t TotalSeats() const noexcept { return seats_.size(); }

  private:
    AuditoriumId id_;
    VenueId venue_id_;
    std::string name_;
    std::vector<Seat> seats_;
};

class Venue {
  public:
    Venue(VenueId id,
          UserId organizer_id,
          std::string name,
          std::string city,
          std::string address,
          std::string venue_timezone = "UTC")
        : id_(std::move(id)),
          organizer_id_(std::move(organizer_id)),
          name_(std::move(name)),
          city_(std::move(city)),
          address_(std::move(address)),
          timezone_(std::move(venue_timezone)) {
        if (name_.empty() || city_.empty() || address_.empty()) {
            throw std::invalid_argument("Venue name, city, and address are required");
        }
    }

    [[nodiscard]] const VenueId& Id() const noexcept { return id_; }
    [[nodiscard]] const UserId& OrganizerId() const noexcept { return organizer_id_; }
    [[nodiscard]] const std::string& Name() const noexcept { return name_; }
    [[nodiscard]] const std::string& City() const noexcept { return city_; }
    [[nodiscard]] const std::string& Address() const noexcept { return address_; }
    [[nodiscard]] const std::string& Timezone() const noexcept { return timezone_; }

  private:
    VenueId id_;
    UserId organizer_id_;
    std::string name_;
    std::string city_;
    std::string address_;
    std::string timezone_;
};

}  // namespace seatwise::domain
