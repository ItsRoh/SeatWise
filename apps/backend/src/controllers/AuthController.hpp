#pragma once

#include <drogon/HttpController.h>

#include <memory>

#include "seatwise/auth/AuthService.hpp"

namespace seatwise::controllers {

class AuthController : public drogon::HttpController<AuthController, false> {
  public:
    explicit AuthController(std::shared_ptr<auth::AuthApplicationService> auth_svc)
        : auth_svc_(std::move(auth_svc)) {}

    METHOD_LIST_BEGIN
    ADD_METHOD_TO(AuthController::Register, "/api/v1/auth/register", drogon::Post);
    ADD_METHOD_TO(AuthController::Login, "/api/v1/auth/login", drogon::Post);
    ADD_METHOD_TO(AuthController::Refresh, "/api/v1/auth/refresh", drogon::Post);
    ADD_METHOD_TO(AuthController::Logout, "/api/v1/auth/logout", drogon::Post);
    METHOD_LIST_END

    void Register(const drogon::HttpRequestPtr& req,
                  std::function<void(const drogon::HttpResponsePtr&)>&& callback) const;
    void Login(const drogon::HttpRequestPtr& req,
               std::function<void(const drogon::HttpResponsePtr&)>&& callback) const;
    void Refresh(const drogon::HttpRequestPtr& req,
                 std::function<void(const drogon::HttpResponsePtr&)>&& callback) const;
    void Logout(const drogon::HttpRequestPtr& req,
                std::function<void(const drogon::HttpResponsePtr&)>&& callback) const;

  private:
    std::shared_ptr<auth::AuthApplicationService> auth_svc_;
};

}  // namespace seatwise::controllers
