#include <drogon/drogon.h>

#include <cstdlib>
#include <memory>

#include "controllers/BookingsController.hpp"
#include "middleware/AuthMiddleware.hpp"
#include "seatwise/auth/JwtService.hpp"
#include "seatwise/domain/InMemoryRepositories.hpp"
#include "seatwise/domain/Services.hpp"
#include "seatwise/infra/pg/PgRepositories.hpp"

int main() {
    const std::uint16_t port =
        static_cast<std::uint16_t>(std::stoi(std::getenv("SERVICE_PORT") ? std::getenv("SERVICE_PORT") : "8084"));
    const char* jwt_secret = std::getenv("JWT_SECRET");
    if (!jwt_secret || std::string_view(jwt_secret).size() < 16) return 1;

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

    auto clock = std::make_shared<seatwise::domain::SystemClock>();
    auto jwt_svc = std::make_shared<seatwise::auth::JwtService>(
        jwt_secret, "seatwise.local", std::chrono::seconds(900), *clock);
    app.registerFilter(std::make_shared<seatwise::middleware::JwtAuthFilter>(jwt_svc));

    auto event_bus = std::make_shared<seatwise::domain::DomainEventBus>();
    auto event_repo = std::make_shared<seatwise::infra::pg::PgEventRepository>(db);
    auto inv_repo = std::make_shared<seatwise::infra::pg::PgSeatInventoryRepository>(db);
    auto res_repo = std::make_shared<seatwise::domain::InMemoryReservationRepository>();
    auto booking_repo = std::make_shared<seatwise::infra::pg::PgBookingRepository>(db);
    auto payment_repo = std::make_shared<seatwise::infra::pg::PgPaymentRepository>(db);
    auto waitlist_repo = std::make_shared<seatwise::domain::InMemoryWaitlistRepository>();

    auto pricing_svc = std::make_shared<seatwise::domain::PricingService>(
        std::make_shared<seatwise::domain::StandardTierPricingStrategy>());
    auto inv_svc = std::make_shared<seatwise::domain::SeatInventoryService>(
        *inv_repo, *res_repo, *clock, *event_bus);
    auto booking_svc = std::make_shared<seatwise::domain::BookingService>(
        *booking_repo, *clock, *event_bus);
    auto payment_svc = std::make_shared<seatwise::domain::PaymentService>(
        *payment_repo,
        seatwise::domain::PaymentGatewayFactory::Create(seatwise::domain::PaymentGatewayMode::Upi),
        *clock,
        *event_bus);
    auto waitlist_svc = std::make_shared<seatwise::domain::WaitlistService>(
        *waitlist_repo, *clock, *event_bus);

    auto facade = std::make_shared<seatwise::domain::BookingWorkflowFacade>(
        *event_repo, *inv_svc, *pricing_svc, *booking_svc, *payment_svc, *waitlist_svc, *clock);

    app.registerHandler("/health",
                        [](const drogon::HttpRequestPtr&,
                           std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
                            auto resp = drogon::HttpResponse::newHttpResponse();
                            resp->setStatusCode(drogon::k200OK);
                            resp->setContentTypeCode(drogon::CT_APPLICATION_JSON);
                            resp->setBody(R"({"status":"UP","service":"booking-service"})");
                            cb(resp);
                        },
                        {drogon::Get});

    app.registerController(
        std::make_shared<seatwise::controllers::BookingsController>(facade, booking_repo, payment_repo));
    app.run();
    return 0;
}
