#include "seatwise/auth/Crypto.hpp"

#include <algorithm>
#include <cstring>
#include <random>
#include <sstream>
#include <stdexcept>

namespace seatwise::auth {
namespace {

constexpr std::array<std::uint32_t, 64> kSha256K = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U,
    0xab1c5ed5U, 0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU,
    0x9bdc06a7U, 0xc19bf174U, 0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU,
    0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU, 0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U,
    0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U, 0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU,
    0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U, 0xa2bfe8a1U, 0xa81a664bU,
    0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U, 0x19a4c116U,
    0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U,
    0xc67178f2U};

constexpr std::uint32_t RotR(std::uint32_t x, std::uint32_t n) noexcept {
    return (x >> n) | (x << (32U - n));
}

}  // namespace

std::array<std::uint8_t, 32> Sha256(std::string_view data) {
    std::array<std::uint32_t, 8> state = {0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
                                          0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U};

    std::vector<std::uint8_t> msg(data.begin(), data.end());
    const std::uint64_t bit_len = static_cast<std::uint64_t>(msg.size()) * 8ULL;
    msg.push_back(0x80U);
    while ((msg.size() % 64U) != 56U) {
        msg.push_back(0x00U);
    }
    for (int i = 7; i >= 0; --i) {
        msg.push_back(static_cast<std::uint8_t>((bit_len >> (i * 8)) & 0xffU));
    }

    for (std::size_t chunk = 0; chunk < msg.size(); chunk += 64) {
        std::array<std::uint32_t, 64> w{};
        for (std::size_t i = 0; i < 16; ++i) {
            w[i] = (static_cast<std::uint32_t>(msg[chunk + i * 4]) << 24U) |
                   (static_cast<std::uint32_t>(msg[chunk + i * 4 + 1]) << 16U) |
                   (static_cast<std::uint32_t>(msg[chunk + i * 4 + 2]) << 8U) |
                   static_cast<std::uint32_t>(msg[chunk + i * 4 + 3]);
        }
        for (std::size_t i = 16; i < 64; ++i) {
            const std::uint32_t s0 = RotR(w[i - 15], 7) ^ RotR(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = RotR(w[i - 2], 17) ^ RotR(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }

        std::uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
        std::uint32_t e = state[4], f = state[5], g = state[6], h = state[7];

        for (std::size_t i = 0; i < 64; ++i) {
            const std::uint32_t S1 = RotR(e, 6) ^ RotR(e, 11) ^ RotR(e, 25);
            const std::uint32_t ch = (e & f) ^ ((~e) & g);
            const std::uint32_t temp1 = h + S1 + ch + kSha256K[i] + w[i];
            const std::uint32_t S0 = RotR(a, 2) ^ RotR(a, 13) ^ RotR(a, 22);
            const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t temp2 = S0 + maj;

            h = g;
            g = f;
            f = e;
            e = d + temp1;
            d = c;
            c = b;
            b = a;
            a = temp1 + temp2;
        }

        state[0] += a;
        state[1] += b;
        state[2] += c;
        state[3] += d;
        state[4] += e;
        state[5] += f;
        state[6] += g;
        state[7] += h;
    }

    std::array<std::uint8_t, 32> digest{};
    for (std::size_t i = 0; i < 8; ++i) {
        digest[i * 4] = static_cast<std::uint8_t>((state[i] >> 24U) & 0xffU);
        digest[i * 4 + 1] = static_cast<std::uint8_t>((state[i] >> 16U) & 0xffU);
        digest[i * 4 + 2] = static_cast<std::uint8_t>((state[i] >> 8U) & 0xffU);
        digest[i * 4 + 3] = static_cast<std::uint8_t>(state[i] & 0xffU);
    }
    return digest;
}

std::array<std::uint8_t, 32> HmacSha256(std::string_view key, std::string_view data) {
    std::array<std::uint8_t, 64> key_block{};
    if (key.size() > 64) {
        const auto hashed = Sha256(key);
        std::copy(hashed.begin(), hashed.end(), key_block.begin());
    } else {
        std::copy(key.begin(), key.end(), key_block.begin());
    }

    std::string inner_input;
    inner_input.resize(64 + data.size());
    for (std::size_t i = 0; i < 64; ++i) {
        inner_input[i] = static_cast<char>(key_block[i] ^ 0x36U);
    }
    std::copy(data.begin(), data.end(), inner_input.begin() + 64);
    const auto inner_hash = Sha256(inner_input);

    std::string outer_input;
    outer_input.resize(64 + 32);
    for (std::size_t i = 0; i < 64; ++i) {
        outer_input[i] = static_cast<char>(key_block[i] ^ 0x5cU);
    }
    std::copy(inner_hash.begin(), inner_hash.end(), outer_input.begin() + 64);
    return Sha256(outer_input);
}

std::string Base64UrlEncode(const std::uint8_t* data, std::size_t len) {
    static constexpr char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    for (std::size_t i = 0; i < len; i += 3) {
        const std::uint32_t b0 = data[i];
        const std::uint32_t b1 = (i + 1 < len) ? data[i + 1] : 0;
        const std::uint32_t b2 = (i + 2 < len) ? data[i + 2] : 0;
        const std::uint32_t triple = (b0 << 16U) | (b1 << 8U) | b2;
        out.push_back(kAlphabet[(triple >> 18U) & 0x3fU]);
        out.push_back(kAlphabet[(triple >> 12U) & 0x3fU]);
        if (i + 1 < len) out.push_back(kAlphabet[(triple >> 6U) & 0x3fU]);
        if (i + 2 < len) out.push_back(kAlphabet[triple & 0x3fU]);
    }
    return out;
}

std::string Base64UrlEncode(std::string_view data) {
    return Base64UrlEncode(reinterpret_cast<const std::uint8_t*>(data.data()), data.size());
}

std::string Base64UrlDecode(std::string_view encoded) {
    auto decode_char = [](unsigned char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '-') return 62;
        if (c == '_') return 63;
        return -1;
    };

    std::string out;
    std::uint32_t val = 0;
    int valb = -8;
    for (unsigned char c : encoded) {
        if (c == '=') break;
        const int d = decode_char(c);
        if (d == -1) return "";
        val = (val << 6U) + static_cast<std::uint32_t>(d);
        valb += 6;
        if (valb >= 0) {
            out.push_back(static_cast<char>((val >> static_cast<unsigned>(valb)) & 0xffU));
            valb -= 8;
        }
    }
    return out;
}

std::string HexEncode(const std::uint8_t* data, std::size_t len) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(len * 2);
    for (std::size_t i = 0; i < len; ++i) {
        out.push_back(kHex[(data[i] >> 4U) & 0x0fU]);
        out.push_back(kHex[data[i] & 0x0fU]);
    }
    return out;
}

