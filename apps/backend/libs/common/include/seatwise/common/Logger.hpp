#pragma once

#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string_view>

namespace seatwise::common {

class StructuredLogger {
  public:
    static std::string UtcNowIso8601() {
        const auto now = std::chrono::system_clock::now();
        const std::time_t t = std::chrono::system_clock::to_time_t(now);
        std::tm utc_tm{};
#if defined(_WIN32)
        gmtime_s(&utc_tm, &t);
#else
        gmtime_r(&t, &utc_tm);
#endif
        std::ostringstream oss;
        oss << std::put_time(&utc_tm, "%Y-%m-%dT%H:%M:%SZ");
        return oss.str();
    }

    static void Log(std::string_view level,
                    std::string_view service,
                    std::string_view message,
                    const nlohmann::json& fields = nlohmann::json::object()) {
        nlohmann::json entry = {
            {"timestamp", UtcNowIso8601()},
            {"level", level},
            {"service", service},
            {"message", message},
        };
        if (fields.is_object()) {
            for (auto it = fields.begin(); it != fields.end(); ++it) {
                entry[it.key()] = it.value();
            }
        }
        std::cout << entry.dump() << '\n';
    }
};

}  // namespace seatwise::common
