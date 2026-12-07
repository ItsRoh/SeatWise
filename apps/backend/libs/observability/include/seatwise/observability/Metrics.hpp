#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <sstream>
#include <string>

namespace seatwise::observability {

// Thread-safe Prometheus text-format metrics registry.
class MetricsRegistry {
  public:
    void IncHttpRequest(const std::string& route, int status_code) {
        std::lock_guard<std::mutex> lk(mtx_);
        ++http_requests_[{route, status_code}];
        if (status_code >= 400) {
            ++http_errors_[{route, status_code}];
        }
    }

    void ObserveHttpLatencyMs(double ms) {
        std::lock_guard<std::mutex> lk(mtx_);
        latency_sum_seconds_ += ms / 1000.0;
        ++latency_count_;
        if (ms <= 10.0) ++latency_le_10ms_;
        if (ms <= 50.0) ++latency_le_50ms_;
        if (ms <= 200.0) ++latency_le_200ms_;
        if (ms <= 1000.0) ++latency_le_1000ms_;
    }

    void IncBookingOutcome(const std::string& outcome) {
        std::lock_guard<std::mutex> lk(mtx_);
        ++bookings_[outcome];
    }

    void IncPaymentOutcome(const std::string& outcome) {
        std::lock_guard<std::mutex> lk(mtx_);
        ++payments_[outcome];
    }

    void IncSeatReservationConflict() { seat_conflicts_.fetch_add(1, std::memory_order_relaxed); }
    void IncReservationExpiry(std::uint64_t count = 1) {
        reservation_expiries_.fetch_add(count, std::memory_order_relaxed);
    }

    void RecordRedisCache(bool hit) {
        if (hit) redis_hits_.fetch_add(1, std::memory_order_relaxed);
        else redis_misses_.fetch_add(1, std::memory_order_relaxed);
    }

    void SetKafkaConsumerLag(std::int64_t lag) {
        kafka_consumer_lag_.store(lag, std::memory_order_relaxed);
    }

    void SetDbPoolUsage(std::int64_t active, std::int64_t max_conns) {
        db_pool_active_.store(active, std::memory_order_relaxed);
        db_pool_max_.store(max_conns, std::memory_order_relaxed);
    }

    [[nodiscard]] std::string RenderPrometheus() const {
        std::lock_guard<std::mutex> lk(mtx_);
        std::ostringstream out;

        out << "# TYPE seatwise_http_requests_total counter\n";
        for (const auto& [k, v] : http_requests_) {
            out << "seatwise_http_requests_total{route=\"" << k.first << "\",status=\""
                << k.second << "\"} " << v << "\n";
        }

        out << "# TYPE seatwise_http_errors_total counter\n";
        for (const auto& [k, v] : http_errors_) {
            out << "seatwise_http_errors_total{route=\"" << k.first << "\",status=\"" << k.second
                << "\"} " << v << "\n";
        }

        out << "# TYPE seatwise_http_request_duration_seconds histogram\n"
            << "seatwise_http_request_duration_seconds_bucket{le=\"0.01\"} " << latency_le_10ms_
            << "\n"
            << "seatwise_http_request_duration_seconds_bucket{le=\"0.05\"} " << latency_le_50ms_
            << "\n"
            << "seatwise_http_request_duration_seconds_bucket{le=\"0.2\"} " << latency_le_200ms_
            << "\n"
            << "seatwise_http_request_duration_seconds_bucket{le=\"1.0\"} " << latency_le_1000ms_
            << "\n"
            << "seatwise_http_request_duration_seconds_bucket{le=\"+Inf\"} " << latency_count_
            << "\n"
            << "seatwise_http_request_duration_seconds_sum " << latency_sum_seconds_ << "\n"
            << "seatwise_http_request_duration_seconds_count " << latency_count_ << "\n";

        out << "# TYPE seatwise_bookings_total counter\n";
        for (const auto& [outcome, v] : bookings_) {
            out << "seatwise_bookings_total{outcome=\"" << outcome << "\"} " << v << "\n";
        }

        out << "# TYPE seatwise_payments_total counter\n";
        for (const auto& [outcome, v] : payments_) {
            out << "seatwise_payments_total{outcome=\"" << outcome << "\"} " << v << "\n";
        }

        out << "# TYPE seatwise_seat_reservation_conflicts_total counter\n"
            << "seatwise_seat_reservation_conflicts_total " << seat_conflicts_.load() << "\n"
            << "# TYPE seatwise_reservation_expiries_total counter\n"
            << "seatwise_reservation_expiries_total " << reservation_expiries_.load() << "\n"
            << "# TYPE seatwise_redis_cache_requests_total counter\n"
            << "seatwise_redis_cache_requests_total{result=\"hit\"} " << redis_hits_.load() << "\n"
            << "seatwise_redis_cache_requests_total{result=\"miss\"} " << redis_misses_.load()
            << "\n"
            << "# TYPE seatwise_kafka_consumer_lag gauge\n"
            << "seatwise_kafka_consumer_lag " << kafka_consumer_lag_.load() << "\n"
            << "# TYPE seatwise_db_pool_active_connections gauge\n"
            << "seatwise_db_pool_active_connections " << db_pool_active_.load() << "\n"
            << "# TYPE seatwise_db_pool_max_connections gauge\n"
            << "seatwise_db_pool_max_connections " << db_pool_max_.load() << "\n";

        return out.str();
    }

  private:
    mutable std::mutex mtx_;
    std::map<std::pair<std::string, int>, std::uint64_t> http_requests_;
    std::map<std::pair<std::string, int>, std::uint64_t> http_errors_;
    std::map<std::string, std::uint64_t> bookings_;
    std::map<std::string, std::uint64_t> payments_;

    double latency_sum_seconds_{0.0};
    std::uint64_t latency_count_{0};
    std::uint64_t latency_le_10ms_{0};
    std::uint64_t latency_le_50ms_{0};
    std::uint64_t latency_le_200ms_{0};
    std::uint64_t latency_le_1000ms_{0};

    std::atomic<std::uint64_t> seat_conflicts_{0};
    std::atomic<std::uint64_t> reservation_expiries_{0};
    std::atomic<std::uint64_t> redis_hits_{0};
    std::atomic<std::uint64_t> redis_misses_{0};
    std::atomic<std::int64_t> kafka_consumer_lag_{0};
    std::atomic<std::int64_t> db_pool_active_{0};
    std::atomic<std::int64_t> db_pool_max_{8};
};

}  // namespace seatwise::observability
