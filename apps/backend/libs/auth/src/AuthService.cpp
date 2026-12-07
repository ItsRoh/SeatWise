#include "seatwise/auth/AuthService.hpp"

namespace seatwise::auth {
namespace {

std::string HashRefreshToken(std::string_view raw_token) {
    const auto digest = Sha256(raw_token);
    return HexEncode(digest.data(), digest.size());
}

}  // namespace

domain::Result<AuthTokensDto> AuthApplicationService::Register(const domain::Email& email,
                                                               std::string full_name,
                                                               std::string_view password,
                                                               domain::UserRole role) {
    if (password.size() < 8) {
        return domain::Result<AuthTokensDto>::Err(
            {domain::ErrorCode::ValidationError, "Password must be at least 8 characters"});
    }
    if (repo_.FindCredentialsByEmail(email).has_value()) {
        return domain::Result<AuthTokensDto>::Err(
            {domain::ErrorCode::Conflict, "Email already registered"});
    }

    const domain::UserId user_id(GenerateRandomHex(16));
    domain::User user(user_id, email, std::move(full_name), role, clock_.NowUtc());
    const std::string password_hash = hasher_.Hash(password);

    auto created = repo_.CreateUserWithCredentials(user, password_hash);
    if (created.IsErr()) {
        return domain::Result<AuthTokensDto>::Err(created.Error());
    }
    return IssueTokenPair(user);
}

domain::Result<AuthTokensDto> AuthApplicationService::Login(const domain::Email& email,
                                                            std::string_view password) {
    const auto creds = repo_.FindCredentialsByEmail(email);
    if (!creds.has_value() || !creds->user.IsActive()) {
        return domain::Result<AuthTokensDto>::Err(
            {domain::ErrorCode::Unauthorized, "Invalid email or password"});
    }
    if (!hasher_.Verify(password, creds->password_hash)) {
        return domain::Result<AuthTokensDto>::Err(
            {domain::ErrorCode::Unauthorized, "Invalid email or password"});
    }
    return IssueTokenPair(creds->user);
}

domain::Result<AuthTokensDto> AuthApplicationService::Refresh(std::string_view raw_refresh_token) {
    if (raw_refresh_token.empty()) {
        return domain::Result<AuthTokensDto>::Err(
            {domain::ErrorCode::Unauthorized, "Refresh token is required"});
    }

    const std::string token_hash = HashRefreshToken(raw_refresh_token);
    const auto existing = repo_.FindRefreshTokenByHash(token_hash);
    if (!existing.has_value() || existing->revoked || clock_.NowUtc() >= existing->expires_at) {
        return domain::Result<AuthTokensDto>::Err(
            {domain::ErrorCode::Unauthorized, "Invalid or expired refresh token"});
    }

    const auto user = repo_.FindUserById(existing->user_id);
    if (!user.has_value() || !user->IsActive()) {
        return domain::Result<AuthTokensDto>::Err(
            {domain::ErrorCode::Unauthorized, "User account inactive"});
    }

    // Rotate refresh token: revoke old token before issuing a new pair.
    auto revoked = repo_.RevokeRefreshToken(token_hash);
    if (revoked.IsErr()) {
        return domain::Result<AuthTokensDto>::Err(revoked.Error());
    }
    return IssueTokenPair(*user);
}

domain::Result<void> AuthApplicationService::Logout(std::string_view raw_refresh_token) {
    if (raw_refresh_token.empty()) {
        return domain::Result<void>::Err(
            {domain::ErrorCode::ValidationError, "Refresh token is required"});
    }
    return repo_.RevokeRefreshToken(HashRefreshToken(raw_refresh_token));
}

domain::Result<AuthTokensDto> AuthApplicationService::IssueTokenPair(const domain::User& user) {
    const std::string access_token = jwt_.IssueAccessToken(user);
    const std::string raw_refresh = GenerateRandomHex(32);

    RefreshTokenRecord record{
        GenerateRandomHex(16),
        user.Id(),
        HashRefreshToken(raw_refresh),
        clock_.NowUtc() + refresh_ttl_,
        false,
    };
    auto saved = repo_.SaveRefreshToken(record);
    if (saved.IsErr()) {
        return domain::Result<AuthTokensDto>::Err(saved.Error());
    }

    return domain::Result<AuthTokensDto>::Ok(
        AuthTokensDto{access_token, raw_refresh, "Bearer", 900, user});
}

}  // namespace seatwise::auth
