// password_hasher.h - password storage for the HTTP application.
#pragma once

#include <string>

class PasswordHasher {
public:
    // New records use PBKDF2-HMAC-SHA256 with a unique random salt.
    static std::string hash(const std::string& password);
    static bool verify(const std::string& password, const std::string& storedHash);
    static bool needsUpgrade(const std::string& storedHash);

    // Reset tokens are random and short-lived. A fast SHA-256 digest is
    // appropriate here because the token itself has 256 bits of entropy.
    static std::string tokenHash(const std::string& token);
};
