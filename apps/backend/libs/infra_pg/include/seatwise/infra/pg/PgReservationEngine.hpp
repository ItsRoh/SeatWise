#pragma once

#include <drogon/orm/DbClient.h>

#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "seatwise/domain/Types.hpp"

namespace seatwise::infra::pg {

struct AtomicReserveCommand {
    std::string idempotency_key;
    std::string show_id;
    std::string user_id;
    std::string booking_id;
    std::string reservation_id;
    std::vector<std::string> seat_ids;
    std::chrono::seconds hold_ttl{300};  // 5 minutes default
};

struct ReservedSeatResult {
    std::string seat_id;
    std::string seat_label;
    std::int64_t price_minor{0};
    std::string currency;
};

struct AtomicReserveResult {
    std::string booking_id;
    std::string reservation_id;
    std::string expires_at_iso;
    std::int64_t total_amount_minor{0};
    std::string currency;
    std::vector<ReservedSeatResult> items;
    bool replayed_from_idempotency{false};
};

class PgSeatReservationEngine {
  public:
    explicit PgSeatReservationEngine(drogon::orm::DbClientPtr db) : db_(std::move(db)) {}

    // Atomically reserves 1..10 seats in canonical sorted order inside a single ACID transaction.
    // Rolls back completely if any seat is unavailable. Enforces Idempotency-Key.
    domain::Result<AtomicReserveResult> ReserveSeatsAtomic(const AtomicReserveCommand& cmd);

    // Explicit business rule: a hold may be extended once by up to 120s while still active.
    domain::Result<std::string> ExtendReservation(const std::string& reservation_id,
                                                  const std::string& user_id,
                                                  std::chrono::seconds extra_ttl = std::chrono::seconds(120));

    // Atomically confirms HELD seats -> BOOKED and reservation/booking -> CONFIRMED.
    domain::Result<void> ConfirmReservation(const std::string& reservation_id,
                                            const std::string& booking_id);

  private:
    drogon::orm::DbClientPtr db_;
};

class PgExpirationSweeper {
  public:
    explicit PgExpirationSweeper(drogon::orm::DbClientPtr db) : db_(std::move(db)) {}

    // Releases expired HELD/RESERVED seats (never CONFIRMED/BOOKED) using FOR UPDATE SKIP LOCKED.
    // Returns number of seats released in this batch.
    std::size_t SweepExpiredBatch(int batch_size = 200);

  private:
    drogon::orm::DbClientPtr db_;
};

}  // namespace seatwise::infra::pg
