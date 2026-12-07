#include "seatwise/infra/redis/RedisSeatCache.hpp"

#include <chrono>
#include <future>

namespace seatwise::infra::redis {

std::optional<std::string> RedisSeatCache::GetSeatMapJson(const std::string& show_id) const {
    if (!redis_) return std::nullopt;
    try {
        auto promise = std::make_shared<std::promise<std::optional<std::string>>>();
        auto future = promise->get_future();
        const std::string key = "seatmap:" + show_id;
        redis_->execCommandAsync(
            [promise](const drogon::nosql::RedisResult& res) {
                if (res.type() == drogon::nosql::RedisResultType::kString) {
                    promise->set_value(res.asString());
                } else {
                    promise->set_value(std::nullopt);
                }
            },
            [promise](const std::exception&) { promise->set_value(std::nullopt); },
            "GET %s",
            key.c_str());

        if (future.wait_for(std::chrono::milliseconds(150)) != std::future_status::ready) {
            return std::nullopt;
        }
        return future.get();
    } catch (...) {
        return std::nullopt;
    }
}

void RedisSeatCache::PutSeatMapJson(const std::string& show_id,
                                    const std::string& json_payload,
                                    int ttl_seconds) {
    if (!redis_) return;
    try {
        const std::string key = "seatmap:" + show_id;
        redis_->execCommandAsync(
            [](const drogon::nosql::RedisResult&) {},
            [](const std::exception&) {},
            "SETEX %s %d %s",
            key.c_str(),
            ttl_seconds,
            json_payload.c_str());
    } catch (...) {
        // Cache write failure is non-fatal; PostgreSQL remains authoritative.
    }
}

void RedisSeatCache::InvalidateAndPublish(const std::string& show_id,
                                          const std::string& event_payload) {
    if (!redis_) return;
    try {
        const std::string key = "seatmap:" + show_id;
        const std::string channel = "show_updates:" + show_id;
        redis_->execCommandAsync(
            [](const drogon::nosql::RedisResult&) {},
            [](const std::exception&) {},
            "DEL %s",
            key.c_str());
        redis_->execCommandAsync(
            [](const drogon::nosql::RedisResult&) {},
            [](const std::exception&) {},
            "PUBLISH %s %s",
            channel.c_str(),
            event_payload.c_str());
    } catch (...) {
        // Non-fatal on Redis outage.
    }
}

bool RedisRateLimiter::AllowRequest(const std::string& key,
                                    int max_requests,
                                    int window_seconds) {
    if (!redis_) return true;  // Fail-open on Redis outage
    try {
        auto promise = std::make_shared<std::promise<long long>>();
        auto future = promise->get_future();
        const std::string rkey = "rl:" + key;
        redis_->execCommandAsync(
            [promise](const drogon::nosql::RedisResult& res) {
                if (res.type() == drogon::nosql::RedisResultType::kInteger) {
                    promise->set_value(res.asInteger());
                } else {
                    promise->set_value(1);
                }
            },
            [promise](const std::exception&) { promise->set_value(1); },
            "INCR %s",
            rkey.c_str());

        if (future.wait_for(std::chrono::milliseconds(100)) != std::future_status::ready) {
            return true;
        }
        const long long count = future.get();
        if (count == 1) {
            redis_->execCommandAsync(
                [](const drogon::nosql::RedisResult&) {},
                [](const std::exception&) {},
                "EXPIRE %s %d",
                rkey.c_str(),
                window_seconds);
        }
        return count <= max_requests;
    } catch (...) {
        return true;
    }
}

}  // namespace seatwise::infra::redis
