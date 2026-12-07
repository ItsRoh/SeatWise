#pragma once

#include <cstdint>
#include <string>

namespace seatwise::common {

struct AppConfig {
    std::string app_env;
    std::string log_level;
    std::uint16_t port;

    std::string postgres_host;
    std::uint16_t postgres_port;
    std::string postgres_db;
    std::string postgres_user;
    std::string postgres_password;

    std::string redis_host;
    std::uint16_t redis_port;
    std::string redis_password;

    std::string kafka_bootstrap_servers;
    std::string kafka_client_id;
};

class ConfigLoader {
  public:
    // Loads configuration strictly from environment variables (never hardcoded secrets).
    static AppConfig LoadFromEnv();
};

}  // namespace seatwise::common
