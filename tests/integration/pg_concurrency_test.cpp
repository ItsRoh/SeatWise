#include <drogon/drogon.h>
#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <latch>
#include <thread>
#include <vector>

#include "seatwise/infra/pg/PgReservationEngine.hpp"

namespace {

using namespace seatwise::infra::pg;

TEST(PgConcurrencyTest, ThousandConcurrentUsersSingleSeatOnlyOneSucceeds) {
    const char* conn_str = std::getenv("SEATWISE_PG_CONN");
    if (conn_str == nullptr || conn_str[0] == '\0') {
        GTEST_SKIP() << "SEATWISE_PG_CONN not set; skipping live PostgreSQL concurrency test.";
    }

    auto db = drogon::orm::DbClient::newPgClient(conn_str, 32);
    PgSeatReservationEngine engine(db);
    PgExpirationSweeper sweeper(db);

    const std::string show_id = "ffffffff-ffff-ffff-ffff-ffffffffffff";
    const std::string seat_id = "11111111-1111-1111-1111-111111111101";

    // Reset seat state to AVAILABLE before stress run
    db->execSqlSync(
        "UPDATE inventory.show_seats SET status = 'AVAILABLE', reservation_id = NULL, reserved_until = NULL "
        "WHERE show_id = $1::uuid AND seat_id = $2::uuid",
        show_id,
        seat_id);

    constexpr int kThreads = 1000;
    std::latch start_gate(kThreads);
    std::atomic<int> successes{0};
    std::atomic<int> conflicts{0};
    std::atomic<int> errors{0};

    const auto t0 = std::chrono::steady_clock::now();
    std::vector<std::thread> workers;
    workers.reserve(kThreads);
    for (int i = 0; i < kThreads; ++i) {
        workers.emplace_back([&, i]() {
            start_gate.arrive_and_wait();
            AtomicReserveCommand cmd;
            cmd.idempotency_key = "conc-k-" + std::to_string(i);
            cmd.show_id = show_id;
            cmd.user_id = "bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbb";
            cmd.booking_id = "00000000-0000-0000-0000-" + std::to_string(100000000000LL + i);
            cmd.reservation_id = "10000000-0000-0000-0000-" + std::to_string(100000000000LL + i);
            cmd.seat_ids = {seat_id};

            const auto res = engine.ReserveSeatsAtomic(cmd);
            if (res.IsOk()) {
                ++successes;
            } else if (res.Error().code == seatwise::domain::ErrorCode::SeatUnavailable ||
                       res.Error().code == seatwise::domain::ErrorCode::Conflict) {
                ++conflicts;
            } else {
                ++errors;
            }
        });
    }
    for (auto& w : workers) w.join();
    const auto elapsed_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0)
            .count();

    std::cout << "[PG 1000-Thread Stress] successes=" << successes.load()
              << " conflicts=" << conflicts.load() << " errors=" << errors.load()
              << " elapsed_ms=" << elapsed_ms << '\n';

    EXPECT_EQ(successes.load(), 1);
    EXPECT_EQ(errors.load(), 0);
}

}  // namespace
