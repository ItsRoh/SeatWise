#include <drogon/drogon.h>

#include <cstdlib>
#include <exception>
#include <memory>

#include "controllers/AuthController.hpp"
#include "controllers/BookingsController.hpp"
#include "controllers/EventsController.hpp"
#include "controllers/HealthController.hpp"
#include "middleware/AuthMiddleware.hpp"
#include "seatwise/auth/AuthService.hpp"
#include "seatwise/auth/Crypto.hpp"
#include "seatwise/auth/JwtService.hpp"
#include "seatwise/common/Config.hpp"
#include "seatwise/common/HealthChecker.hpp"
#include "seatwise/common/Logger.hpp"
#include "seatwise/domain/InMemoryRepositories.hpp"
#include "seatwise/domain/Services.hpp"
#include "seatwise/infra/pg/PgRepositories.hpp"

int main() {
    try {
        const auto cfg = seatwise::common::ConfigLoader::LoadFromEnv();
        const char* raw_jwt_secret = std::getenv("JWT_SECRET");
        if (raw_jwt_secret == nullptr || std::string_view(raw_jwt_secret).size() < 16) {
            throw std::runtime_error("JWT_SECRET environment variable must be >= 16 characters");
        }

        seatwise::common::StructuredLogger::Log(
            "info", "seatwise-monolith", "Starting SeatWise backend",
            {{"env", cfg.app_env}, {"port", cfg.port}});

        auto& app = drogon::app();
        app.addListener("0.0.0.0", cfg.port);
        app.setThreadNum(0);

        const std::string pg_conn_info =
            "host=" + cfg.postgres_host +
            " port=" + std::to_string(cfg.postgres_port) +
            " dbname=" + cfg.postgres_db +
            " user=" + cfg.postgres_user +
            " password=" + cfg.postgres_password;

        auto db_client = drogon::orm::DbClient::newPgClient(pg_conn_info, 4);
        app.createRedisClient(cfg.redis_host, cfg.redis_port, "default",
                              cfg.redis_password, 2, false);

        auto redis_client = app.getRedisClient("default");

        // Shared infrastructure
        auto clock = std::make_shared<seatwise::domain::SystemClock>();
        auto event_bus = std::make_shared<seatwise::domain::DomainEventBus>();
        auto notifier = std::make_shared<seatwise::domain::NotificationService>();
        event_bus->Subscribe(notifier);

        // Auth wiring
        auto auth_repo = std::make_shared<seatwise::infra::pg::PgAuthRepository>(db_client);
        auto hasher = std::make_shared<seatwise::auth::Pbkdf2PasswordHasher>();
        auto jwt_svc = std::make_shared<seatwise::auth::JwtService>(
            raw_jwt_secret, "seatwise.local", std::chrono::seconds(900), *clock);
        auto auth_svc = std::make_shared<seatwise::auth::AuthApplicationService>(
            *auth_repo, *hasher, *jwt_svc, *clock);

        // Catalog, Inventory, Booking, Payment wiring
        auto event_repo = std::make_shared<seatwise::infra::pg::PgEventRepository>(db_client);
        auto inv_repo = std::make_shared<seatwise::infra::pg::PgSeatInventoryRepository>(db_client);
        auto res_repo = std::make_shared<seatwise::domain::InMemoryReservationRepository>();
        auto booking_repo = std::make_shared<seatwise::infra::pg::PgBookingRepository>(db_client);
        auto payment_repo = std::make_shared<seatwise::infra::pg::PgPaymentRepository>(db_client);
        auto waitlist_repo = std::make_shared<seatwise::domain::InMemoryWaitlistRepository>();

        auto pricing_svc = std::make_shared<seatwise::domain::PricingService>(
            std::make_shared<seatwise::domain::StandardTierPricingStrategy>());
        auto inv_svc = std::make_shared<seatwise::domain::SeatInventoryService>(
            *inv_repo, *res_repo, *clock, *event_bus);
        auto booking_svc = std::make_shared<seatwise::domain::BookingService>(
            *booking_repo, *clock, *event_bus);
        auto payment_svc = std::make_shared<seatwise::domain::PaymentService>(
            *payment_repo,
            seatwise::domain::PaymentGatewayFactory::Create(
                seatwise::domain::PaymentGatewayMode::AlwaysSucceed),
            *clock,
            *event_bus);
        auto waitlist_svc = std::make_shared<seatwise::domain::WaitlistService>(
            *waitlist_repo, *clock, *event_bus);

        auto facade = std::make_shared<seatwise::domain::BookingWorkflowFacade>(
            *event_repo, *inv_svc, *pricing_svc, *booking_svc, *payment_svc, *waitlist_svc, *clock);

        // Middleware & Controllers
        app.registerFilter(std::make_shared<seatwise::middleware::JwtAuthFilter>(jwt_svc));

        auto health_checker = std::make_shared<seatwise::common::HealthChecker>(
            db_client, redis_client, cfg);
        app.registerController(
            std::make_shared<seatwise::controllers::HealthController>(health_checker));
        app.registerController(
            std::make_shared<seatwise::controllers::AuthController>(auth_svc));
        app.registerController(
            std::make_shared<seatwise::controllers::EventsController>(event_repo));
        app.registerController(
            std::make_shared<seatwise::controllers::ShowsController>(event_repo, inv_repo));
        app.registerController(
            std::make_shared<seatwise::controllers::BookingsController>(
                facade, booking_repo, payment_repo));
        app.registerController(
            std::make_shared<seatwise::controllers::PaymentsController>(facade, payment_repo));

        app.run();
        return 0;
    } catch (const std::exception& ex) {
        seatwise::common::StructuredLogger::Log(
            "fatal", "seatwise-monolith", "Fatal startup failure",
            {{"error", ex.what()}});
        return 1;
    }
}
