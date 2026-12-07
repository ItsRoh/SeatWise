#pragma once

#include <algorithm>
#include <map>
#include <vector>

#include "seatwise/domain/Repositories.hpp"

namespace seatwise::domain {

class InMemoryUserRepository final : public IUserRepository {
  public:
    Result<void> Save(const User& user) override {
        users_.insert_or_assign(user.Id().Value(), user);
        return Result<void>::Ok();
    }
    [[nodiscard]] std::optional<User> FindById(const UserId& id) const override {
        auto it = users_.find(id.Value());
        return it == users_.end() ? std::nullopt : std::optional<User>(it->second);
    }
    [[nodiscard]] std::optional<User> FindByEmail(const Email& email) const override {
        for (const auto& [_, u] : users_) {
            if (u.GetEmail() == email) return u;
        }
        return std::nullopt;
    }

  private:
    std::map<std::string, User> users_;
};

class InMemoryEventRepository final : public IEventRepository {
  public:
    Result<void> SaveVenue(const Venue& venue) override {
        venues_.insert_or_assign(venue.Id().Value(), venue);
        return Result<void>::Ok();
    }
    Result<void> SaveAuditorium(const Auditorium& auditorium) override {
        auditoriums_.insert_or_assign(auditorium.Id().Value(), auditorium);
        return Result<void>::Ok();
    }
    Result<void> SaveEvent(const Event& event) override {
        events_.insert_or_assign(event.Id().Value(), event);
        return Result<void>::Ok();
    }
    Result<void> SaveShow(const Show& show) override {
        shows_.insert_or_assign(show.Id().Value(), show);
        return Result<void>::Ok();
    }
    [[nodiscard]] std::optional<Auditorium> FindAuditoriumById(
        const AuditoriumId& id) const override {
        auto it = auditoriums_.find(id.Value());
        return it == auditoriums_.end() ? std::nullopt : std::optional<Auditorium>(it->second);
    }
    [[nodiscard]] std::optional<Event> FindEventById(const EventId& id) const override {
        auto it = events_.find(id.Value());
        return it == events_.end() ? std::nullopt : std::optional<Event>(it->second);
    }
    [[nodiscard]] std::optional<Show> FindShowById(const ShowId& id) const override {
        auto it = shows_.find(id.Value());
        return it == shows_.end() ? std::nullopt : std::optional<Show>(it->second);
    }
    [[nodiscard]] std::vector<Event> ListActiveEvents() const override {
        std::vector<Event> out;
        for (const auto& [_, ev] : events_) {
            if (ev.Status() == EventStatus::Active) out.push_back(ev);
        }
        return out;
    }

  private:
    std::map<std::string, Venue> venues_;
    std::map<std::string, Auditorium> auditoriums_;
    std::map<std::string, Event> events_;
    std::map<std::string, Show> shows_;
};

class InMemorySeatInventoryRepository final : public ISeatInventoryRepository {
  public:
    Result<void> SaveShowSeats(const std::vector<ShowSeat>& seats) override {
        for (const auto& s : seats) {
            seats_.insert_or_assign(s.Id().Value(), s);
        }
        return Result<void>::Ok();
    }
    [[nodiscard]] std::vector<ShowSeat> FindByShow(const ShowId& show_id) const override {
        std::vector<ShowSeat> out;
        for (const auto& [_, s] : seats_) {
            if (s.GetShowId() == show_id) out.push_back(s);
        }
        return out;
    }
    [[nodiscard]] std::vector<ShowSeat> FindByShowAndSeatIds(
        const ShowId& show_id, const std::vector<SeatId>& sorted_seat_ids) const override {
        std::vector<ShowSeat> out;
        for (const auto& [_, s] : seats_) {
            if (s.GetShowId() == show_id &&
                std::binary_search(sorted_seat_ids.begin(), sorted_seat_ids.end(), s.GetSeatId())) {
                out.push_back(s);
            }
        }
        return out;
    }
    [[nodiscard]] std::vector<ShowSeat> FindExpiredHeldSeats(UtcTimePoint now) const override {
        std::vector<ShowSeat> out;
        for (const auto& [_, s] : seats_) {
            if (s.Status() == ShowSeatStatus::Held && s.HeldUntil().has_value() &&
                *s.HeldUntil() <= now) {
                out.push_back(s);
            }
        }
        return out;
    }

