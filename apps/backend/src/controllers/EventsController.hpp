#pragma once

#include <drogon/HttpController.h>

#include <memory>

#include "seatwise/infra/pg/PgRepositories.hpp"

namespace seatwise::controllers {

class EventsController : public drogon::HttpController<EventsController, false> {
  public:
    explicit EventsController(std::shared_ptr<infra::pg::PgEventRepository> event_repo)
        : event_repo_(std::move(event_repo)) {}

    METHOD_LIST_BEGIN
    ADD_METHOD_TO(EventsController::ListEvents, "/api/v1/events", drogon::Get);
    ADD_METHOD_TO(EventsController::GetEvent, "/api/v1/events/{id}", drogon::Get);
    ADD_METHOD_TO(EventsController::CreateEvent, "/api/v1/events", drogon::Post, "seatwise::middleware::JwtAuthFilter");
    ADD_METHOD_TO(EventsController::UpdateEvent, "/api/v1/events/{id}", drogon::Put, "seatwise::middleware::JwtAuthFilter");
    METHOD_LIST_END

    void ListEvents(const drogon::HttpRequestPtr& req,
                    std::function<void(const drogon::HttpResponsePtr&)>&& callback) const;
    void GetEvent(const drogon::HttpRequestPtr& req,
                  std::function<void(const drogon::HttpResponsePtr&)>&& callback,
                  const std::string& id) const;
    void CreateEvent(const drogon::HttpRequestPtr& req,
                     std::function<void(const drogon::HttpResponsePtr&)>&& callback) const;
    void UpdateEvent(const drogon::HttpRequestPtr& req,
                     std::function<void(const drogon::HttpResponsePtr&)>&& callback,
                     const std::string& id) const;

  private:
    std::shared_ptr<infra::pg::PgEventRepository> event_repo_;
};

class ShowsController : public drogon::HttpController<ShowsController, false> {
  public:
    ShowsController(std::shared_ptr<infra::pg::PgEventRepository> event_repo,
                    std::shared_ptr<infra::pg::PgSeatInventoryRepository> inv_repo)
        : event_repo_(std::move(event_repo)), inv_repo_(std::move(inv_repo)) {}

    METHOD_LIST_BEGIN
    ADD_METHOD_TO(ShowsController::ListShows, "/api/v1/shows", drogon::Get);
    ADD_METHOD_TO(ShowsController::GetShowSeats, "/api/v1/shows/{id}/seats", drogon::Get);
    METHOD_LIST_END

    void ListShows(const drogon::HttpRequestPtr& req,
                   std::function<void(const drogon::HttpResponsePtr&)>&& callback) const;
    void GetShowSeats(const drogon::HttpRequestPtr& req,
                      std::function<void(const drogon::HttpResponsePtr&)>&& callback,
                      const std::string& id) const;

  private:
    std::shared_ptr<infra::pg::PgEventRepository> event_repo_;
    std::shared_ptr<infra::pg::PgSeatInventoryRepository> inv_repo_;
};

}  // namespace seatwise::controllers
