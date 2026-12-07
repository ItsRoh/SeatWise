#include "seatwise/auth/JwtService.hpp"

#include <sstream>
#include <stdexcept>

#include "seatwise/auth/Crypto.hpp"

namespace seatwise::auth {
namespace {

std::string RoleToString(domain::UserRole role) {
    switch (role) {
        case domain::UserRole::Customer: return "CUSTOMER";
        case domain::UserRole::Organizer: return "ORGANIZER";
        case domain::UserRole::Admin: return "ADMIN";
    }
    return "CUSTOMER";
}

domain::Result<domain::UserRole> ParseRole(std::string_view raw) {
    if (raw == "CUSTOMER") return domain::Result<domain::UserRole>::Ok(domain::UserRole::Customer);
    if (raw == "ORGANIZER") return domain::Result<domain::UserRole>::Ok(domain::UserRole::Organizer);
    if (raw == "ADMIN") return domain::Result<domain::UserRole>::Ok(domain::UserRole::Admin);
    return domain::Result<domain::UserRole>::Err(
        {domain::ErrorCode::Unauthorized, "Unknown role claim"});
}

// Minimal deterministic JSON field extractor for flat JWT claims.
std::string ExtractJsonString(std::string_view json, std::string_view key) {
    const std::string pattern = "\"" + std::string(key) + "\":\"";
    const auto pos = json.find(pattern);
    if (pos == std::string_view::npos) return "";
    const auto start = pos + pattern.size();
    const auto end = json.find('"', start);
    if (end == std::string_view::npos) return "";
    return std::string(json.substr(start, end - start));
}

std::int64_t ExtractJsonInt64(std::string_view json, std::string_view key) {
    const std::string pattern = "\"" + std::string(key) + "\":";
    const auto pos = json.find(pattern);
    if (pos == std::string_view::npos) return 0;
    const auto start = pos + pattern.size();
    const auto end = json.find_first_of(",}", start);
    if (end == std::string_view::npos) return 0;
    return std::stoll(std::string(json.substr(start, end - start)));
}

}  // namespace

JwtService::JwtService(std::string secret,
                       std::string issuer,
                       std::chrono::seconds access_ttl,
                       const domain::IClock& clock)
    : secret_(std::move(secret)),
      issuer_(std::move(issuer)),
      access_ttl_(access_ttl),
      clock_(clock) {
    if (secret_.size() < 16) {
        throw std::invalid_argument("JWT secret must be at least 16 characters");
    }
}

std::string JwtService::IssueAccessToken(const domain::User& user) const {
    const auto now_sec = clock_.NowUtc().time_since_epoch().count();
    const auto exp_sec = now_sec + access_ttl_.count();

    const std::string header = R"({"alg":"HS256","typ":"JWT"})";
    std::ostringstream payload;
    payload << R"({"sub":")" << user.Id().Value() << R"(","role":")" << RoleToString(user.Role())
            << R"(","iss":")" << issuer_ << R"(","iat":)" << now_sec << R"(,"exp":)" << exp_sec
            << "}";

    const std::string signing_input =
        Base64UrlEncode(header) + "." + Base64UrlEncode(payload.str());
    const auto sig = HmacSha256(secret_, signing_input);
    return signing_input + "." + Base64UrlEncode(sig.data(), sig.size());
}

domain::Result<JwtClaims> JwtService::VerifyToken(std::string_view token) const {
    const auto dot1 = token.find('.');
    if (dot1 == std::string_view::npos) {
        return domain::Result<JwtClaims>::Err(
            {domain::ErrorCode::Unauthorized, "Malformed JWT"});
    }
    const auto dot2 = token.find('.', dot1 + 1);
    if (dot2 == std::string_view::npos || token.find('.', dot2 + 1) != std::string_view::npos) {
        return domain::Result<JwtClaims>::Err(
            {domain::ErrorCode::Unauthorized, "Malformed JWT"});
    }

    const std::string_view signing_input = token.substr(0, dot2);
    const std::string_view sig_b64 = token.substr(dot2 + 1);

    const auto expected_sig = HmacSha256(secret_, signing_input);
    const std::string expected_sig_b64 =
        Base64UrlEncode(expected_sig.data(), expected_sig.size());

    if (!ConstantTimeEquals(sig_b64, expected_sig_b64)) {
        return domain::Result<JwtClaims>::Err(
            {domain::ErrorCode::Unauthorized, "Invalid JWT signature"});
    }

    const std::string payload_json =
        Base64UrlDecode(token.substr(dot1 + 1, dot2 - dot1 - 1));
    const std::string sub = ExtractJsonString(payload_json, "sub");
    const std::string role_str = ExtractJsonString(payload_json, "role");
    const std::string iss = ExtractJsonString(payload_json, "iss");
    const std::int64_t iat = ExtractJsonInt64(payload_json, "iat");
    const std::int64_t exp = ExtractJsonInt64(payload_json, "exp");

    if (sub.empty() || iss != issuer_) {
        return domain::Result<JwtClaims>::Err(
            {domain::ErrorCode::Unauthorized, "Invalid JWT claims"});
    }

    const auto now_sec = clock_.NowUtc().time_since_epoch().count();
    if (now_sec >= exp) {
        return domain::Result<JwtClaims>::Err(
            {domain::ErrorCode::Unauthorized, "JWT token expired"});
    }

    const auto role_res = ParseRole(role_str);
    if (role_res.IsErr()) {
        return domain::Result<JwtClaims>::Err(role_res.Error());
    }

    return domain::Result<JwtClaims>::Ok(
        JwtClaims{domain::UserId(sub), role_res.Value(), iss, iat, exp});
}

}  // namespace seatwise::auth
