// Password-hash tests - security regression checks for account credentials.
#include "test_helpers.h"
#include "password_hasher.h"

int main() {
    TestRunner t;
    std::cout << "=== Password hashing tests ===\n";

    const std::string hash = PasswordHasher::hash("correct-horse-battery-staple");
    t.check(hash.rfind("pbkdf2-sha256$100000$", 0) == 0,
            "new password uses PBKDF2-HMAC-SHA256 format");
    t.check(PasswordHasher::verify("correct-horse-battery-staple", hash),
            "correct password verifies");
    t.check(!PasswordHasher::verify("wrong-password", hash),
            "wrong password is rejected");
    t.check(!PasswordHasher::needsUpgrade(hash),
            "new PBKDF2 hash does not require upgrade");

    const std::string legacy = "50f338f866ee2cc01c0002bb3dce50f93fae5ba45bf7a3b1967025a3d4cf9a72";
    t.check(PasswordHasher::verify("voter1pass", legacy),
            "legacy demo SHA-256 password remains usable once");
    t.check(PasswordHasher::needsUpgrade(legacy),
            "legacy hash is flagged for automatic upgrade");
    return t.summary("Password hashing");
}
