#include "controllers/HealthController.hpp"

#include <nlohmann/json.hpp>

#include "seatwise/common/Logger.hpp"

namespace seatwise::controllers {

HealthController::HealthController(std::shared_ptr<const common::HealthChecker> checker)
    : checker_(std::move(checker)) {}

void HealthController::Liveness(
    const drogon::HttpRequestPtr& /*req*/,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) const {
    const nlohmann::json body = {
        {"status", "UP"},
        {"service", "seatwise-monolith"},
        {"timestamp", common::StructuredLogger::UtcNowIso8601()},
    };
    auto resp = drogon::HttpResponse::newHttpResponse();
    resp->setStatusCode(drogon::k200OK);
    resp->setContentTypeCode(drogon::CT_APPLICATION_JSON);
    resp->setBody(body.dump());
    callback(resp);
}

void HealthController::Readiness(
    const drogon::HttpRequestPtr& /*req*/,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) const {
    const auto report = checker_->CheckAll();
    const nlohmann::json body = {
        {"status", report.overall_healthy ? "READY" : "DEGRADED"},
        {"service", "seatwise-monolith"},
        {"timestamp", common::StructuredLogger::UtcNowIso8601()},
        {"dependencies",
         {
             {"postgres", {{"healthy", report.postgres.healthy}, {"detail", report.postgres.detail}}},
             {"redis", {{"healthy", report.redis.healthy}, {"detail", report.redis.detail}}},
             {"kafka", {{"healthy", report.kafka.healthy}, {"detail", report.kafka.detail}}},
         }},
    };

    auto resp = drogon::HttpResponse::newHttpResponse();
    resp->setStatusCode(report.overall_healthy ? drogon::k200OK
                                               : drogon::k503ServiceUnavailable);
    resp->setContentTypeCode(drogon::CT_APPLICATION_JSON);
    resp->setBody(body.dump());
    callback(resp);
}

}  // namespace seatwise::controllers
