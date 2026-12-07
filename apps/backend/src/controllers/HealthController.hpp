#pragma once

#include <drogon/HttpController.h>

#include <memory>

#include "seatwise/common/HealthChecker.hpp"

namespace seatwise::controllers {

class HealthController : public drogon::HttpController<HealthController, false> {
  public:
    explicit HealthController(std::shared_ptr<const common::HealthChecker> checker);

    METHOD_LIST_BEGIN
    ADD_METHOD_TO(HealthController::Liveness, "/api/v1/health", drogon::Get);
    ADD_METHOD_TO(HealthController::Readiness, "/api/v1/ready", drogon::Get);
    METHOD_LIST_END

    void Liveness(const drogon::HttpRequestPtr& req,
                  std::function<void(const drogon::HttpResponsePtr&)>&& callback) const;

    void Readiness(const drogon::HttpRequestPtr& req,
                   std::function<void(const drogon::HttpResponsePtr&)>&& callback) const;

  private:
    std::shared_ptr<const common::HealthChecker> checker_;
};

}  // namespace seatwise::controllers
