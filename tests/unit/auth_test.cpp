#include <gtest/gtest.h>

#include <chrono>
#include <map>

#include "seatwise/auth/AuthService.hpp"

namespace {

using namespace seatwise::auth;
using namespace seatwise::domain;

class FakeClock final : public IClock {
  public:
    explicit FakeClock(UtcTimePoint initial) : now_(initial) {}
    [[nodiscard]] UtcTimePoint NowUtc() const override { return now_; }
    void Advance(std::chrono::seconds delta) { now_ += delta; }

  private:
    UtcTimePoint now_;
};

class InMemoryAuthRepository final : public IAuthRepository {
  public:
    Result<void> CreateUserWithCredentials(const User& user,
                                           const std::string& password_hash) override {
        users_.insert_or_assign(user.Id().Value(), StoredUserCredentials{user, password_hash});
        return Result<void>::Ok();
    }

    [[nodiscard]] std::optional<StoredUserCredentials> FindCredentialsByEmail(
        const Email& email) const override {
        for (const auto& [_, creds] : users_) {
            if (creds.user.GetEmail() == email) return creds;
        }
        return std::nullopt;
    }

    [[nodiscard]] std::optional<User> FindUserById(const UserId& id) const override {
        auto it = users_.find(id.Value());
        return it == users_.end() ? std::nullopt : std::optional<User>(it->second.user);
    }

    Result<void> SaveRefreshToken(const RefreshTokenRecord& record) override {
        tokens_.insert_or_assign(record.token_hash, record);
        return Result<void>::Ok();
    }

    [[nodiscard]] std::optional<RefreshTokenRecord> FindRefreshTokenByHash(
        const std::string& token_hash) const override {
        auto it = tokens_.find(token_hash);
        return it == tokens_.end() ? std::nullopt : std::optional<RefreshTokenRecord>(it->second);
    }

    Result<void> RevokeRefreshToken(const std::string& token_hash) override {
        auto it = tokens_.find(token_hash);
        if (it != tokens_.end()) {
            it->second.revoked = true;
        }
        return Result<void>::Ok();
    }

  private:
    std::map<std::string, StoredUserCredentials> users_;
    std::map<std::string, RefreshTokenRecord> tokens_;
};

TEST(CryptoTest, HashesAndVerifiesPasswordsWithRandomSalt) {
    Pbkdf2PasswordHasher hasher;
    const std::string h1 = hasher.Hash("SuperSecret123!");
    const std::string h2 = hasher.Hash("SuperSecret123!");

    EXPECT_NE(h1, h2);
    EXPECT_TRUE(hasher.Verify("SuperSecret123!", h1));
    EXPECT_TRUE(hasher.Verify("SuperSecret123!", h2));
    EXPECT_FALSE(hasher.Verify("WrongPassword!", h1));
}

TEST(JwtServiceTest, IssuesVerifiesAndRejectsTamperedOrExpiredTokens) {
    FakeClock clock(UtcTimePoint(std::chrono::seconds(1'700'000'000)));
    JwtService jwt("test_secret_key_minimum_32_characters_long",
                   "seatwise.local",
                   std::chrono::seconds(900),
                   clock);

    User user(UserId("u-123"),
              Email("org@seatwise.dev"),
              "Organizer",
              UserRole::Organizer,
              clock.NowUtc());
    const std::string token = jwt.IssueAccessToken(user);

    const auto verified = jwt.VerifyToken(token);
    ASSERT_TRUE(verified.IsOk());
    EXPECT_EQ(verified.Value().user_id, UserId("u-123"));
    EXPECT_EQ(verified.Value().role, UserRole::Organizer);

    // Tamper signature
    std::string tampered = token;
    tampered.back() = (tampered.back() == 'a') ? 'b' : 'a';
    EXPECT_EQ(jwt.VerifyToken(tampered).Error().code, ErrorCode::Unauthorized);

    // Advance clock past TTL
    clock.Advance(std::chrono::seconds(901));
    EXPECT_EQ(jwt.VerifyToken(token).Error().code, ErrorCode::Unauthorized);
}

TEST(RbacPolicyTest, EnforcesOrganizerAndAdminPermissions) {
    EXPECT_FALSE(RbacPolicy::CanManageEvents(UserRole::Customer));
    EXPECT_TRUE(RbacPolicy::CanManageEvents(UserRole::Organizer));
    EXPECT_TRUE(RbacPolicy::CanManageEvents(UserRole::Admin));
    EXPECT_FALSE(RbacPolicy::IsAdmin(UserRole::Organizer));
    EXPECT_TRUE(RbacPolicy::IsAdmin(UserRole::Admin));
}

TEST(AuthApplicationServiceTest, RegisterLoginRefreshRotationAndLogout) {
    FakeClock clock(UtcTimePoint(std::chrono::seconds(1'700'000'000)));
    InMemoryAuthRepository repo;
    Pbkdf2PasswordHasher hasher;
    JwtService jwt("test_secret_key_minimum_32_characters_long",
                   "seatwise.local",
                   std::chrono::seconds(900),
                   clock);
    AuthApplicationService svc(repo, hasher, jwt, clock);

    // Register
    auto reg = svc.Register(Email("alice@example.com"), "Alice", "StrongPass123!");
    ASSERT_TRUE(reg.IsOk());
    EXPECT_FALSE(reg.Value().access_token.empty());
    EXPECT_FALSE(reg.Value().refresh_token.empty());

    // Duplicate email rejected
    auto dup = svc.Register(Email("alice@example.com"), "Alice 2", "StrongPass123!");
    ASSERT_TRUE(dup.IsErr());
    EXPECT_EQ(dup.Error().code, ErrorCode::Conflict);

    // Wrong password rejected
    auto bad_login = svc.Login(Email("alice@example.com"), "WrongPass");
    ASSERT_TRUE(bad_login.IsErr());
    EXPECT_EQ(bad_login.Error().code, ErrorCode::Unauthorized);

    // Valid login
    auto login = svc.Login(Email("alice@example.com"), "StrongPass123!");
    ASSERT_TRUE(login.IsOk());

    // Refresh rotates token; old refresh token is revoked
    const std::string first_refresh = login.Value().refresh_token;
    auto refreshed = svc.Refresh(first_refresh);
    ASSERT_TRUE(refreshed.IsOk());
    EXPECT_NE(refreshed.Value().refresh_token, first_refresh);
    EXPECT_EQ(svc.Refresh(first_refresh).Error().code, ErrorCode::Unauthorized);

    // Logout revokes active refresh token
    ASSERT_TRUE(svc.Logout(refreshed.Value().refresh_token).IsOk());
    EXPECT_EQ(svc.Refresh(refreshed.Value().refresh_token).Error().code, ErrorCode::Unauthorized);
}

}  // namespace
