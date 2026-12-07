#pragma once

#include <atomic>
#include <chrono>
#include <memory>
#include <thread>

#include "seatwise/common/Logger.hpp"
#include "seatwise/infra/pg/PgReservationEngine.hpp"
#include "seatwise/infra/redis/RedisSeatCache.hpp"

namespace seatwise::workers {

class ExpirationWorker {
  public:
    ExpirationWorker(std::shared_ptr<infra::pg::PgExpirationSweeper> sweeper,
                     std::shared_ptr<infra::redis::ISeatCache> cache,
                     std::chrono::seconds interval = std::chrono::seconds(5))
        : sweeper_(std::move(sweeper)), cache_(std::move(cache)), interval_(interval) {}

    ~ExpirationWorker() { Stop(); }

    void Start() {
        if (running_.exchange(true)) return;
        worker_ = std::thread([this]() { RunLoop(); });
    }

    void Stop() {
        if (!running_.exchange(false)) return;
        if (worker_.joinable()) {
            worker_.join();
        }
    }

  private:
    void RunLoop() {
        while (running_.load()) {
            try {
                const std::size_t released = sweeper_->SweepExpiredBatch(200);
                if (released > 0) {
                    common::StructuredLogger::Log(
                        "info", "expiration-worker", "Released expired seat holds",
                        {{"released_seats", released}});
                }
            } catch (const std::exception& ex) {
                common::StructuredLogger::Log(
                    "error", "expiration-worker", "Sweep cycle failed",
                    {{"error", ex.what()}});
            }
            std::this_thread::sleep_for(interval_);
        }
    }

    std::shared_ptr<infra::pg::PgExpirationSweeper> sweeper_;
    std::shared_ptr<infra::redis::ISeatCache> cache_;
    std::chrono::seconds interval_;
    std::atomic<bool> running_{false};
    std::thread worker_;
};

}  // namespace seatwise::workers
