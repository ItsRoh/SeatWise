#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace seatwise::auth {

std::array<std::uint8_t, 32> Sha256(std::string_view data);
std::array<std::uint8_t, 32> HmacSha256(std::string_view key, std::string_view data);

std::string Base64UrlEncode(const std::uint8_t* data, std::size_t len);
std::string Base64UrlEncode(std::string_view data);
std::string Base64UrlDecode(std::string_view encoded);

std::string HexEncode(const std::uint8_t* data, std::size_t len);
bool ConstantTimeEquals(std::string_view a, std::string_view b);
std::string GenerateRandomHex(std::size_t num_bytes);

class IPasswordHasher {
  public:
    virtual ~IPasswordHasher() = default;
    [[nodiscard]] virtual std::string Hash(std::string_view password) const = 0;
    [[nodiscard]] virtual bool Verify(std::string_view password,
                                      std::string_view stored_hash) const = 0;
};

// PBKDF2-HMAC-SHA256 password hasher (100,000 iterations, 16-byte random salt).
class Pbkdf2PasswordHasher final : public IPasswordHasher {
  public:
    static constexpr std::uint32_t kDefaultIterations = 100000;

    [[nodiscard]] std::string Hash(std::string_view password) const override;
    [[nodiscard]] bool Verify(std::string_view password,
                              std::string_view stored_hash) const override;
};

}  // namespace seatwise::auth
