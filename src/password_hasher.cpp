#include "password_hasher.h"

#include "picosha2.h"

#include <array>
#include <random>
#include <sstream>
#include <vector>

namespace {
constexpr int ITERATIONS = 100000;
using Bytes = std::vector<unsigned char>;

Bytes sha256(const Bytes& value) {
    Bytes digest(picosha2::k_digest_size);
    picosha2::hash256(value, digest);
    return digest;
}

Bytes hmacSha256(const Bytes& keyInput, const Bytes& message) {
    Bytes key = keyInput;
    if (key.size() > 64) key = sha256(key);
    key.resize(64, 0);
    Bytes inner(64), outer(64);
    for (size_t i = 0; i < 64; ++i) {
        inner[i] = static_cast<unsigned char>(key[i] ^ 0x36);
        outer[i] = static_cast<unsigned char>(key[i] ^ 0x5c);
    }
    inner.insert(inner.end(), message.begin(), message.end());
    const Bytes innerHash = sha256(inner);
    outer.insert(outer.end(), innerHash.begin(), innerHash.end());
    return sha256(outer);
}

Bytes pbkdf2(const std::string& password, const Bytes& salt) {
    Bytes key(password.begin(), password.end());
    Bytes message = salt;
    message.insert(message.end(), {0, 0, 0, 1});
    Bytes u = hmacSha256(key, message);
    Bytes output = u;
    for (int round = 1; round < ITERATIONS; ++round) {
        u = hmacSha256(key, u);
        for (size_t i = 0; i < output.size(); ++i) output[i] ^= u[i];
    }
    return output;
}

Bytes randomSalt() {
    std::random_device device;
    std::mt19937_64 engine(device());
    Bytes salt(16);
    for (auto& byte : salt) byte = static_cast<unsigned char>(engine() & 0xff);
    return salt;
}

bool constantTimeEqual(const std::string& left, const std::string& right) {
    if (left.size() != right.size()) return false;
    unsigned char different = 0;
    for (size_t i = 0; i < left.size(); ++i)
        different |= static_cast<unsigned char>(left[i] ^ right[i]);
    return different == 0;
}

bool splitPbkdf2Hash(const std::string& stored, std::string& saltHex, std::string& digestHex) {
    const std::string prefix = "pbkdf2-sha256$100000$";
    if (stored.rfind(prefix, 0) != 0) return false;
    const auto finalSeparator = stored.find('$', prefix.size());
    if (finalSeparator == std::string::npos) return false;
    saltHex = stored.substr(prefix.size(), finalSeparator - prefix.size());
    digestHex = stored.substr(finalSeparator + 1);
    return saltHex.size() == 32 && digestHex.size() == 64;
}

Bytes hexToBytes(const std::string& hex) {
    Bytes bytes;
    bytes.reserve(hex.size() / 2);
    for (size_t i = 0; i < hex.size(); i += 2) {
        const auto value = static_cast<unsigned char>(std::stoul(hex.substr(i, 2), nullptr, 16));
        bytes.push_back(value);
    }
    return bytes;
}
}

std::string PasswordHasher::hash(const std::string& password) {
    const Bytes salt = randomSalt();
    return "pbkdf2-sha256$100000$" + picosha2::bytes_to_hex_string(salt) + "$" +
        picosha2::bytes_to_hex_string(pbkdf2(password, salt));
}

bool PasswordHasher::verify(const std::string& password, const std::string& storedHash) {
    std::string saltHex, digestHex;
    if (splitPbkdf2Hash(storedHash, saltHex, digestHex)) {
        try {
            const auto expected = picosha2::bytes_to_hex_string(pbkdf2(password, hexToBytes(saltHex)));
            return constantTimeEqual(expected, digestHex);
        } catch (...) { return false; }
    }
    // Compatibility for the original demo accounts. A successful legacy
    // sign-in is rehashed in the server route immediately afterwards.
    return constantTimeEqual(picosha2::hash256_hex_string(password), storedHash);
}

bool PasswordHasher::needsUpgrade(const std::string& storedHash) {
    return storedHash.rfind("pbkdf2-sha256$100000$", 0) != 0;
}

std::string PasswordHasher::tokenHash(const std::string& token) {
    return picosha2::hash256_hex_string(token);
}
