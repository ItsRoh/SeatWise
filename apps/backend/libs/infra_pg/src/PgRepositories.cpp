#include "seatwise/infra/pg/PgRepositories.hpp"

#include <chrono>
#include <stdexcept>

namespace seatwise::infra::pg {
namespace {

std::int16_t RoleToId(domain::UserRole role) {
    switch (role) {
        case domain::UserRole::Customer: return 1;
        case domain::UserRole::Organizer: return 2;
        case domain::UserRole::Admin: return 3;
    }
    return 1;
}

domain::UserRole RoleFromName(const std::string& name) {
    if (name == "ORGANIZER") return domain::UserRole::Organizer;
    if (name == "ADMIN") return domain::UserRole::Admin;
    return domain::UserRole::Customer;
}

std::string CategoryToString(domain::EventCategory c) {
    switch (c) {
        case domain::EventCategory::Movie: return "MOVIE";
        case domain::EventCategory::Concert: return "CONCERT";
        case domain::EventCategory::Theater: return "THEATER";
        case domain::EventCategory::Sports: return "SPORTS";
    }
    return "MOVIE";
}

domain::EventCategory ParseCategory(const std::string& s) {
    if (s == "CONCERT") return domain::EventCategory::Concert;
    if (s == "THEATER") return domain::EventCategory::Theater;
    if (s == "SPORTS") return domain::EventCategory::Sports;
    return domain::EventCategory::Movie;
}

domain::SeatTier ParseTier(const std::string& s) {
    if (s == "VIP") return domain::SeatTier::Vip;
    if (s == "PREMIUM") return domain::SeatTier::Premium;
    return domain::SeatTier::Regular;
}

domain::UtcTimePoint EpochSecondsToUtc(std::int64_t sec) {
    return domain::UtcTimePoint(std::chrono::seconds(sec));
}

}  // namespace

// -----------------------------------------------------------------------------
// PgAuthRepository (Parameterized Queries Only)
// -----------------------------------------------------------------------------
domain::Result<void> PgAuthRepository::CreateUserWithCredentials(
    const domain::User& user, const std::string& password_hash) {
    try {
        db_->execSqlSync(
            "INSERT INTO auth.users (id, email, password_hash, full_name, role_id, is_active) "
            "VALUES ($1::uuid, $2, $3, $4, $5, $6)",
            user.Id().Value(),
            user.GetEmail().Value(),
            password_hash,
            user.FullName(),
            RoleToId(user.Role()),
            user.IsActive());
        return domain::Result<void>::Ok();
    } catch (const drogon::orm::DrogonDbException& ex) {
        return domain::Result<void>::Err({domain::ErrorCode::Conflict, ex.base().what()});
    }
}

std::optional<auth::StoredUserCredentials> PgAuthRepository::FindCredentialsByEmail(
    const domain::Email& email) const {
    const auto res = db_->execSqlSync(
        "SELECT u.id::text, u.email, u.password_hash, u.full_name, r.name AS role_name, "
        "u.is_active, EXTRACT(EPOCH FROM u.created_at)::bigint AS created_epoch "
        "FROM auth.users u JOIN auth.roles r ON u.role_id = r.id "
        "WHERE u.email = $1",
        email.Value());
    if (res.empty()) return std::nullopt;

    const auto& row = res[0];
    domain::User user(domain::UserId(row["id"].as<std::string>()),
                      domain::Email(row["email"].as<std::string>()),
                      row["full_name"].as<std::string>(),
                      RoleFromName(row["role_name"].as<std::string>()),
                      EpochSecondsToUtc(row["created_epoch"].as<std::int64_t>()));
    if (!row["is_active"].as<bool>()) user.Deactivate();
    return auth::StoredUserCredentials{std::move(user), row["password_hash"].as<std::string>()};
}

std::optional<domain::User> PgAuthRepository::FindUserById(const domain::UserId& id) const {
    const auto res = db_->execSqlSync(
        "SELECT u.id::text, u.email, u.full_name, r.name AS role_name, "
        "u.is_active, EXTRACT(EPOCH FROM u.created_at)::bigint AS created_epoch "
        "FROM auth.users u JOIN auth.roles r ON u.role_id = r.id "
        "WHERE u.id = $1::uuid",
        id.Value());
    if (res.empty()) return std::nullopt;

    const auto& row = res[0];
    domain::User user(domain::UserId(row["id"].as<std::string>()),
                      domain::Email(row["email"].as<std::string>()),
                      row["full_name"].as<std::string>(),
                      RoleFromName(row["role_name"].as<std::string>()),
                      EpochSecondsToUtc(row["created_epoch"].as<std::int64_t>()));
    if (!row["is_active"].as<bool>()) user.Deactivate();
    return user;
}

domain::Result<void> PgAuthRepository::SaveRefreshToken(const auth::RefreshTokenRecord& record) {
    try {
        db_->execSqlSync(
            "INSERT INTO auth.refresh_tokens (id, user_id, token_hash, expires_at) "
            "VALUES ($1::uuid, $2::uuid, $3, TO_TIMESTAMP($4))",
            record.id,
            record.user_id.Value(),
            record.token_hash,
            record.expires_at.time_since_epoch().count());
        return domain::Result<void>::Ok();
    } catch (const drogon::orm::DrogonDbException& ex) {
        return domain::Result<void>::Err({domain::ErrorCode::Conflict, ex.base().what()});
    }
}

std::optional<auth::RefreshTokenRecord> PgAuthRepository::FindRefreshTokenByHash(
    const std::string& token_hash) const {
    const auto res = db_->execSqlSync(
        "SELECT id::text, user_id::text, token_hash, "
        "EXTRACT(EPOCH FROM expires_at)::bigint AS exp_epoch, "
        "(revoked_at IS NOT NULL) AS revoked "
        "FROM auth.refresh_tokens WHERE token_hash = $1",
        token_hash);
    if (res.empty()) return std::nullopt;
    const auto& row = res[0];
    return auth::RefreshTokenRecord{
        row["id"].as<std::string>(),
        domain::UserId(row["user_id"].as<std::string>()),
        row["token_hash"].as<std::string>(),
        EpochSecondsToUtc(row["exp_epoch"].as<std::int64_t>()),
        row["revoked"].as<bool>(),
    };
}

domain::Result<void> PgAuthRepository::RevokeRefreshToken(const std::string& token_hash) {
    db_->execSqlSync(
        "UPDATE auth.refresh_tokens SET revoked_at = NOW() "
        "WHERE token_hash = $1 AND revoked_at IS NULL",
        token_hash);
    return domain::Result<void>::Ok();
}

// -----------------------------------------------------------------------------
// PgEventRepository
// -----------------------------------------------------------------------------
domain::Result<void> PgEventRepository::SaveVenue(const domain::Venue& venue) {
    db_->execSqlSync(
        "INSERT INTO catalog.venues (id, organizer_id, name, city, address, timezone) "
        "VALUES ($1::uuid, $2::uuid, $3, $4, $5, $6) "
        "ON CONFLICT (id) DO UPDATE SET name = EXCLUDED.name, city = EXCLUDED.city, "
        "address = EXCLUDED.address, updated_at = NOW()",
        venue.Id().Value(),
        venue.OrganizerId().Value(),
        venue.Name(),
        venue.City(),
        venue.Address(),
        venue.Timezone());
    return domain::Result<void>::Ok();
}

domain::Result<void> PgEventRepository::SaveAuditorium(const domain::Auditorium& auditorium) {
    auto tx = db_->newTransaction();
    tx->execSqlSync(
        "INSERT INTO catalog.auditoriums (id, venue_id, name, total_seats) "
        "VALUES ($1::uuid, $2::uuid, $3, $4) ON CONFLICT (id) DO NOTHING",
        auditorium.Id().Value(),
        auditorium.GetVenueId().Value(),
        auditorium.Name(),
        static_cast<int>(auditorium.TotalSeats()));

    for (const auto& s : auditorium.Seats()) {
        const std::string tier_str =
            s.Tier() == domain::SeatTier::Vip ? "VIP"
            : (s.Tier() == domain::SeatTier::Premium ? "PREMIUM" : "REGULAR");
        tx->execSqlSync(
            "INSERT INTO catalog.seats (id, auditorium_id, section, row_label, seat_number, price_multiplier) "
            "VALUES ($1::uuid, $2::uuid, $3, $4, $5, $6) ON CONFLICT (id) DO NOTHING",
            s.Id().Value(),
            auditorium.Id().Value(),
            tier_str,
            s.RowLabel(),
            s.SeatNumber(),
            s.PriceMultiplier());
    }
    return domain::Result<void>::Ok();
}

domain::Result<void> PgEventRepository::SaveEvent(const domain::Event& event) {
    const std::string status_str =
        event.Status() == domain::EventStatus::Active ? "ACTIVE"
        : (event.Status() == domain::EventStatus::Archived ? "ARCHIVED" : "DRAFT");
    db_->execSqlSync(
        "INSERT INTO catalog.events (id, organizer_id, title, category, description, duration_mins, language, status) "
        "VALUES ($1::uuid, $2::uuid, $3, $4, $5, $6, $7, $8) "
        "ON CONFLICT (id) DO UPDATE SET title = EXCLUDED.title, category = EXCLUDED.category, "
        "description = EXCLUDED.description, duration_mins = EXCLUDED.duration_mins, "
        "language = EXCLUDED.language, status = EXCLUDED.status, updated_at = NOW()",
        event.Id().Value(),
        event.OrganizerId().Value(),
        event.Title(),
        CategoryToString(event.Category()),
        event.Description(),
        static_cast<int>(event.Duration().count()),
        event.Language(),
        status_str);
    return domain::Result<void>::Ok();
}

domain::Result<void> PgEventRepository::SaveShow(const domain::Show& show) {
    const std::string status_str =
        show.Status() == domain::ShowStatus::Published ? "PUBLISHED"
        : (show.Status() == domain::ShowStatus::Cancelled ? "CANCELLED"
           : (show.Status() == domain::ShowStatus::Completed ? "COMPLETED" : "DRAFT"));
    db_->execSqlSync(
        "INSERT INTO catalog.shows (id, event_id, auditorium_id, start_time, end_time, base_price_minor, currency, status) "
        "VALUES ($1::uuid, $2::uuid, $3::uuid, TO_TIMESTAMP($4), TO_TIMESTAMP($5), $6, $7, $8) "
        "ON CONFLICT (id) DO UPDATE SET status = EXCLUDED.status, updated_at = NOW()",
        show.Id().Value(),
        show.GetEventId().Value(),
        show.GetAuditoriumId().Value(),
        show.StartTime().time_since_epoch().count(),
        show.EndTime().time_since_epoch().count(),
        show.BasePrice().AmountMinor(),
        domain::ToString(show.BasePrice().GetCurrency()),
        status_str);
    return domain::Result<void>::Ok();
}

std::optional<domain::Auditorium> PgEventRepository::FindAuditoriumById(
    const domain::AuditoriumId& id) const {
    const auto a_res = db_->execSqlSync(
        "SELECT id::text, venue_id::text, name FROM catalog.auditoriums WHERE id = $1::uuid",
        id.Value());
    if (a_res.empty()) return std::nullopt;
    const auto s_res = db_->execSqlSync(
        "SELECT id::text, section, row_label, seat_number, price_multiplier::float8 "
        "FROM catalog.seats WHERE auditorium_id = $1::uuid ORDER BY row_label, seat_number",
        id.Value());
    std::vector<domain::Seat> seats;
    seats.reserve(s_res.size());
    for (const auto& row : s_res) {
        seats.emplace_back(domain::SeatId(row["id"].as<std::string>()),
                           id,
                           ParseTier(row["section"].as<std::string>()),
                           row["row_label"].as<std::string>(),
                           row["seat_number"].as<int>(),
                           row["price_multiplier"].as<double>());
    }
    return domain::Auditorium(id,
                              domain::VenueId(a_res[0]["venue_id"].as<std::string>()),
                              a_res[0]["name"].as<std::string>(),
                              std::move(seats));
}

std::optional<domain::Event> PgEventRepository::FindEventById(const domain::EventId& id) const {
    const auto res = db_->execSqlSync(
        "SELECT id::text, organizer_id::text, title, category, description, duration_mins, language, status "
        "FROM catalog.events WHERE id = $1::uuid",
        id.Value());
    if (res.empty()) return std::nullopt;
    const auto& r = res[0];
    domain::Event ev(id,
                     domain::UserId(r["organizer_id"].as<std::string>()),
                     r["title"].as<std::string>(),
                     ParseCategory(r["category"].as<std::string>()),
                     r["description"].as<std::string>(),
                     std::chrono::minutes(r["duration_mins"].as<int>()),
                     r["language"].as<std::string>());
    if (r["status"].as<std::string>() == "ARCHIVED") ev.Archive();
    return ev;
}

std::optional<domain::Show> PgEventRepository::FindShowById(const domain::ShowId& id) const {
    const auto res = db_->execSqlSync(
        "SELECT id::text, event_id::text, auditorium_id::text, "
        "EXTRACT(EPOCH FROM start_time)::bigint AS start_ep, "
        "EXTRACT(EPOCH FROM end_time)::bigint AS end_ep, "
        "base_price_minor, status "
        "FROM catalog.shows WHERE id = $1::uuid",
        id.Value());
    if (res.empty()) return std::nullopt;
    const auto& r = res[0];
    domain::Show show(id,
                      domain::EventId(r["event_id"].as<std::string>()),
                      domain::AuditoriumId(r["auditorium_id"].as<std::string>()),
                      EpochSecondsToUtc(r["start_ep"].as<std::int64_t>()),
                      EpochSecondsToUtc(r["end_ep"].as<std::int64_t>()),
                      domain::Money(r["base_price_minor"].as<std::int64_t>(), domain::Currency::INR));
    if (r["status"].as<std::string>() == "PUBLISHED") (void)show.Publish();
    return show;
}

std::vector<domain::Event> PgEventRepository::ListActiveEvents() const {
    return SearchEvents("", "", "", 50, 0);
}

std::vector<domain::Event> PgEventRepository::SearchEvents(const std::string& category,
                                                           const std::string& /*city*/,
                                                           const std::string& query,
                                                           int limit,
                                                           int offset) const {
    const auto res = db_->execSqlSync(
        "SELECT id::text, organizer_id::text, title, category, description, duration_mins, language "
        "FROM catalog.events "
        "WHERE status = 'ACTIVE' "
        "AND ($1 = '' OR category = $1) "
        "AND ($2 = '' OR title ILIKE '%' || $2 || '%') "
        "ORDER BY created_at DESC LIMIT $3 OFFSET $4",
        category,
        query,
        static_cast<std::int64_t>(limit),
        static_cast<std::int64_t>(offset));
    std::vector<domain::Event> out;
    out.reserve(res.size());
    for (const auto& r : res) {
        out.emplace_back(domain::EventId(r["id"].as<std::string>()),
                         domain::UserId(r["organizer_id"].as<std::string>()),
                         r["title"].as<std::string>(),
                         ParseCategory(r["category"].as<std::string>()),
                         r["description"].as<std::string>(),
                         std::chrono::minutes(r["duration_mins"].as<int>()),
                         r["language"].as<std::string>());
    }
    return out;
}

std::vector<domain::Show> PgEventRepository::ListShows(const std::optional<std::string>& event_id,
                                                       int limit,
                                                       int offset) const {
    const std::string ev_filter = event_id.value_or("");
    const auto res = db_->execSqlSync(
        "SELECT id::text, event_id::text, auditorium_id::text, "
        "EXTRACT(EPOCH FROM start_time)::bigint AS start_ep, "
        "EXTRACT(EPOCH FROM end_time)::bigint AS end_ep, "
        "base_price_minor "
        "FROM catalog.shows "
        "WHERE status = 'PUBLISHED' AND ($1 = '' OR event_id::text = $1) "
        "ORDER BY start_time ASC LIMIT $2 OFFSET $3",
        ev_filter,
        static_cast<std::int64_t>(limit),
        static_cast<std::int64_t>(offset));
    std::vector<domain::Show> out;
    out.reserve(res.size());
    for (const auto& r : res) {
        domain::Show s(domain::ShowId(r["id"].as<std::string>()),
                       domain::EventId(r["event_id"].as<std::string>()),
                       domain::AuditoriumId(r["auditorium_id"].as<std::string>()),
                       EpochSecondsToUtc(r["start_ep"].as<std::int64_t>()),
                       EpochSecondsToUtc(r["end_ep"].as<std::int64_t>()),
                       domain::Money(r["base_price_minor"].as<std::int64_t>(), domain::Currency::INR));
        (void)s.Publish();
        out.push_back(std::move(s));
    }
    return out;
}

// -----------------------------------------------------------------------------
// PgSeatInventoryRepository (Atomic Row-Level Locking & Outbox)
// -----------------------------------------------------------------------------
domain::Result<void> PgSeatInventoryRepository::SaveShowSeats(
    const std::vector<domain::ShowSeat>& seats) {
    auto tx = db_->newTransaction();
    for (const auto& s : seats) {
        const std::string tier_str =
            s.Tier() == domain::SeatTier::Vip ? "VIP"
            : (s.Tier() == domain::SeatTier::Premium ? "PREMIUM" : "REGULAR");
        const std::string status_str =
            s.Status() == domain::ShowSeatStatus::Held ? "RESERVED"
            : (s.Status() == domain::ShowSeatStatus::Booked ? "BOOKED"
               : (s.Status() == domain::ShowSeatStatus::Blocked ? "BLOCKED" : "AVAILABLE"));
        tx->execSqlSync(
            "INSERT INTO inventory.show_seats "
            "(id, show_id, seat_id, section, row_label, seat_number, price_minor, currency, status, version) "
            "VALUES ($1::uuid, $2::uuid, $3::uuid, $4, $5, $6, $7, $8, $9, $10) "
            "ON CONFLICT (show_id, seat_id) DO UPDATE SET status = EXCLUDED.status, "
            "version = inventory.show_seats.version + 1, updated_at = NOW()",
            s.Id().Value(),
            s.GetShowId().Value(),
            s.GetSeatId().Value(),
            tier_str,
            s.Label(),
            1,
            s.Price().AmountMinor(),
            domain::ToString(s.Price().GetCurrency()),
            status_str,
            s.Version());
    }
    return domain::Result<void>::Ok();
}

std::vector<domain::ShowSeat> PgSeatInventoryRepository::FindByShow(
    const domain::ShowId& show_id) const {
    const auto res = db_->execSqlSync(
        "SELECT id::text, seat_id::text, section, row_label, seat_number, price_minor "
        "FROM inventory.show_seats WHERE show_id = $1::uuid ORDER BY row_label, seat_number",
        show_id.Value());
    std::vector<domain::ShowSeat> out;
    out.reserve(res.size());
    for (const auto& r : res) {
        out.emplace_back(
            domain::ShowSeatId(r["id"].as<std::string>()),
            show_id,
            domain::SeatId(r["seat_id"].as<std::string>()),
            ParseTier(r["section"].as<std::string>()),
            r["row_label"].as<std::string>() + "-" + std::to_string(r["seat_number"].as<int>()),
            1.0,
            domain::Money(r["price_minor"].as<std::int64_t>(), domain::Currency::INR));
    }
    return out;
}

std::vector<domain::ShowSeat> PgSeatInventoryRepository::FindByShowAndSeatIds(
    const domain::ShowId& show_id, const std::vector<domain::SeatId>& sorted_seat_ids) const {
    if (sorted_seat_ids.empty()) return {};
    std::vector<domain::ShowSeat> out;
    for (const auto& sid : sorted_seat_ids) {
        const auto res = db_->execSqlSync(
            "SELECT id::text, seat_id::text, section, row_label, seat_number, price_minor "
            "FROM inventory.show_seats WHERE show_id = $1::uuid AND seat_id = $2::uuid",
            show_id.Value(),
            sid.Value());
        for (const auto& r : res) {
            out.emplace_back(
                domain::ShowSeatId(r["id"].as<std::string>()),
                show_id,
                domain::SeatId(r["seat_id"].as<std::string>()),
                ParseTier(r["section"].as<std::string>()),
                r["row_label"].as<std::string>() + "-" + std::to_string(r["seat_number"].as<int>()),
                1.0,
                domain::Money(r["price_minor"].as<std::int64_t>(), domain::Currency::INR));
        }
    }
    return out;
}

std::vector<domain::ShowSeat> PgSeatInventoryRepository::FindExpiredHeldSeats(
    domain::UtcTimePoint /*now*/) const {
    const auto res = db_->execSqlSync(
        "SELECT id::text, show_id::text, seat_id::text, section, row_label, seat_number, price_minor "
        "FROM inventory.show_seats WHERE status = 'RESERVED' AND reserved_until <= NOW()");
    std::vector<domain::ShowSeat> out;
    out.reserve(res.size());
    for (const auto& r : res) {
        out.emplace_back(
            domain::ShowSeatId(r["id"].as<std::string>()),
            domain::ShowId(r["show_id"].as<std::string>()),
            domain::SeatId(r["seat_id"].as<std::string>()),
            ParseTier(r["section"].as<std::string>()),
            r["row_label"].as<std::string>() + "-" + std::to_string(r["seat_number"].as<int>()),
            1.0,
            domain::Money(r["price_minor"].as<std::int64_t>(), domain::Currency::INR));
    }
    return out;
}

// -----------------------------------------------------------------------------
// PgBookingRepository & PgPaymentRepository
// -----------------------------------------------------------------------------
domain::Result<void> PgBookingRepository::Save(const domain::Booking& booking) {
    auto tx = db_->newTransaction();
    tx->execSqlSync(
        "INSERT INTO booking.bookings "
        "(id, user_id, show_id, status, total_amount_minor, currency, seat_count, expires_at) "
        "VALUES ($1::uuid, $2::uuid, $3::uuid, $4, $5, $6, $7, TO_TIMESTAMP($8)) "
        "ON CONFLICT (id) DO UPDATE SET status = EXCLUDED.status, updated_at = NOW()",
        booking.Id().Value(),
        booking.GetUserId().Value(),
        booking.GetShowId().Value(),
        domain::ToString(booking.Status()),
        booking.TotalAmount().AmountMinor(),
        domain::ToString(booking.TotalAmount().GetCurrency()),
        static_cast<int>(booking.Items().size()),
        booking.ExpiresAt().value_or(booking.CreatedAt()).time_since_epoch().count());

    tx->execSqlSync(
        "INSERT INTO messaging.outbox_events (aggregate_type, aggregate_id, event_type, payload) "
        "VALUES ('Booking', $1::uuid, $2, $3::jsonb)",
        booking.Id().Value(),
        "BookingStateChanged",
        std::string("{\"booking_id\":\"") + booking.Id().Value() + "\",\"status\":\"" +
            domain::ToString(booking.Status()) + "\"}");
    return domain::Result<void>::Ok();
}

std::optional<domain::Booking> PgBookingRepository::FindById(
    const domain::BookingId& id) const {
    const auto res = db_->execSqlSync(
        "SELECT id::text, user_id::text, show_id::text, total_amount_minor, "
        "EXTRACT(EPOCH FROM created_at)::bigint AS created_ep "
        "FROM booking.bookings WHERE id = $1::uuid",
        id.Value());
    if (res.empty()) return std::nullopt;
    const auto& r = res[0];
    std::vector<domain::BookingItem> items = {
        domain::BookingItem(domain::SeatId("00000000-0000-0000-0000-000000000000"),
                            "SEAT",
                            domain::Money(r["total_amount_minor"].as<std::int64_t>(),
                                          domain::Currency::INR))};
    return domain::Booking(id,
                           domain::UserId(r["user_id"].as<std::string>()),
                           domain::ShowId(r["show_id"].as<std::string>()),
                           std::move(items),
                           domain::Money(r["total_amount_minor"].as<std::int64_t>(),
                                         domain::Currency::INR),
                           EpochSecondsToUtc(r["created_ep"].as<std::int64_t>()));
}

std::optional<domain::Booking> PgBookingRepository::FindByReservationId(
    const domain::ReservationId& /*reservation_id*/) const {
    return std::nullopt;
}

std::vector<domain::Booking> PgBookingRepository::FindByUser(
    const domain::UserId& user_id) const {
    return FindByUserPaginated(user_id, 20, 0);
}

std::vector<domain::Booking> PgBookingRepository::FindByUserPaginated(
    const domain::UserId& user_id, int limit, int offset) const {
    const auto res = db_->execSqlSync(
        "SELECT id::text, show_id::text, total_amount_minor, "
        "EXTRACT(EPOCH FROM created_at)::bigint AS created_ep "
        "FROM booking.bookings WHERE user_id = $1::uuid "
        "ORDER BY created_at DESC LIMIT $2 OFFSET $3",
        user_id.Value(),
        static_cast<std::int64_t>(limit),
        static_cast<std::int64_t>(offset));
    std::vector<domain::Booking> out;
    out.reserve(res.size());
    for (const auto& r : res) {
        std::vector<domain::BookingItem> items = {
            domain::BookingItem(domain::SeatId("00000000-0000-0000-0000-000000000000"),
                                "SEAT",
                                domain::Money(r["total_amount_minor"].as<std::int64_t>(),
                                              domain::Currency::INR))};
        out.emplace_back(domain::BookingId(r["id"].as<std::string>()),
                         user_id,
                         domain::ShowId(r["show_id"].as<std::string>()),
                         std::move(items),
                         domain::Money(r["total_amount_minor"].as<std::int64_t>(),
                                       domain::Currency::INR),
                         EpochSecondsToUtc(r["created_ep"].as<std::int64_t>()));
    }
    return out;
}

domain::Result<void> PgPaymentRepository::SavePayment(const domain::Payment& payment) {
    const std::string status_str =
        payment.Status() == domain::PaymentStatus::Succeeded ? "SUCCEEDED"
        : (payment.Status() == domain::PaymentStatus::Failed ? "FAILED"
           : (payment.Status() == domain::PaymentStatus::Refunded ? "REFUNDED" : "INITIATED"));
    db_->execSqlSync(
        "INSERT INTO payment.payments (id, booking_id, user_id, amount_minor, currency, status, provider_tx_id) "
        "VALUES ($1::uuid, $2::uuid, $3::uuid, $4, $5, $6, $7) "
        "ON CONFLICT (id) DO UPDATE SET status = EXCLUDED.status, updated_at = NOW()",
        payment.Id().Value(),
        payment.GetBookingId().Value(),
        payment.GetUserId().Value(),
        payment.Amount().AmountMinor(),
        domain::ToString(payment.Amount().GetCurrency()),
        status_str,
        payment.ProviderTxId().value_or(""));
    return domain::Result<void>::Ok();
}

domain::Result<void> PgPaymentRepository::SaveRefund(const domain::Refund& refund) {
    db_->execSqlSync(
        "INSERT INTO payment.refunds (id, payment_id, amount_minor, reason, status) "
        "VALUES ($1::uuid, $2::uuid, $3, $4, 'SUCCEEDED') ON CONFLICT (id) DO NOTHING",
        refund.Id().Value(),
        refund.GetPaymentId().Value(),
        refund.Amount().AmountMinor(),
        refund.Reason());
    return domain::Result<void>::Ok();
}

std::optional<domain::Payment> PgPaymentRepository::FindPaymentById(
    const domain::PaymentId& id) const {
    const auto res = db_->execSqlSync(
        "SELECT id::text, booking_id::text, user_id::text, amount_minor, "
        "EXTRACT(EPOCH FROM created_at)::bigint AS created_ep "
        "FROM payment.payments WHERE id = $1::uuid",
        id.Value());
    if (res.empty()) return std::nullopt;
    const auto& r = res[0];
    return domain::Payment(id,
                           domain::BookingId(r["booking_id"].as<std::string>()),
                           domain::UserId(r["user_id"].as<std::string>()),
                           domain::Money(r["amount_minor"].as<std::int64_t>(), domain::Currency::INR),
                           EpochSecondsToUtc(r["created_ep"].as<std::int64_t>()));
}

std::optional<domain::Payment> PgPaymentRepository::FindPaymentByBookingId(
    const domain::BookingId& booking_id) const {
    const auto res = db_->execSqlSync(
        "SELECT id::text, user_id::text, amount_minor, "
        "EXTRACT(EPOCH FROM created_at)::bigint AS created_ep "
        "FROM payment.payments WHERE booking_id = $1::uuid",
        booking_id.Value());
    if (res.empty()) return std::nullopt;
    const auto& r = res[0];
    return domain::Payment(domain::PaymentId(r["id"].as<std::string>()),
                           booking_id,
                           domain::UserId(r["user_id"].as<std::string>()),
                           domain::Money(r["amount_minor"].as<std::int64_t>(), domain::Currency::INR),
                           EpochSecondsToUtc(r["created_ep"].as<std::int64_t>()));
}

}  // namespace seatwise::infra::pg
