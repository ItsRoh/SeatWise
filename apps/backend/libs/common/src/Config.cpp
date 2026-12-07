#include "seatwise/common/Config.hpp"

#include <cstdlib>
#include <stdexcept>
#include <string>

namespace seatwise::common {
namespace {

std::string GetEnvOrDefault(const char* name, const std::string& fallback) {
    const char* val = std::getenv(name);
    if (val == nullptr || val[0] == '\0') {
        return fallback;
    }
    return std::string(val);
}

std::string RequireEnv(const char* name) {
    const char* val = std::getenv(name);
    if (val == nullptr || val[0] == '\0') {
        throw std::runtime_error(std::string("Missing required environment variable: ") + name);
    }
    return std::string(val);
}

std::uint16_t ParsePort(const std::string& raw, const std::uint16_t fallback) {
    if (raw.empty()) {
        return fallback;
    }
    const int parsed = std::stoi(raw);
    if (parsed <= 0 || parsed > 65535) {
        throw std::runtime_error("Invalid TCP port: " + raw);
    }
    return static_cast<std::uint16_t>(parsed);
}

}  // namespace

AppConfig ConfigLoader::LoadFromEnv() {
    AppConfig cfg{};
    cfg.app_env = GetEnvOrDefault("APP_ENV", "development");
    cfg.log_level = GetEnvOrDefault("LOG_LEVEL", "info");
    cfg.port = ParsePort(GetEnvOrDefault("BACKEND_PORT", "8080"), 8080);

    cfg.postgres_host = GetEnvOrDefault("POSTGRES_HOST", "localhost");
    cfg.postgres_port = ParsePort(GetEnvOrDefault("POSTGRES_PORT", "5432"), 5432);
    cfg.postgres_db = GetEnvOrDefault("POSTGRES_DB", "seatwise");
    cfg.postgres_user = GetEnvOrDefault("POSTGRES_USER", "seatwise_app");
    cfg.postgres_password = RequireEnv("POSTGRES_PASSWORD");

    cfg.redis_host = GetEnvOrDefault("REDIS_HOST", "localhost");
    cfg.redis_port = ParsePort(GetEnvOrDefault("REDIS_PORT", "6379"), 6379);
    cfg.redis_password = GetEnvOrDefault("REDIS_PASSWORD", "");

    cfg.kafka_bootstrap_servers = GetEnvOrDefault("KAFKA_BOOTSTRAP_SERVERS", "localhost:9092");
    cfg.kafka_client_id = GetEnvOrDefault("KAFKA_CLIENT_ID", "seatwise-backend");

    return cfg;
}

}  // namespace seatwise::common
