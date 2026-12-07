#pragma once

#include <drogon/nosql/RedisClient.h>

#include <optional>
#include <string>

namespace seatwise::infra::redis {

class ISeatCache {
  public:
    virtual ~ISeatCache() = default;
    [[nodiscard]] virtual std::optional<std::string> GetSeatMapJson(
        const std::string& show_id) const = 0;
    virtual void PutSeatMapJson(const std::string& show_id,
                                const std::string& json_payload,
                                int ttl_seconds = 5) = 0;
    virtual void InvalidateAndPublish(const std::string& show_id,
                                      const std::string& event_payload) = 0;
};

class IRateLimiter {
  public:
    virtual ~IRateLimiter() = default;
    [[nodiscard]] virtual bool AllowRequest(const std::string& key,
                                            int max_requests,
                                            int window_seconds) = 0;
};

// Graceful-degradation Redis cache & Pub/Sub publisher.
// Never acts as the source of truth for seat ownership.
class RedisSeatCache final : public ISeatCache {
  public:
    explicit RedisSeatCache(drogon::nosql::RedisClientPtr redis) : redis_(std::move(redis)) {}

    [[nodiscard]] std::optional<std::string> GetSeatMapJson(
        const std::string& show_id) const override;
    void PutSeatMapJson(const std::string& show_id,
                        const std::string& json_payload,
                        int ttl_seconds = 5) override;
    void InvalidateAndPublish(const std::string& show_id,
                              const std::string& event_payload) override;

  private:
    drogon::nosql::RedisClientPtr redis_;
};

// Fixed-window Redis rate limiter with fail-open fallback on Redis outage.
class RedisRateLimiter final : public IRateLimiter {
  public:
    explicit RedisRateLimiter(drogon::nosql::RedisClientPtr redis) : redis_(std::move(redis)) {}

    [[nodiscard]] bool AllowRequest(const std::string& key,
                                    int max_requests,
                                    int window_seconds) override;

  private:
    drogon::nosql::RedisClientPtr redis_;
};

}  // namespace seatwise::infra::redis
