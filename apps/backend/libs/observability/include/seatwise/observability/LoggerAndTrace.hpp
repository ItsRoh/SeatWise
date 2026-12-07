#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <string_view>

namespace seatwise::observability {

class TraceContext {
  public:
    std::string trace_id;
    std::string span_id;
    std::string correlation_id;

    [[nodiscard]] std::string ToTraceParent() const {
        return "00-" + trace_id + "-" + span_id + "-01";
    }

    [[nodiscard]] static std::string RandomHex(std::size_t bytes) {
        static constexpr char kHex[] = "0123456789abcdef";
        std::random_device rd;
        std::string out;
        out.reserve(bytes * 2);
        for (std::size_t i = 0; i < bytes; ++i) {
            const auto b = static_cast<unsigned>(rd() & 0xffU);
            out.push_back(kHex[(b >> 4U) & 0x0fU]);
            out.push_back(kHex[b & 0x0fU]);
        }
        return out;
    }

    [[nodiscard]] static TraceContext FromHeaders(std::string_view traceparent,
                                                  std::string_view request_id) {
        TraceContext ctx;
        ctx.correlation_id = request_id.empty() ? RandomHex(16) : std::string(request_id);

        // W3C traceparent format: 00-<32hex>-<16hex>-<2hex>
        if (traceparent.size() >= 55 && traceparent.substr(0, 3) == "00-" &&
            traceparent[35] == '-' && traceparent[52] == '-') {
            ctx.trace_id = std::string(traceparent.substr(3, 32));
            ctx.span_id = RandomHex(8);
            return ctx;
        }
        ctx.trace_id = RandomHex(16);
        ctx.span_id = RandomHex(8);
        return ctx;
    }
};

class SensitiveDataMasker {
  public:
    static constexpr std::string_view kRedacted = "***REDACTED***";

    [[nodiscard]] static bool IsSensitiveKey(std::string_view key) {
        std::string lower;
        lower.reserve(key.size());
        for (char c : key) {
            lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        }
        static constexpr std::array<std::string_view, 10> kSensitiveKeys = {
            "password",      "password_hash", "jwt_secret", "authorization", "token",
            "refresh_token", "access_token",  "card_number", "cvv",          "secret"};
        for (const auto s : kSensitiveKeys) {
            if (lower.find(s) != std::string::npos) return true;
        }
        return false;
    }

    [[nodiscard]] static std::map<std::string, std::string> MaskFields(
        const std::map<std::string, std::string>& fields) {
        std::map<std::string, std::string> out;
        for (const auto& [k, v] : fields) {
            out[k] = IsSensitiveKey(k) ? std::string(kRedacted) : v;
        }
        return out;
    }
};

class StructuredJsonLogger {
  public:
    [[nodiscard]] static std::string UtcNowIso8601() {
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

    [[nodiscard]] static std::string FormatJson(
        std::string_view level,
        std::string_view service,
        std::string_view message,
        const TraceContext& trace,
        const std::map<std::string, std::string>& fields = {}) {
        const auto masked = SensitiveDataMasker::MaskFields(fields);
        std::ostringstream oss;
        oss << "{"
            << "\"timestamp\":\"" << UtcNowIso8601() << "\","
            << "\"level\":\"" << level << "\","
            << "\"service\":\"" << service << "\","
            << "\"correlation_id\":\"" << trace.correlation_id << "\","
            << "\"trace_id\":\"" << trace.trace_id << "\","
            << "\"span_id\":\"" << trace.span_id << "\","
            << "\"message\":\"" << message << "\"";
        for (const auto& [k, v] : masked) {
            oss << ",\"" << k << "\":\"" << v << "\"";
        }
        oss << "}";
        return oss.str();
    }

    static void Log(std::string_view level,
                    std::string_view service,
                    std::string_view message,
                    const TraceContext& trace,
                    const std::map<std::string, std::string>& fields = {}) {
        std::cout << FormatJson(level, service, message, trace, fields) << '\n';
    }
};

}  // namespace seatwise::observability
