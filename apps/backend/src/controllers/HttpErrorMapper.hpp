#pragma once

#include <drogon/HttpResponse.h>
#include <nlohmann/json.hpp>

#include "seatwise/domain/Types.hpp"

namespace seatwise::controllers {

inline drogon::HttpStatusCode MapErrorCode(domain::ErrorCode code) {
    switch (code) {
        case domain::ErrorCode::ValidationError: return drogon::k400BadRequest;
        case domain::ErrorCode::Unauthorized: return drogon::k401Unauthorized;
        case domain::ErrorCode::NotFound: return drogon::k404NotFound;
        case domain::ErrorCode::Conflict:
        case domain::ErrorCode::SeatUnavailable:
        case domain::ErrorCode::InvalidStateTransition: return drogon::k409Conflict;
        case domain::ErrorCode::ReservationExpired: return drogon::k410Gone;
        case domain::ErrorCode::PaymentDeclined: return drogon::k402PaymentRequired;
    }
    return drogon::k500InternalServerError;
}

inline std::string ErrorCodeString(domain::ErrorCode code) {
    switch (code) {
        case domain::ErrorCode::ValidationError: return "VALIDATION_ERROR";
        case domain::ErrorCode::Unauthorized: return "UNAUTHORIZED";
        case domain::ErrorCode::NotFound: return "NOT_FOUND";
        case domain::ErrorCode::Conflict: return "CONFLICT";
        case domain::ErrorCode::SeatUnavailable: return "SEAT_UNAVAILABLE";
        case domain::ErrorCode::ReservationExpired: return "RESERVATION_EXPIRED";
        case domain::ErrorCode::InvalidStateTransition: return "INVALID_STATE_TRANSITION";
        case domain::ErrorCode::PaymentDeclined: return "PAYMENT_DECLINED";
    }
    return "INTERNAL_ERROR";
}

inline drogon::HttpResponsePtr MakeErrorResponse(drogon::HttpStatusCode status,
                                                 const std::string& code,
                                                 const std::string& message) {
    const nlohmann::json body = {
        {"error", {{"code", code}, {"message", message}}},
    };
    auto resp = drogon::HttpResponse::newHttpResponse();
    resp->setStatusCode(status);
    resp->setContentTypeCode(drogon::CT_APPLICATION_JSON);
    resp->setBody(body.dump());
    return resp;
}

inline drogon::HttpResponsePtr MakeDomainErrorResponse(const domain::DomainError& err) {
    return MakeErrorResponse(MapErrorCode(err.code), ErrorCodeString(err.code), err.message);
}

inline drogon::HttpResponsePtr MakeJsonResponse(drogon::HttpStatusCode status,
                                                const nlohmann::json& payload) {
    auto resp = drogon::HttpResponse::newHttpResponse();
    resp->setStatusCode(status);
    resp->setContentTypeCode(drogon::CT_APPLICATION_JSON);
    resp->setBody(payload.dump());
    return resp;
}

}  // namespace seatwise::controllers
