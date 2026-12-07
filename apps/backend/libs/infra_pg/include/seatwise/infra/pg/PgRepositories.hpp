#pragma once

#include <drogon/orm/DbClient.h>

#include "seatwise/auth/AuthService.hpp"
#include "seatwise/domain/Repositories.hpp"

namespace seatwise::infra::pg {

class PgAuthRepository final : public auth::IAuthRepository {
  public:
    explicit PgAuthRepository(drogon::orm::DbClientPtr db) : db_(std::move(db)) {}

    domain::Result<void> CreateUserWithCredentials(const domain::User& user,
                                                   const std::string& password_hash) override;
    [[nodiscard]] std::optional<auth::StoredUserCredentials> FindCredentialsByEmail(
        const domain::Email& email) const override;
    [[nodiscard]] std::optional<domain::User> FindUserById(
        const domain::UserId& id) const override;
    domain::Result<void> SaveRefreshToken(const auth::RefreshTokenRecord& record) override;
    [[nodiscard]] std::optional<auth::RefreshTokenRecord> FindRefreshTokenByHash(
        const std::string& token_hash) const override;
    domain::Result<void> RevokeRefreshToken(const std::string& token_hash) override;

  private:
    drogon::orm::DbClientPtr db_;
};

class PgEventRepository final : public domain::IEventRepository {
  public:
    explicit PgEventRepository(drogon::orm::DbClientPtr db) : db_(std::move(db)) {}

    domain::Result<void> SaveVenue(const domain::Venue& venue) override;
    domain::Result<void> SaveAuditorium(const domain::Auditorium& auditorium) override;
    domain::Result<void> SaveEvent(const domain::Event& event) override;
    domain::Result<void> SaveShow(const domain::Show& show) override;
    [[nodiscard]] std::optional<domain::Auditorium> FindAuditoriumById(
        const domain::AuditoriumId& id) const override;
    [[nodiscard]] std::optional<domain::Event> FindEventById(
        const domain::EventId& id) const override;
    [[nodiscard]] std::optional<domain::Show> FindShowById(
        const domain::ShowId& id) const override;
    [[nodiscard]] std::vector<domain::Event> ListActiveEvents() const override;

    // Paginated & filtered queries for REST endpoints
    [[nodiscard]] std::vector<domain::Event> SearchEvents(const std::string& category,
                                                          const std::string& city,
                                                          const std::string& query,
                                                          int limit,
                                                          int offset) const;
    [[nodiscard]] std::vector<domain::Show> ListShows(const std::optional<std::string>& event_id,
                                                      int limit,
                                                      int offset) const;

  private:
    drogon::orm::DbClientPtr db_;
};

class PgSeatInventoryRepository final : public domain::ISeatInventoryRepository {
  public:
    explicit PgSeatInventoryRepository(drogon::orm::DbClientPtr db) : db_(std::move(db)) {}

    domain::Result<void> SaveShowSeats(const std::vector<domain::ShowSeat>& seats) override;
    [[nodiscard]] std::vector<domain::ShowSeat> FindByShow(
        const domain::ShowId& show_id) const override;
    [[nodiscard]] std::vector<domain::ShowSeat> FindByShowAndSeatIds(
        const domain::ShowId& show_id,
        const std::vector<domain::SeatId>& sorted_seat_ids) const override;
    [[nodiscard]] std::vector<domain::ShowSeat> FindExpiredHeldSeats(
        domain::UtcTimePoint now) const override;

  private:
    drogon::orm::DbClientPtr db_;
};

class PgBookingRepository final : public domain::IBookingRepository {
  public:
    explicit PgBookingRepository(drogon::orm::DbClientPtr db) : db_(std::move(db)) {}

    domain::Result<void> Save(const domain::Booking& booking) override;
    [[nodiscard]] std::optional<domain::Booking> FindById(
        const domain::BookingId& id) const override;
    [[nodiscard]] std::optional<domain::Booking> FindByReservationId(
        const domain::ReservationId& reservation_id) const override;
    [[nodiscard]] std::vector<domain::Booking> FindByUser(
        const domain::UserId& user_id) const override;
    [[nodiscard]] std::vector<domain::Booking> FindByUserPaginated(
        const domain::UserId& user_id, int limit, int offset) const;

  private:
    drogon::orm::DbClientPtr db_;
};

class PgPaymentRepository final : public domain::IPaymentRepository {
  public:
    explicit PgPaymentRepository(drogon::orm::DbClientPtr db) : db_(std::move(db)) {}

    domain::Result<void> SavePayment(const domain::Payment& payment) override;
    domain::Result<void> SaveRefund(const domain::Refund& refund) override;
    [[nodiscard]] std::optional<domain::Payment> FindPaymentById(
        const domain::PaymentId& id) const override;
    [[nodiscard]] std::optional<domain::Payment> FindPaymentByBookingId(
        const domain::BookingId& booking_id) const override;

  private:
    drogon::orm::DbClientPtr db_;
};

}  // namespace seatwise::infra::pg
