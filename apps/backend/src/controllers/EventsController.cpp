#include "controllers/EventsController.hpp"

#include <algorithm>
#include <nlohmann/json.hpp>

#include "controllers/HttpErrorMapper.hpp"
#include "seatwise/auth/Crypto.hpp"
#include "seatwise/auth/JwtService.hpp"

namespace seatwise::controllers {
namespace {

nlohmann::json EventToJson(const domain::Event& ev) {
    return {
        {"id", ev.Id().Value()},
        {"organizer_id", ev.OrganizerId().Value()},
        {"title", ev.Title()},
        {"description", ev.Description()},
        {"duration_mins", ev.Duration().count()},
        {"language", ev.Language()},
    };
}

domain::EventCategory ParseCategoryParam(const std::string& s) {
    if (s == "CONCERT") return domain::EventCategory::Concert;
    if (s == "THEATER") return domain::EventCategory::Theater;
    if (s == "SPORTS") return domain::EventCategory::Sports;
    return domain::EventCategory::Movie;
}

}  // namespace

void EventsController::ListEvents(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) const {
    const int page = std::max(1, req->getOptionalParameter<int>("page").value_or(1));
    const int limit = std::clamp(req->getOptionalParameter<int>("limit").value_or(20), 1, 100);
    const std::string category = req->getParameter("category");
    const std::string city = req->getParameter("city");
    const std::string query = req->getParameter("q");

    const auto events = event_repo_->SearchEvents(category, city, query, limit, (page - 1) * limit);
    nlohmann::json items = nlohmann::json::array();
    for (const auto& ev : events) {
        items.push_back(EventToJson(ev));
    }

    callback(MakeJsonResponse(
        drogon::k200OK,
        {{"items", items}, {"page", page}, {"limit", limit}, {"count", items.size()}}));
}

void EventsController::GetEvent(
    const drogon::HttpRequestPtr& /*req*/,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback,
    const std::string& id) const {
    const auto found = event_repo_->FindEventById(domain::EventId(id));
    if (!found.has_value()) {
        callback(MakeErrorResponse(drogon::k404NotFound, "NOT_FOUND", "Event not found"));
        return;
    }
    callback(MakeJsonResponse(drogon::k200OK, EventToJson(*found)));
}

void EventsController::CreateEvent(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) const {
    const auto role = req->attributes()->get<domain::UserRole>("user_role");
    if (!auth::RbacPolicy::CanManageEvents(role)) {
        callback(MakeErrorResponse(
            drogon::k403Forbidden, "FORBIDDEN", "Organizer or Admin role required"));
        return;
    }

    try {
        const auto body = nlohmann::json::parse(req->body());
        const auto user_id = req->attributes()->get<std::string>("user_id");
        domain::Event ev(domain::EventId(auth::GenerateRandomHex(16)),
                         domain::UserId(user_id),
                         body.at("title").get<std::string>(),
                         ParseCategoryParam(body.at("category").get<std::string>()),
                         body.at("description").get<std::string>(),
                         std::chrono::minutes(body.at("duration_mins").get<int>()),
                         body.value("language", "English"));
        (void)event_repo_->SaveEvent(ev);
        callback(MakeJsonResponse(drogon::k201Created, EventToJson(ev)));
    } catch (const std::exception& ex) {
        callback(MakeErrorResponse(drogon::k400BadRequest, "INVALID_REQUEST", ex.what()));
    }
}

void EventsController::UpdateEvent(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback,
    const std::string& id) const {
    const auto role = req->attributes()->get<domain::UserRole>("user_role");
    if (!auth::RbacPolicy::CanManageEvents(role)) {
        callback(MakeErrorResponse(
            drogon::k403Forbidden, "FORBIDDEN", "Organizer or Admin role required"));
        return;
    }

    const auto existing = event_repo_->FindEventById(domain::EventId(id));
    if (!existing.has_value()) {
        callback(MakeErrorResponse(drogon::k404NotFound, "NOT_FOUND", "Event not found"));
        return;
    }

    try {
        const auto body = nlohmann::json::parse(req->body());
        domain::Event updated(
            existing->Id(),
            existing->OrganizerId(),
            body.value("title", existing->Title()),
            body.contains("category") ? ParseCategoryParam(body["category"].get<std::string>())
                                      : existing->Category(),
            body.value("description", existing->Description()),
            std::chrono::minutes(
                body.value("duration_mins", static_cast<int>(existing->Duration().count()))),
            body.value("language", existing->Language()));
        (void)event_repo_->SaveEvent(updated);
        callback(MakeJsonResponse(drogon::k200OK, EventToJson(updated)));
    } catch (const std::exception& ex) {
        callback(MakeErrorResponse(drogon::k400BadRequest, "INVALID_REQUEST", ex.what()));
    }
}

void ShowsController::ListShows(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) const {
    const int page = std::max(1, req->getOptionalParameter<int>("page").value_or(1));
    const int limit = std::clamp(req->getOptionalParameter<int>("limit").value_or(20), 1, 100);
    const std::string event_id = req->getParameter("event_id");

    const auto shows = event_repo_->ListShows(
        event_id.empty() ? std::nullopt : std::optional<std::string>(event_id),
        limit,
        (page - 1) * limit);

    nlohmann::json items = nlohmann::json::array();
    for (const auto& s : shows) {
        items.push_back({
            {"id", s.Id().Value()},
            {"event_id", s.GetEventId().Value()},
            {"auditorium_id", s.GetAuditoriumId().Value()},
            {"start_time_epoch", s.StartTime().time_since_epoch().count()},
            {"end_time_epoch", s.EndTime().time_since_epoch().count()},
            {"base_price_minor", s.BasePrice().AmountMinor()},
            {"currency", domain::ToString(s.BasePrice().GetCurrency())},
        });
    }
    callback(MakeJsonResponse(drogon::k200OK, {{"items", items}, {"page", page}, {"limit", limit}}));
}

void ShowsController::GetShowSeats(
    const drogon::HttpRequestPtr& /*req*/,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback,
    const std::string& id) const {
    const auto seats = inv_repo_->FindByShow(domain::ShowId(id));
    nlohmann::json items = nlohmann::json::array();
    for (const auto& s : seats) {
        items.push_back({
            {"id", s.Id().Value()},
            {"seat_id", s.GetSeatId().Value()},
            {"label", s.Label()},
            {"price_minor", s.Price().AmountMinor()},
            {"currency", domain::ToString(s.Price().GetCurrency())},
            {"status", s.Status() == domain::ShowSeatStatus::Available ? "AVAILABLE" : "UNAVAILABLE"},
        });
    }
    callback(MakeJsonResponse(drogon::k200OK, {{"show_id", id}, {"seats", items}}));
}

}  // namespace seatwise::controllers
