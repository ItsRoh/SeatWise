#include "seatwise/common/HealthChecker.hpp"

#include <librdkafka/rdkafkacpp.h>

#include <chrono>
#include <future>
#include <memory>
#include <string>

namespace seatwise::common {

HealthChecker::HealthChecker(drogon::orm::DbClientPtr db_client,
                             drogon::nosql::RedisClientPtr redis_client,
                             AppConfig config)
    : db_client_(std::move(db_client)),
      redis_client_(std::move(redis_client)),
      config_(std::move(config)) {}

SystemHealthReport HealthChecker::CheckAll() const {
    SystemHealthReport report{};
    report.postgres = CheckPostgres();
    report.redis = CheckRedis();
    report.kafka = CheckKafka();
    report.overall_healthy =
        report.postgres.healthy && report.redis.healthy && report.kafka.healthy;
    return report;
}

DependencyStatus HealthChecker::CheckPostgres() const {
    if (!db_client_) {
        return {false, "PostgreSQL client not initialized"};
    }
    try {
        const auto result = db_client_->execSqlSync("SELECT 1 AS ok");
        if (!result.empty()) {
            return {true, "ok"};
        }
        return {false, "empty result"};
    } catch (const std::exception& ex) {
        return {false, ex.what()};
    }
}

DependencyStatus HealthChecker::CheckRedis() const {
    if (!redis_client_) {
        return {false, "Redis client not initialized"};
    }
    try {
        auto promise = std::make_shared<std::promise<DependencyStatus>>();
        auto future = promise->get_future();
        redis_client_->execCommandAsync(
            [promise](const drogon::nosql::RedisResult& res) {
                if (res.type() == drogon::nosql::RedisResultType::kStatus ||
                    res.type() == drogon::nosql::RedisResultType::kString) {
                    promise->set_value({true, "ok"});
                } else {
                    promise->set_value({false, "unexpected redis reply"});
                }
            },
            [promise](const std::exception& ex) {
                promise->set_value({false, ex.what()});
            },
            "PING");

        if (future.wait_for(std::chrono::seconds(2)) != std::future_status::ready) {
            return {false, "Redis PING timeout"};
        }
        return future.get();
    } catch (const std::exception& ex) {
        return {false, ex.what()};
    }
}

DependencyStatus HealthChecker::CheckKafka() const {
    std::string errstr;
    std::unique_ptr<RdKafka::Conf> conf(RdKafka::Conf::create(RdKafka::Conf::CONF_GLOBAL));
    if (!conf) {
        return {false, "Failed to allocate RdKafka::Conf"};
    }
    if (conf->set("bootstrap.servers", config_.kafka_bootstrap_servers, errstr) !=
        RdKafka::Conf::CONF_OK) {
        return {false, errstr};
    }

    std::unique_ptr<RdKafka::Producer> producer(RdKafka::Producer::create(conf.get(), errstr));
    if (!producer) {
        return {false, errstr};
    }

    RdKafka::Metadata* raw_metadata = nullptr;
    const RdKafka::ErrorCode err = producer->metadata(true, nullptr, &raw_metadata, 1500);
    std::unique_ptr<RdKafka::Metadata> metadata(raw_metadata);
    if (err != RdKafka::ERR_NO_ERROR) {
        return {false, RdKafka::err2str(err)};
    }
    return {true, "ok"};
}

}  // namespace seatwise::common
