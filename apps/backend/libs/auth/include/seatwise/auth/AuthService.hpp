#pragma once

#include <chrono>
#include <optional>
#include <string>

#include "seatwise/auth/Crypto.hpp"
#include "seatwise/auth/JwtService.hpp"
#include "seatwise/domain/Types.hpp"
#include "seatwise/domain/User.hpp"

namespace seatwise::auth {

struct StoredUserCredentials {
    domain::User user;
    std::string password_hash;
};

struct RefreshTokenRecord {
    std::string id;
    domain::UserId user_id;
    std::string token_hash;
    domain::UtcTimePoint expires_at;
    bool revoked{false};
};

class IAuthRepository {
  public:
    virtual ~IAuthRepository() = default;
    virtual domain::Result<void> CreateUserWithCredentials(const domain::User& user,
                                                           const std::string& password_hash) = 0;
    [[nodiscard]] virtual std::optional<StoredUserCredentials> FindCredentialsByEmail(
        const domain::Email& email) const = 0;
    [[nodiscard]] virtual std::optional<domain::User> FindUserById(
        const domain::UserId& id) const = 0;

    virtual domain::Result<void> SaveRefreshToken(const RefreshTokenRecord& record) = 0;
    [[nodiscard]] virtual std::optional<RefreshTokenRecord> FindRefreshTokenByHash(
        const std::string& token_hash) const = 0;
    virtual domain::Result<void> RevokeRefreshToken(const std::string& token_hash) = 0;
};

struct AuthTokensDto {
    std::string access_token;
    std::string refresh_token;
    std::string token_type{"Bearer"};
    std::int64_t expires_in_seconds{900};
    domain::User user;
};

class AuthApplicationService {
  public:
    AuthApplicationService(IAuthRepository& repo,
                           const IPasswordHasher& hasher,
                           const JwtService& jwt,
                           const domain::IClock& clock,
                           std::chrono::seconds refresh_ttl = std::chrono::hours(24 * 7))
        : repo_(repo),
          hasher_(hasher),
          jwt_(jwt),
          clock_(clock),
          refresh_ttl_(refresh_ttl) {}

    domain::Result<AuthTokensDto> Register(const domain::Email& email,
                                           std::string full_name,
                                           std::string_view password,
                                           domain::UserRole role = domain::UserRole::Customer);

    domain::Result<AuthTokensDto> Login(const domain::Email& email, std::string_view password);

    domain::Result<AuthTokensDto> Refresh(std::string_view raw_refresh_token);

    domain::Result<void> Logout(std::string_view raw_refresh_token);

  private:
    domain::Result<AuthTokensDto> IssueTokenPair(const domain::User& user);

    IAuthRepository& repo_;
    const IPasswordHasher& hasher_;
    const JwtService& jwt_;
    const domain::IClock& clock_;
    std::chrono::seconds refresh_ttl_;
};

}  // namespace seatwise::auth
