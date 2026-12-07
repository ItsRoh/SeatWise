#include "controllers/AuthController.hpp"

#include <nlohmann/json.hpp>

#include "controllers/HttpErrorMapper.hpp"

namespace seatwise::controllers {
namespace {

nlohmann::json TokensToJson(const auth::AuthTokensDto& dto) {
    return {
        {"access_token", dto.access_token},
        {"refresh_token", dto.refresh_token},
        {"token_type", dto.token_type},
        {"expires_in_seconds", dto.expires_in_seconds},
        {"user",
         {
             {"id", dto.user.Id().Value()},
             {"email", dto.user.GetEmail().Value()},
             {"full_name", dto.user.FullName()},
         }},
    };
}

}  // namespace

void AuthController::Register(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) const {
    try {
        const auto body = nlohmann::json::parse(req->body());
        const domain::Email email(body.at("email").get<std::string>());
        const std::string full_name = body.at("full_name").get<std::string>();
        const std::string password = body.at("password").get<std::string>();

        const auto res = auth_svc_->Register(email, full_name, password);
        if (res.IsErr()) {
            callback(MakeDomainErrorResponse(res.Error()));
            return;
        }
        callback(MakeJsonResponse(drogon::k201Created, TokensToJson(res.Value())));
    } catch (const std::exception& ex) {
        callback(MakeErrorResponse(drogon::k400BadRequest, "INVALID_REQUEST", ex.what()));
    }
}

void AuthController::Login(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) const {
    try {
        const auto body = nlohmann::json::parse(req->body());
        const domain::Email email(body.at("email").get<std::string>());
        const std::string password = body.at("password").get<std::string>();

        const auto res = auth_svc_->Login(email, password);
        if (res.IsErr()) {
            callback(MakeDomainErrorResponse(res.Error()));
            return;
        }
        callback(MakeJsonResponse(drogon::k200OK, TokensToJson(res.Value())));
    } catch (const std::exception& ex) {
        callback(MakeErrorResponse(drogon::k400BadRequest, "INVALID_REQUEST", ex.what()));
    }
}

void AuthController::Refresh(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) const {
    try {
        const auto body = nlohmann::json::parse(req->body());
        const std::string refresh_token = body.at("refresh_token").get<std::string>();

        const auto res = auth_svc_->Refresh(refresh_token);
        if (res.IsErr()) {
            callback(MakeDomainErrorResponse(res.Error()));
            return;
        }
        callback(MakeJsonResponse(drogon::k200OK, TokensToJson(res.Value())));
    } catch (const std::exception& ex) {
        callback(MakeErrorResponse(drogon::k400BadRequest, "INVALID_REQUEST", ex.what()));
    }
}

void AuthController::Logout(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) const {
    try {
        const auto body = nlohmann::json::parse(req->body());
        const std::string refresh_token = body.at("refresh_token").get<std::string>();

        const auto res = auth_svc_->Logout(refresh_token);
        if (res.IsErr()) {
            callback(MakeDomainErrorResponse(res.Error()));
            return;
        }
        callback(MakeJsonResponse(drogon::k200OK, {{"status", "logged_out"}}));
    } catch (const std::exception& ex) {
        callback(MakeErrorResponse(drogon::k400BadRequest, "INVALID_REQUEST", ex.what()));
    }
}

}  // namespace seatwise::controllers
