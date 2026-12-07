#pragma once

#include <optional>
#include <vector>

#include "seatwise/domain/Booking.hpp"
#include "seatwise/domain/EventAndShow.hpp"
#include "seatwise/domain/PaymentAndRefund.hpp"
#include "seatwise/domain/Reservation.hpp"
#include "seatwise/domain/User.hpp"
#include "seatwise/domain/VenueAndSeat.hpp"
#include "seatwise/domain/WaitlistEntry.hpp"

namespace seatwise::domain {

// Repository Pattern abstractions: zero persistence framework leakage.
class IUserRepository {
  public:
    virtual ~IUserRepository() = default;
    virtual Result<void> Save(const User& user) = 0;
    [[nodiscard]] virtual std::optional<User> FindById(const UserId& id) const = 0;
    [[nodiscard]] virtual std::optional<User> FindByEmail(const Email& email) const = 0;
};

class IEventRepository {
  public:
    virtual ~IEventRepository() = default;
    virtual Result<void> SaveVenue(const Venue& venue) = 0;
    virtual Result<void> SaveAuditorium(const Auditorium& auditorium) = 0;
    virtual Result<void> SaveEvent(const Event& event) = 0;
    virtual Result<void> SaveShow(const Show& show) = 0;
    [[nodiscard]] virtual std::optional<Auditorium> FindAuditoriumById(
        const AuditoriumId& id) const = 0;
    [[nodiscard]] virtual std::optional<Event> FindEventById(const EventId& id) const = 0;
    [[nodiscard]] virtual std::optional<Show> FindShowById(const ShowId& id) const = 0;
    [[nodiscard]] virtual std::vector<Event> ListActiveEvents() const = 0;
};

class ISeatInventoryRepository {
  public:
    virtual ~ISeatInventoryRepository() = default;
    virtual Result<void> SaveShowSeats(const std::vector<ShowSeat>& seats) = 0;
    [[nodiscard]] virtual std::vector<ShowSeat> FindByShow(const ShowId& show_id) const = 0;
    [[nodiscard]] virtual std::vector<ShowSeat> FindByShowAndSeatIds(
        const ShowId& show_id, const std::vector<SeatId>& sorted_seat_ids) const = 0;
    [[nodiscard]] virtual std::vector<ShowSeat> FindExpiredHeldSeats(UtcTimePoint now) const = 0;
};

class IReservationRepository {
  public:
    virtual ~IReservationRepository() = default;
    virtual Result<void> Save(const Reservation& reservation) = 0;
    [[nodiscard]] virtual std::optional<Reservation> FindById(
        const ReservationId& id) const = 0;
    [[nodiscard]] virtual std::vector<Reservation> FindExpiredActive(UtcTimePoint now) const = 0;
};

class IBookingRepository {
  public:
    virtual ~IBookingRepository() = default;
    virtual Result<void> Save(const Booking& booking) = 0;
    [[nodiscard]] virtual std::optional<Booking> FindById(const BookingId& id) const = 0;
    [[nodiscard]] virtual std::optional<Booking> FindByReservationId(
        const ReservationId& reservation_id) const = 0;
    [[nodiscard]] virtual std::vector<Booking> FindByUser(const UserId& user_id) const = 0;
};

class IPaymentRepository {
  public:
    virtual ~IPaymentRepository() = default;
    virtual Result<void> SavePayment(const Payment& payment) = 0;
    virtual Result<void> SaveRefund(const Refund& refund) = 0;
    [[nodiscard]] virtual std::optional<Payment> FindPaymentById(const PaymentId& id) const = 0;
    [[nodiscard]] virtual std::optional<Payment> FindPaymentByBookingId(
        const BookingId& booking_id) const = 0;
};

class IWaitlistRepository {
  public:
    virtual ~IWaitlistRepository() = default;
    virtual Result<void> Save(const WaitlistEntry& entry) = 0;
    [[nodiscard]] virtual std::vector<WaitlistEntry> FindWaitingByShowFifo(
        const ShowId& show_id) const = 0;
    [[nodiscard]] virtual std::optional<WaitlistEntry> FindById(
        const WaitlistEntryId& id) const = 0;
};

}  // namespace seatwise::domain
