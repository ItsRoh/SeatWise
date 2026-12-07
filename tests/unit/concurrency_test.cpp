#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <iostream>
#include <latch>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

#include "seatwise/domain/InMemoryRepositories.hpp"
#include "seatwise/domain/Services.hpp"

namespace {

using namespace seatwise::domain;

// Thread-safe atomic seat store simulating PostgreSQL row-level locks in canonical order
// with full transaction rollback on partial multi-seat failure.
class ThreadSafeSeatStore {
  public:
    explicit ThreadSafeSeatStore(std::vector<ShowSeat> initial_seats) {
        for (auto& s : initial_seats) {
            const std::string key = s.GetSeatId().Value();
            rows_.emplace(key, Row{std::move(s), std::make_unique<std::mutex>()});
        }
    }

    Result<Reservation> ReserveAtomic(const ReservationId& res_id,
                                      const ShowId& show_id,
                                      const UserId& user_id,
                                      std::vector<SeatId> seat_ids,
                                      UtcTimePoint now,
                                      std::chrono::seconds ttl = std::chrono::seconds(300)) {
        if (seat_ids.empty() || seat_ids.size() > 10) {
            return Result<Reservation>::Err({ErrorCode::ValidationError, "Invalid seat count"});
        }
        std::set<SeatId> uniq(seat_ids.begin(), seat_ids.end());
        std::vector<SeatId> sorted(uniq.begin(), uniq.end());

        // Acquire row locks in canonical ascending seat_id order (deadlock-free)
        std::vector<std::unique_lock<std::mutex>> locks;
        locks.reserve(sorted.size());
        for (const auto& sid : sorted) {
            auto it = rows_.find(sid.Value());
            if (it == rows_.end()) {
                return Result<Reservation>::Err({ErrorCode::NotFound, "Seat not found"});
            }
            locks.emplace_back(*it->second.mtx);
        }

        // Snapshot before mutation for atomic rollback
        std::vector<std::pair<Row*, ShowSeat>> snapshot;
        snapshot.reserve(sorted.size());
        const auto expires_at = now + ttl;

        for (const auto& sid : sorted) {
            Row& row = rows_.at(sid.Value());
            snapshot.emplace_back(&row, row.seat);
            if (row.seat.Hold(res_id, now, expires_at).IsErr()) {
                // Rollback all previously mutated seats in this transaction
                for (auto& [ptr, prev] : snapshot) {
                    ptr->seat = prev;
                }
                return Result<Reservation>::Err(
                    {ErrorCode::SeatUnavailable, "Seat unavailable; rolled back"});
            }
        }

        return Result<Reservation>::Ok(
            Reservation(res_id, show_id, user_id, sorted, now, expires_at));
    }

    Result<void> Confirm(const ReservationId& res_id,
                         const std::vector<SeatId>& sorted_seats,
                         UtcTimePoint now) {
        std::vector<std::unique_lock<std::mutex>> locks;
        for (const auto& sid : sorted_seats) {
            locks.emplace_back(*rows_.at(sid.Value()).mtx);
        }
        for (const auto& sid : sorted_seats) {
            auto res = rows_.at(sid.Value()).seat.ConfirmBooking(res_id, now);
            if (res.IsErr()) return res;
        }
        return Result<void>::Ok();
    }

    std::size_t SweepExpired(UtcTimePoint now) {
        std::size_t released = 0;
        for (auto& [_, row] : rows_) {
            std::lock_guard<std::mutex> lk(*row.mtx);
            if (row.seat.Status() == ShowSeatStatus::Held && row.seat.HeldUntil().has_value() &&
                *row.seat.HeldUntil() <= now) {
                row.seat.Release();
                ++released;
            }
        }
        return released;
    }

    ShowSeat GetSeat(const SeatId& sid) {
        auto& row = rows_.at(sid.Value());
        std::lock_guard<std::mutex> lk(*row.mtx);
        return row.seat;
    }

