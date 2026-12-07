#pragma once

#include <chrono>
#include <string>

#include "seatwise/domain/Types.hpp"
#include "seatwise/domain/User.hpp"

namespace seatwise::auth {

struct JwtClaims {
    domain::UserId user_id;
    domain::UserRole role;
    std::string issuer;
    std::int64_t issued_at_epoch{0};
    std::int64_t expires_at_epoch{0};
};

class JwtService {
  public:
    JwtService(std::string secret,
               std::string issuer,
               std::chrono::seconds access_ttl,
               const domain::IClock& clock);

    [[nodiscard]] std::string IssueAccessToken(const domain::User& user) const;
    [[nodiscard]] domain::Result<JwtClaims> VerifyToken(std::string_view token) const;

  private:
    std::string secret_;
    std::string issuer_;
    std::chrono::seconds access_ttl_;
    const domain::IClock& clock_;
};

// Role-Based Access Control (RBAC) policy helper.
class RbacPolicy {
  public:
    [[nodiscard]] static bool CanManageEvents(domain::UserRole role) noexcept {
        return role == domain::UserRole::Organizer || role == domain::UserRole::Admin;
    }

    [[nodiscard]] static bool IsAdmin(domain::UserRole role) noexcept {
        return role == domain::UserRole::Admin;
    }
};

}  // namespace seatwise::auth
