#include "controllers/BookingsController.hpp"

#include <algorithm>
#include <nlohmann/json.hpp>

#include "controllers/HttpErrorMapper.hpp"
#include "seatwise/auth/Crypto.hpp"

namespace seatwise::controllers {
namespace {

nlohmann::json BookingToJson(const domain::Booking& b) {
    nlohmann::json items = nlohmann::json::array();
    for (const auto& item : b.Items()) {
        items.push_back({
            {"seat_id", item.GetSeatId().Value()},
            {"seat_label", item.SeatLabel()},
            {"price_minor", item.Price().AmountMinor()},
        });
    }
    return {
        {"id", b.Id().Value()},
        {"user_id", b.GetUserId().Value()},
        {"show_id", b.GetShowId().Value()},
        {"status", domain::ToString(b.Status())},
        {"total_amount_minor", b.TotalAmount().AmountMinor()},
        {"currency", domain::ToString(b.TotalAmount().GetCurrency())},
        {"items", items},
    };
}

}  // namespace

void BookingsController::CreateBooking(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) const {
    try {
        const auto body = nlohmann::json::parse(req->body());
        const auto user_id = req->attributes()->get<std::string>("user_id");
        const std::string show_id = body.at("show_id").get<std::string>();

        std::vector<domain::SeatId> seat_ids;
        for (const auto& sid : body.at("seat_ids")) {
            seat_ids.emplace_back(sid.get<std::string>());
        }

        const auto res = facade_->SelectAndHoldSeats(
            domain::BookingId(auth::GenerateRandomHex(16)),
            domain::ReservationId(auth::GenerateRandomHex(16)),
            domain::UserId(user_id),
            domain::ShowId(show_id),
            std::move(seat_ids));

        if (res.IsErr()) {
            callback(MakeDomainErrorResponse(res.Error()));
            return;
        }
        callback(MakeJsonResponse(drogon::k201Created, BookingToJson(res.Value())));
    } catch (const std::exception& ex) {
        callback(MakeErrorResponse(drogon::k400BadRequest, "INVALID_REQUEST", ex.what()));
    }
}

void BookingsController::GetBooking(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback,
    const std::string& id) const {
    const auto user_id = req->attributes()->get<std::string>("user_id");
    const auto found = booking_repo_->FindById(domain::BookingId(id));
    if (!found.has_value()) {
        callback(MakeErrorResponse(drogon::k404NotFound, "NOT_FOUND", "Booking not found"));
        return;
    }
    if (found->GetUserId().Value() != user_id) {
        callback(MakeErrorResponse(drogon::k403Forbidden, "FORBIDDEN", "Access denied"));
        return;
    }
    callback(MakeJsonResponse(drogon::k200OK, BookingToJson(*found)));
}

void BookingsController::ListMyBookings(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) const {
    const auto user_id = req->attributes()->get<std::string>("user_id");
    const int page = std::max(1, req->getOptionalParameter<int>("page").value_or(1));
    const int limit = std::clamp(req->getOptionalParameter<int>("limit").value_or(20), 1, 100);

    const auto bookings = booking_repo_->FindByUserPaginated(
        domain::UserId(user_id), limit, (page - 1) * limit);
    nlohmann::json items = nlohmann::json::array();
    for (const auto& b : bookings) {
        items.push_back(BookingToJson(b));
    }
    callback(MakeJsonResponse(drogon::k200OK, {{"items", items}, {"page", page}, {"limit", limit}}));
}

void BookingsController::CancelBooking(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback,
    const std::string& id) const {
    const auto user_id = req->attributes()->get<std::string>("user_id");
    const auto existing = booking_repo_->FindById(domain::BookingId(id));
    if (!existing.has_value()) {
        callback(MakeErrorResponse(drogon::k404NotFound, "NOT_FOUND", "Booking not found"));
        return;
    }
    if (existing->GetUserId().Value() != user_id) {
        callback(MakeErrorResponse(drogon::k403Forbidden, "FORBIDDEN", "Access denied"));
        return;
    }

    const auto existing_payment = payment_repo_->FindPaymentByBookingId(domain::BookingId(id));
    const domain::PaymentId payment_id = existing_payment.has_value()
                                             ? existing_payment->Id()
                                             : domain::PaymentId(auth::GenerateRandomHex(16));
    const auto res = facade_->CancelAndRefund(
        domain::BookingId(id),
        domain::RefundId(auth::GenerateRandomHex(16)),
        payment_id,
        "User cancelled");

    if (res.IsErr()) {
        callback(MakeDomainErrorResponse(res.Error()));
        return;
    }
    callback(MakeJsonResponse(drogon::k200OK, BookingToJson(res.Value())));
}

void PaymentsController::CreatePayment(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) const {
    try {
        const auto body = nlohmann::json::parse(req->body());
        const std::string booking_id = body.at("booking_id").get<std::string>();
        const domain::PaymentId payment_id(auth::GenerateRandomHex(16));

        const auto res = facade_->CheckoutAndPay(domain::BookingId(booking_id), payment_id);
        if (res.IsErr()) {
            callback(MakeDomainErrorResponse(res.Error()));
            return;
        }
        callback(MakeJsonResponse(drogon::k201Created,
                                  {
                                      {"payment_id", payment_id.Value()},
                                      {"booking_id", res.Value().Id().Value()},
                                      {"booking_status", domain::ToString(res.Value().Status())},
                                  }));
    } catch (const std::exception& ex) {
        callback(MakeErrorResponse(drogon::k400BadRequest, "INVALID_REQUEST", ex.what()));
    }
}

void PaymentsController::GetPayment(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback,
    const std::string& id) const {
    const auto user_id = req->attributes()->get<std::string>("user_id");
    const auto found = payment_repo_->FindPaymentById(domain::PaymentId(id));
    if (!found.has_value()) {
        callback(MakeErrorResponse(drogon::k404NotFound, "NOT_FOUND", "Payment not found"));
        return;
    }
    if (found->GetUserId().Value() != user_id) {
        callback(MakeErrorResponse(drogon::k403Forbidden, "FORBIDDEN", "Access denied"));
        return;
    }
    callback(MakeJsonResponse(
        drogon::k200OK,
        {
            {"id", found->Id().Value()},
            {"booking_id", found->GetBookingId().Value()},
            {"amount_minor", found->Amount().AmountMinor()},
            {"currency", domain::ToString(found->Amount().GetCurrency())},
        }));
}

}  // namespace seatwise::controllers