bool ConstantTimeEquals(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    std::uint8_t diff = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        diff = static_cast<std::uint8_t>(
            diff | static_cast<std::uint8_t>(static_cast<std::uint8_t>(a[i]) ^
                                             static_cast<std::uint8_t>(b[i])));
    }
    return diff == 0;
}

std::string GenerateRandomHex(std::size_t num_bytes) {
    std::random_device rd;
    std::vector<std::uint8_t> buf(num_bytes);
    for (std::size_t i = 0; i < num_bytes; ++i) {
        buf[i] = static_cast<std::uint8_t>(rd() & 0xffU);
    }
    return HexEncode(buf.data(), buf.size());
}

namespace {

std::array<std::uint8_t, 32> Pbkdf2Sha256(std::string_view password,
                                          std::string_view salt,
                                          std::uint32_t iterations) {
    std::string msg(salt);
    msg.push_back(0);
    msg.push_back(0);
    msg.push_back(0);
    msg.push_back(1);

    auto u = HmacSha256(password, msg);
    auto out = u;
    for (std::uint32_t i = 1; i < iterations; ++i) {
        u = HmacSha256(
            password, std::string_view(reinterpret_cast<const char*>(u.data()), u.size()));
        for (std::size_t j = 0; j < 32; ++j) {
            out[j] ^= u[j];
        }
    }
    return out;
}

}  // namespace

std::string Pbkdf2PasswordHasher::Hash(std::string_view password) const {
    const std::string salt = GenerateRandomHex(16);
    const auto dk = Pbkdf2Sha256(password, salt, kDefaultIterations);
    return "pbkdf2_sha256$" + std::to_string(kDefaultIterations) + "$" + salt + "$" +
           HexEncode(dk.data(), dk.size());
}

bool Pbkdf2PasswordHasher::Verify(std::string_view password,
                                  std::string_view stored_hash) const {
    std::istringstream iss{std::string(stored_hash)};
    std::string algo, iter_str, salt, expected_hex;
    if (!std::getline(iss, algo, '$') || !std::getline(iss, iter_str, '$') ||
        !std::getline(iss, salt, '$') || !std::getline(iss, expected_hex, '$')) {
        return false;
    }
    if (algo != "pbkdf2_sha256") return false;
    const auto iterations = static_cast<std::uint32_t>(std::stoul(iter_str));
    const auto dk = Pbkdf2Sha256(password, salt, iterations);
    const std::string actual_hex = HexEncode(dk.data(), dk.size());
    return ConstantTimeEquals(actual_hex, expected_hex);
}

}  // namespace seatwise::auth
