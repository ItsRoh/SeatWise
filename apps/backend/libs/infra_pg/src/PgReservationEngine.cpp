#include "seatwise/infra/pg/PgReservationEngine.hpp"

#include <algorithm>
#include <nlohmann/json.hpp>
#include <set>

#include "seatwise/auth/Crypto.hpp"

namespace seatwise::infra::pg {
namespace {

std::string CanonicalRequestHash(const AtomicReserveCommand& cmd,
                                 const std::vector<std::string>& sorted_seats) {
    nlohmann::json j = {
        {"show_id", cmd.show_id},
        {"user_id", cmd.user_id},
        {"seat_ids", sorted_seats},
    };
    const auto digest = auth::Sha256(j.dump());
    return auth::HexEncode(digest.data(), digest.size());
}

}  // namespace

domain::Result<AtomicReserveResult> PgSeatReservationEngine::ReserveSeatsAtomic(
    const AtomicReserveCommand& cmd) {
    if (cmd.seat_ids.empty() || cmd.seat_ids.size() > 10) {
        return domain::Result<AtomicReserveResult>::Err(
            {domain::ErrorCode::ValidationError, "Must reserve between 1 and 10 seats"});
    }
    if (cmd.idempotency_key.empty()) {
        return domain::Result<AtomicReserveResult>::Err(
            {domain::ErrorCode::ValidationError, "Idempotency-Key is required"});
    }

    // Canonical deterministic ordering prevents deadlocks across overlapping multi-seat requests.
    std::set<std::string> unique_seats(cmd.seat_ids.begin(), cmd.seat_ids.end());
    std::vector<std::string> sorted_seats(unique_seats.begin(), unique_seats.end());
    const std::string req_hash = CanonicalRequestHash(cmd, sorted_seats);

    auto tx = db_->newTransaction();
    try {
        tx->execSqlSync("SET LOCAL lock_timeout = '2000ms'");

        // 1. Idempotency check inside transaction
        const auto idem_insert = tx->execSqlSync(
            "INSERT INTO messaging.idempotency_keys (idempotency_key, scope, request_hash, status) "
            "VALUES ($1, 'RESERVE_SEATS', $2, 'IN_PROGRESS') "
            "ON CONFLICT (idempotency_key, scope) DO NOTHING RETURNING idempotency_key",
            cmd.idempotency_key,
            req_hash);

        if (idem_insert.empty()) {
            const auto existing = tx->execSqlSync(
                "SELECT request_hash, status, response_body::text "
                "FROM messaging.idempotency_keys "
                "WHERE idempotency_key = $1 AND scope = 'RESERVE_SEATS'",
                cmd.idempotency_key);
            if (!existing.empty()) {
                if (existing[0]["request_hash"].as<std::string>() != req_hash) {
                    tx->rollback();
                    return domain::Result<AtomicReserveResult>::Err(
                        {domain::ErrorCode::Conflict,
                         "Idempotency-Key reused with different payload"});
                }
                if (existing[0]["status"].as<std::string>() == "COMPLETED") {
                    const auto body =
                        nlohmann::json::parse(existing[0]["response_body"].as<std::string>());
                    AtomicReserveResult replayed;
                    replayed.booking_id = body.at("booking_id").get<std::string>();
                    replayed.reservation_id = body.at("reservation_id").get<std::string>();
                    replayed.expires_at_iso = body.at("expires_at_iso").get<std::string>();
                    replayed.total_amount_minor = body.at("total_amount_minor").get<std::int64_t>();
                    replayed.currency = body.at("currency").get<std::string>();
                    replayed.replayed_from_idempotency = true;
                    return domain::Result<AtomicReserveResult>::Ok(std::move(replayed));
                }
            }
            tx->rollback();
            return domain::Result<AtomicReserveResult>::Err(
                {domain::ErrorCode::Conflict, "Concurrent duplicate request in progress"});
        }

        // 2. Create reservation record first (FK target for show_seats.reservation_id)
        const auto res_row = tx->execSqlSync(
            "INSERT INTO inventory.reservations (id, show_id, user_id, seat_count, status, expires_at) "
            "VALUES ($1::uuid, $2::uuid, $3::uuid, $4, 'ACTIVE', NOW() + ($5 || ' seconds')::interval) "
            "RETURNING TO_CHAR(expires_at AT TIME ZONE 'UTC', 'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS exp_iso",
            cmd.reservation_id,
            cmd.show_id,
            cmd.user_id,
            static_cast<int>(sorted_seats.size()),
            std::to_string(cmd.hold_ttl.count()));
        const std::string expires_iso = res_row[0]["exp_iso"].as<std::string>();

        // 3. Conditional atomic update per seat in deterministic sorted order.
        //    If ANY seat fails to update (already HELD & unexpired, or BOOKED), roll back ALL.
        AtomicReserveResult result;
        result.booking_id = cmd.booking_id;
        result.reservation_id = cmd.reservation_id;
        result.expires_at_iso = expires_iso;

        for (const auto& seat_id : sorted_seats) {
            const auto updated = tx->execSqlSync(
                "UPDATE inventory.show_seats "
                "SET status = 'RESERVED', "
                "    reservation_id = $1::uuid, "
                "    reserved_until = NOW() + ($2 || ' seconds')::interval, "
                "    version = version + 1, "
                "    updated_at = NOW() "
                "WHERE show_id = $3::uuid "
                "  AND seat_id = $4::uuid "
                "  AND (status = 'AVAILABLE' OR (status = 'RESERVED' AND reserved_until <= NOW())) "
                "RETURNING row_label || '-' || seat_number::text AS label, price_minor, currency",
                cmd.reservation_id,
                std::to_string(cmd.hold_ttl.count()),
                cmd.show_id,
                seat_id);

            if (updated.empty()) {
                tx->rollback();
                return domain::Result<AtomicReserveResult>::Err(
                    {domain::ErrorCode::SeatUnavailable,
                     "Seat " + seat_id + " is unavailable; entire reservation rolled back"});
            }

            const std::int64_t price = updated[0]["price_minor"].as<std::int64_t>();
            const std::string currency = updated[0]["currency"].as<std::string>();
            result.currency = currency;
            result.total_amount_minor += price;
            result.items.push_back(ReservedSeatResult{
                seat_id, updated[0]["label"].as<std::string>(), price, currency});
        }

        // 4. Create booking & booking_items atomically
        tx->execSqlSync(
            "INSERT INTO booking.bookings "
            "(id, user_id, show_id, reservation_id, status, total_amount_minor, currency, seat_count, expires_at) "
            "VALUES ($1::uuid, $2::uuid, $3::uuid, $4::uuid, 'HELD', $5, $6, $7, NOW() + ($8 || ' seconds')::interval)",
            cmd.booking_id,
            cmd.user_id,
            cmd.show_id,
            cmd.reservation_id,
            result.total_amount_minor,
            result.currency,
            static_cast<int>(result.items.size()),
            std::to_string(cmd.hold_ttl.count()));

        for (const auto& item : result.items) {
            tx->execSqlSync(
                "INSERT INTO booking.booking_items (booking_id, seat_id, seat_label, price_minor) "
                "VALUES ($1::uuid, $2::uuid, $3, $4)",
                cmd.booking_id,
                item.seat_id,
                item.seat_label,
                item.price_minor);
        }

        // 5. Write transactional outbox event & complete idempotency record
        const nlohmann::json outbox_payload = {
            {"booking_id", result.booking_id},
            {"reservation_id", result.reservation_id},
            {"show_id", cmd.show_id},
            {"user_id", cmd.user_id},
            {"seat_count", result.items.size()},
            {"expires_at_iso", result.expires_at_iso},
            {"total_amount_minor", result.total_amount_minor},
            {"currency", result.currency},
        };

        tx->execSqlSync(
            "INSERT INTO messaging.outbox_events (aggregate_type, aggregate_id, event_type, payload) "
            "VALUES ('Reservation', $1::uuid, 'SeatsHeld', $2::jsonb)",
            cmd.reservation_id,
            outbox_payload.dump());

        tx->execSqlSync(
            "UPDATE messaging.idempotency_keys "
            "SET status = 'COMPLETED', response_code = 201, response_body = $1::jsonb "
            "WHERE idempotency_key = $2 AND scope = 'RESERVE_SEATS'",
            outbox_payload.dump(),
            cmd.idempotency_key);

        return domain::Result<AtomicReserveResult>::Ok(std::move(result));
    } catch (const drogon::orm::DrogonDbException& ex) {
        tx->rollback();
        return domain::Result<AtomicReserveResult>::Err(
            {domain::ErrorCode::Conflict, ex.base().what()});
    }
}

domain::Result<std::string> PgSeatReservationEngine::ExtendReservation(
    const std::string& reservation_id,
    const std::string& user_id,
    std::chrono::seconds extra_ttl) {
    if (extra_ttl.count() <= 0 || extra_ttl.count() > 120) {
        return domain::Result<std::string>::Err(
            {domain::ErrorCode::ValidationError, "Extension must be between 1 and 120 seconds"});
    }

    auto tx = db_->newTransaction();
    const auto updated = tx->execSqlSync(
        "UPDATE inventory.reservations "
        "SET expires_at = expires_at + ($1 || ' seconds')::interval, updated_at = NOW() "
        "WHERE id = $2::uuid AND user_id = $3::uuid AND status = 'ACTIVE' AND expires_at > NOW() "
        "RETURNING TO_CHAR(expires_at AT TIME ZONE 'UTC', 'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS exp_iso",
        std::to_string(extra_ttl.count()),
        reservation_id,
        user_id);
    if (updated.empty()) {
        tx->rollback();
        return domain::Result<std::string>::Err(
            {domain::ErrorCode::ReservationExpired, "Reservation is not active or already expired"});
    }

    tx->execSqlSync(
        "UPDATE inventory.show_seats "
        "SET reserved_until = reserved_until + ($1 || ' seconds')::interval, updated_at = NOW() "
        "WHERE reservation_id = $2::uuid AND status = 'RESERVED'",
        std::to_string(extra_ttl.count()),
        reservation_id);

    return domain::Result<std::string>::Ok(updated[0]["exp_iso"].as<std::string>());
}

domain::Result<void> PgSeatReservationEngine::ConfirmReservation(
    const std::string& reservation_id, const std::string& booking_id) {
    auto tx = db_->newTransaction();
    const auto res_upd = tx->execSqlSync(
        "UPDATE inventory.reservations SET status = 'CONFIRMED', updated_at = NOW() "
        "WHERE id = $1::uuid AND status = 'ACTIVE' AND expires_at > NOW() RETURNING id",
        reservation_id);
    if (res_upd.empty()) {
        tx->rollback();
        return domain::Result<void>::Err(
            {domain::ErrorCode::ReservationExpired, "Hold expired before confirmation"});
    }

    tx->execSqlSync(
        "UPDATE inventory.show_seats SET status = 'BOOKED', reserved_until = NULL, "
        "version = version + 1, updated_at = NOW() "
        "WHERE reservation_id = $1::uuid AND status = 'RESERVED'",
        reservation_id);

    tx->execSqlSync(
        "UPDATE booking.bookings SET status = 'CONFIRMED', confirmed_at = NOW(), updated_at = NOW() "
        "WHERE id = $1::uuid AND status IN ('HELD', 'PAYMENT_PENDING')",
        booking_id);

    tx->execSqlSync(
        "INSERT INTO messaging.outbox_events (aggregate_type, aggregate_id, event_type, payload) "
        "VALUES ('Booking', $1::uuid, 'BookingConfirmed', $2::jsonb)",
        booking_id,
        nlohmann::json({{"booking_id", booking_id}, {"reservation_id", reservation_id}}).dump());

    return domain::Result<void>::Ok();
}

std::size_t PgExpirationSweeper::SweepExpiredBatch(int batch_size) {
    auto tx = db_->newTransaction();
    // Lock only expired ACTIVE reservations without blocking other workers
    const auto expired_res = tx->execSqlSync(
        "SELECT id::text, show_id::text "
        "FROM inventory.reservations "
        "WHERE status = 'ACTIVE' AND expires_at <= NOW() "
        "ORDER BY expires_at ASC LIMIT $1 FOR UPDATE SKIP LOCKED",
        static_cast<std::int64_t>(batch_size));

    std::size_t released_seats = 0;
    for (const auto& row : expired_res) {
        const std::string res_id = row["id"].as<std::string>();
        const std::string show_id = row["show_id"].as<std::string>();

        // Never release BOOKED seats; only release RESERVED seats tied to this expired reservation
        const auto rel = tx->execSqlSync(
            "UPDATE inventory.show_seats "
            "SET status = 'AVAILABLE', reservation_id = NULL, reserved_until = NULL, "
            "    version = version + 1, updated_at = NOW() "
            "WHERE reservation_id = $1::uuid AND status = 'RESERVED' RETURNING id",
            res_id);
        released_seats += rel.size();

        tx->execSqlSync(
            "UPDATE inventory.reservations SET status = 'EXPIRED', updated_at = NOW() "
            "WHERE id = $1::uuid",
            res_id);

        tx->execSqlSync(
            "UPDATE booking.bookings SET status = 'EXPIRED', updated_at = NOW() "
            "WHERE reservation_id = $1::uuid AND status IN ('CREATED', 'HELD', 'PAYMENT_PENDING', 'PAYMENT_FAILED')",
            res_id);

        if (!rel.empty()) {
            tx->execSqlSync(
                "INSERT INTO messaging.outbox_events (aggregate_type, aggregate_id, event_type, payload) "
                "VALUES ('Reservation', $1::uuid, 'SeatsReleased', $2::jsonb)",
                res_id,
                nlohmann::json({{"show_id", show_id}, {"released_count", rel.size()}}).dump());
        }
    }
    return released_seats;
}

}  // namespace seatwise::infra::pg