  private:
    struct Row {
        ShowSeat seat;
        std::unique_ptr<std::mutex> mtx;
    };
    std::map<std::string, Row> rows_;
};

TEST(ConcurrencyStressTest, ThousandThreadsCompeteForSameSeatExactlyOneWins) {
    const ShowId show_id("sh-1");
    const SeatId target_seat("s-1");
    std::vector<ShowSeat> seats = {
        ShowSeat(ShowSeatId("ss-1"), show_id, target_seat, SeatTier::Vip, "A-1", 1.5,
                 Money(10000, Currency::INR)),
    };
    ThreadSafeSeatStore store(std::move(seats));

    constexpr int kThreads = 1000;
    std::latch start_gate(kThreads);
    std::atomic<int> successes{0};
    std::atomic<int> conflicts{0};
    std::string winning_res_id;
    std::mutex winner_mtx;

    const auto now = UtcTimePoint(std::chrono::seconds(1'700'000'000));
    const auto t0 = std::chrono::steady_clock::now();

    std::vector<std::thread> threads;
    threads.reserve(kThreads);
    for (int i = 0; i < kThreads; ++i) {
        threads.emplace_back([&, i]() {
            start_gate.arrive_and_wait();
            const std::string rid = "res-" + std::to_string(i);
            const auto res = store.ReserveAtomic(
                ReservationId(rid), show_id, UserId("u-" + std::to_string(i)), {target_seat}, now);
            if (res.IsOk()) {
                ++successes;
                std::lock_guard<std::mutex> lk(winner_mtx);
                winning_res_id = rid;
            } else {
                ++conflicts;
            }
        });
    }
    for (auto& t : threads) t.join();

    const auto elapsed_us =
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0)
            .count();
    const double throughput =
        (elapsed_us > 0) ? (static_cast<double>(kThreads) * 1e6 / static_cast<double>(elapsed_us))
                         : 0.0;

    std::cout << "[1000-Thread Single Seat] successes=" << successes.load()
              << " conflicts=" << conflicts.load()
              << " elapsed_ms=" << (static_cast<double>(elapsed_us) / 1000.0)
              << " throughput_req_per_sec=" << throughput << '\n';

    EXPECT_EQ(successes.load(), 1);
    EXPECT_EQ(conflicts.load(), kThreads - 1);
    EXPECT_EQ(store.GetSeat(target_seat).Status(), ShowSeatStatus::Held);
    EXPECT_EQ(store.GetSeat(target_seat).HeldByReservation(), ReservationId(winning_res_id));

    // Confirm winner and verify sweeper never releases confirmed seats
    ASSERT_TRUE(store.Confirm(ReservationId(winning_res_id), {target_seat}, now).IsOk());
    EXPECT_EQ(store.SweepExpired(now + std::chrono::seconds(600)), 0u);
    EXPECT_EQ(store.GetSeat(target_seat).Status(), ShowSeatStatus::Booked);
}

TEST(ConcurrencyStressTest, MultiSeatRollbackLeavesZeroPartialHoldsAndSupportsExpiryRebooking) {
    const ShowId show_id("sh-1");
    const SeatId s1("s-1"), s2("s-2"), s3("s-3");
    std::vector<ShowSeat> seats = {
        ShowSeat(ShowSeatId("ss-1"), show_id, s1, SeatTier::Vip, "A-1", 1.5,
                 Money(10000, Currency::INR)),
        ShowSeat(ShowSeatId("ss-2"), show_id, s2, SeatTier::Vip, "A-2", 1.5,
                 Money(10000, Currency::INR)),
        ShowSeat(ShowSeatId("ss-3"), show_id, s3, SeatTier::Regular, "B-1", 1.0,
                 Money(10000, Currency::INR)),
    };
    ThreadSafeSeatStore store(std::move(seats));

    const auto now = UtcTimePoint(std::chrono::seconds(1'700'000'000));
    // Hold s2 alone
    ASSERT_TRUE(
        store.ReserveAtomic(ReservationId("r-hold-s2"), show_id, UserId("u-1"), {s2}, now).IsOk());

    // Multi-seat [s1, s2, s3] must fail and roll back s1 completely
    auto partial = store.ReserveAtomic(
        ReservationId("r-multi"), show_id, UserId("u-2"), {s1, s2, s3}, now);
    ASSERT_TRUE(partial.IsErr());
    EXPECT_EQ(store.GetSeat(s1).Status(), ShowSeatStatus::Available);
    EXPECT_EQ(store.GetSeat(s3).Status(), ShowSeatStatus::Available);

    // Advance past 5m TTL -> sweeper releases s2 -> multi-seat [s1, s2, s3] succeeds
    EXPECT_EQ(store.SweepExpired(now + std::chrono::seconds(301)), 1u);
    EXPECT_EQ(store.GetSeat(s2).Status(), ShowSeatStatus::Available);

    auto retry = store.ReserveAtomic(ReservationId("r-multi-2"),
                                     show_id,
                                     UserId("u-2"),
                                     {s3, s1, s2},
                                     now + std::chrono::seconds(301));
    EXPECT_TRUE(retry.IsOk());
}

}  // namespace
