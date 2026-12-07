#pragma once

#include <drogon/nosql/RedisClient.h>
#include <drogon/orm/DbClient.h>

#include <string>

#include "seatwise/common/Config.hpp"

namespace seatwise::common {

struct DependencyStatus {
    bool healthy{false};
    std::string detail;
};

struct SystemHealthReport {
    bool overall_healthy{false};
    DependencyStatus postgres;
    DependencyStatus redis;
    DependencyStatus kafka;
};

class HealthChecker {
  public:
    HealthChecker(drogon::orm::DbClientPtr db_client,
                  drogon::nosql::RedisClientPtr redis_client,
                  AppConfig config);

    [[nodiscard]] SystemHealthReport CheckAll() const;

  private:
    [[nodiscard]] DependencyStatus CheckPostgres() const;
    [[nodiscard]] DependencyStatus CheckRedis() const;
    [[nodiscard]] DependencyStatus CheckKafka() const;

    drogon::orm::DbClientPtr db_client_;
    drogon::nosql::RedisClientPtr redis_client_;
    AppConfig config_;
};

}  // namespace seatwise::common
