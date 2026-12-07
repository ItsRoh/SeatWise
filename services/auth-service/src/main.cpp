#include <drogon/drogon.h>

#include <cstdlib>
#include <memory>

#include "controllers/AuthController.hpp"
#include "seatwise/auth/AuthService.hpp"
#include "seatwise/auth/Crypto.hpp"
#include "seatwise/auth/JwtService.hpp"
#include "seatwise/infra/pg/PgRepositories.hpp"

int main() {
    const std::uint16_t port =
        static_cast<std::uint16_t>(std::stoi(std::getenv("SERVICE_PORT") ? std::getenv("SERVICE_PORT") : "8081"));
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
    auto db = drogon::orm::DbClient::newPgClient(pg_conn, 4);

    auto clock = std::make_shared<seatwise::domain::SystemClock>();
    auto auth_repo = std::make_shared<seatwise::infra::pg::PgAuthRepository>(db);
    auto hasher = std::make_shared<seatwise::auth::Pbkdf2PasswordHasher>();
    auto jwt_svc = std::make_shared<seatwise::auth::JwtService>(
        jwt_secret, "seatwise.local", std::chrono::seconds(900), *clock);
    auto auth_svc = std::make_shared<seatwise::auth::AuthApplicationService>(
        *auth_repo, *hasher, *jwt_svc, *clock);

    app.registerHandler("/health",
                        [](const drogon::HttpRequestPtr&,
                           std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
                            auto resp = drogon::HttpResponse::newHttpResponse();
                            resp->setStatusCode(drogon::k200OK);
                            resp->setContentTypeCode(drogon::CT_APPLICATION_JSON);
                            resp->setBody(R"({"status":"UP","service":"auth-service"})");
                            cb(resp);
                        },
                        {drogon::Get});

    app.registerController(std::make_shared<seatwise::controllers::AuthController>(auth_svc));
    app.run();
    return 0;
}
