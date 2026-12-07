#include <drogon/drogon.h>

#include <cstdlib>
#include <memory>
#include <nlohmann/json.hpp>

#include "seatwise/infra/pg/PgRepositories.hpp"
#include "seatwise/infra/pg/PgReservationEngine.hpp"
#include "seatwise/infra/redis/RedisSeatCache.hpp"
#include "workers/ExpirationWorker.hpp"

int main() {
    const std::uint16_t port =
        static_cast<std::uint16_t>(std::stoi(std::getenv("SERVICE_PORT") ? std::getenv("SERVICE_PORT") : "8083"));

    const std::string pg_conn =
        std::string("host=") + (std::getenv("POSTGRES_HOST") ? std::getenv("POSTGRES_HOST") : "postgres") +
        " port=" + (std::getenv("POSTGRES_PORT") ? std::getenv("POSTGRES_PORT") : "5432") +
        " dbname=" + (std::getenv("POSTGRES_DB") ? std::getenv("POSTGRES_DB") : "seatwise") +
        " user=" + (std::getenv("POSTGRES_USER") ? std::getenv("POSTGRES_USER") : "seatwise_app") +
        " password=" + (std::getenv("POSTGRES_PASSWORD") ? std::getenv("POSTGRES_PASSWORD") : "");

    auto& app = drogon::app();
    app.setUploadPath("/tmp/uploads");
    app.addListener("0.0.0.0", port);
    auto db = drogon::orm::DbClient::newPgClient(pg_conn, 8);
    app.createRedisClient(std::getenv("REDIS_HOST") ? std::getenv("REDIS_HOST") : "redis", 6379,
                          "default", std::getenv("REDIS_PASSWORD") ? std::getenv("REDIS_PASSWORD") : "", 2, false);
    auto inv_repo = std::make_shared<seatwise::infra::pg::PgSeatInventoryRepository>(db);
    auto sweeper = std::make_shared<seatwise::infra::pg::PgExpirationSweeper>(db);
    auto cache = std::make_shared<seatwise::infra::redis::RedisSeatCache>(app.getRedisClient("default"));

    seatwise::workers::ExpirationWorker worker(sweeper, cache, std::chrono::seconds(5));
    worker.Start();

    app.registerHandler("/health",
                        [](const drogon::HttpRequestPtr&,
                           std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
                            auto resp = drogon::HttpResponse::newHttpResponse();
                            resp->setStatusCode(drogon::k200OK);
                            resp->setContentTypeCode(drogon::CT_APPLICATION_JSON);
                            resp->setBody(R"({"status":"UP","service":"inventory-service"})");
                            cb(resp);
                        },
                        {drogon::Get});

    app.registerHandler("/api/v1/shows/{1}/seats",
                        [inv_repo, cache](const drogon::HttpRequestPtr&,
                                          std::function<void(const drogon::HttpResponsePtr&)>&& cb,
                                          const std::string& show_id) {
                            if (const auto cached = cache->GetSeatMapJson(show_id)) {
                                auto resp = drogon::HttpResponse::newHttpResponse();
                                resp->setStatusCode(drogon::k200OK);
                                resp->setContentTypeCode(drogon::CT_APPLICATION_JSON);
                                resp->setBody(*cached);
                                cb(resp);
                                return;
                            }
                            const auto seats = inv_repo->FindByShow(seatwise::domain::ShowId(show_id));
                            nlohmann::json items = nlohmann::json::array();
                            for (const auto& s : seats) {
                                items.push_back({{"id", s.Id().Value()},
                                                 {"seat_id", s.GetSeatId().Value()},
                                                 {"label", s.Label()},
                                                 {"price_minor", s.Price().AmountMinor()},
                                                 {"currency", seatwise::domain::ToString(s.Price().GetCurrency())},
                                                 {"status", s.Status() == seatwise::domain::ShowSeatStatus::Available ? "AVAILABLE" : "UNAVAILABLE"}});
                            }
                            const std::string body = nlohmann::json({{"show_id", show_id}, {"seats", items}}).dump();
                            cache->PutSeatMapJson(show_id, body, 5);
                            auto resp = drogon::HttpResponse::newHttpResponse();
                            resp->setStatusCode(drogon::k200OK);
                            resp->setContentTypeCode(drogon::CT_APPLICATION_JSON);
                            resp->setBody(body);
                            cb(resp);
                        },
                        {drogon::Get});

    app.run();
    worker.Stop();
    return 0;
}