  private:
    std::map<std::string, ShowSeat> seats_;
};

class InMemoryReservationRepository final : public IReservationRepository {
  public:
    Result<void> Save(const Reservation& reservation) override {
        reservations_.insert_or_assign(reservation.Id().Value(), reservation);
        return Result<void>::Ok();
    }
    [[nodiscard]] std::optional<Reservation> FindById(const ReservationId& id) const override {
        auto it = reservations_.find(id.Value());
        return it == reservations_.end() ? std::nullopt : std::optional<Reservation>(it->second);
    }
    [[nodiscard]] std::vector<Reservation> FindExpiredActive(UtcTimePoint now) const override {
        std::vector<Reservation> out;
        for (const auto& [_, r] : reservations_) {
            if (r.IsExpiredAt(now)) out.push_back(r);
        }
        return out;
    }

  private:
    std::map<std::string, Reservation> reservations_;
};

class InMemoryBookingRepository final : public IBookingRepository {
  public:
    Result<void> Save(const Booking& booking) override {
        bookings_.insert_or_assign(booking.Id().Value(), booking);
        return Result<void>::Ok();
    }
    [[nodiscard]] std::optional<Booking> FindById(const BookingId& id) const override {
        auto it = bookings_.find(id.Value());
        return it == bookings_.end() ? std::nullopt : std::optional<Booking>(it->second);
    }
    [[nodiscard]] std::optional<Booking> FindByReservationId(
        const ReservationId& reservation_id) const override {
        for (const auto& [_, b] : bookings_) {
            if (b.GetReservationId() == reservation_id) return b;
        }
        return std::nullopt;
    }
    [[nodiscard]] std::vector<Booking> FindByUser(const UserId& user_id) const override {
        std::vector<Booking> out;
        for (const auto& [_, b] : bookings_) {
            if (b.GetUserId() == user_id) out.push_back(b);
        }
        return out;
    }

  private:
    std::map<std::string, Booking> bookings_;
};

class InMemoryPaymentRepository final : public IPaymentRepository {
  public:
    Result<void> SavePayment(const Payment& payment) override {
        payments_.insert_or_assign(payment.Id().Value(), payment);
        return Result<void>::Ok();
    }
    Result<void> SaveRefund(const Refund& refund) override {
        refunds_.insert_or_assign(refund.Id().Value(), refund);
        return Result<void>::Ok();
    }
    [[nodiscard]] std::optional<Payment> FindPaymentById(const PaymentId& id) const override {
        auto it = payments_.find(id.Value());
        return it == payments_.end() ? std::nullopt : std::optional<Payment>(it->second);
    }
    [[nodiscard]] std::optional<Payment> FindPaymentByBookingId(
        const BookingId& booking_id) const override {
        for (const auto& [_, p] : payments_) {
            if (p.GetBookingId() == booking_id) return p;
        }
        return std::nullopt;
    }

  private:
    std::map<std::string, Payment> payments_;
    std::map<std::string, Refund> refunds_;
};

class InMemoryWaitlistRepository final : public IWaitlistRepository {
  public:
    Result<void> Save(const WaitlistEntry& entry) override {
        entries_.insert_or_assign(entry.Id().Value(), entry);
        return Result<void>::Ok();
    }
    [[nodiscard]] std::vector<WaitlistEntry> FindWaitingByShowFifo(
        const ShowId& show_id) const override {
        std::vector<WaitlistEntry> out;
        for (const auto& [_, e] : entries_) {
            if (e.GetShowId() == show_id && e.Status() == WaitlistStatus::Waiting) {
                out.push_back(e);
            }
        }
        std::sort(out.begin(), out.end(), [](const WaitlistEntry& a, const WaitlistEntry& b) {
            return a.CreatedAt() < b.CreatedAt();
        });
        return out;
    }
    [[nodiscard]] std::optional<WaitlistEntry> FindById(
        const WaitlistEntryId& id) const override {
        auto it = entries_.find(id.Value());
        return it == entries_.end() ? std::nullopt : std::optional<WaitlistEntry>(it->second);
    }

  private:
    std::map<std::string, WaitlistEntry> entries_;
};

}  // namespace seatwise::domain
