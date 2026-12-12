#include "password_hasher.hpp"

#include <argon2.h>

#include <array>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace {

    int passed = 0;
    int failed = 0;

    void check(bool condition, const std::string& test_name) {
        if (condition) {
            std::cout << "[PASS] " << test_name << '\n';
            ++passed;
        }
        else {
            std::cout << "[FAIL] " << test_name << '\n';
            ++failed;
        }
    }

    // Create an encoded Argon2id hash with old parameters.
    // This is only for testing needsRehash().
    std::string createLegacyHash() {
        constexpr std::uint32_t old_time_cost = 1;
        constexpr std::uint32_t old_memory_cost = 8192;
        constexpr std::uint32_t parallelism = 1;

        constexpr std::size_t salt_size = 16;
        constexpr std::size_t hash_size = 32;

        const std::array<std::uint8_t, salt_size> salt = {
            1, 2, 3, 4, 5, 6, 7, 8,
            9, 10, 11, 12, 13, 14, 15, 16
        };

        const std::size_t encoded_length = argon2_encodedlen(
            old_time_cost,
            old_memory_cost,
            parallelism,
            static_cast<std::uint32_t>(salt_size),
            static_cast<std::uint32_t>(hash_size),
            Argon2_id
        );

        std::string encoded_hash(encoded_length, '\0');

        const std::string password = "legacy_password";

        const int result = argon2id_hash_encoded(
            old_time_cost,
            old_memory_cost,
            parallelism,
            password.data(),
            password.size(),
            salt.data(),
            salt.size(),
            hash_size,
            encoded_hash.data(),
            encoded_hash.size()
        );

        if (result != ARGON2_OK) return {};

        encoded_hash.resize(std::char_traits<char>::length(
            encoded_hash.c_str()
        ));

        return encoded_hash;
    }

} // namespace

int main() {
    const std::string password = "CTSMS_StrongPassword123!";

    std::cout << "\n========== PasswordHasher Tests ==========\n\n";

    // Test 1: Hash a valid password.
    auto hash1 = PasswordHasher::hashPassword(password);

    check(
        hash1.has_value(),
        "Hash a valid password"
    );

    if (!hash1.has_value()) {
        std::cout << "\nCannot continue tests without a valid hash.\n";
        return 1;
    }

    // Test 2: Check encoded hash format.
    check(
        hash1->find("$argon2id$") == 0,
        "Encoded hash uses Argon2id"
    );

    // Test 3: Hash the same password again.
    auto hash2 = PasswordHasher::hashPassword(password);

    check(
        hash2.has_value(),
        "Hash the same password again"
    );

    // Test 4: Different salts should produce different hashes.
    if (hash2.has_value()) {
        check(
            *hash1 != *hash2,
            "Same password produces different hashes"
        );
    }

    // Test 5: Verify the correct password.
    check(
        PasswordHasher::verifyPassword(password, *hash1),
        "Verify the correct password"
    );

    // Test 6: Reject an incorrect password.
    check(
        !PasswordHasher::verifyPassword("WrongPassword123!", *hash1),
        "Reject an incorrect password"
    );

    // Test 7: Reject an empty password during hashing.
    check(
        !PasswordHasher::hashPassword("").has_value(),
        "Reject an empty password during hashing"
    );

    // Test 8: Reject an empty password during verification.
    check(
        !PasswordHasher::verifyPassword("", *hash1),
        "Reject an empty password during verification"
    );

    // Test 9: Reject an empty encoded hash.
    check(
        !PasswordHasher::verifyPassword(password, ""),
        "Reject an empty encoded hash"
    );

    // Test 10: Reject a malformed encoded hash.
    check(
        !PasswordHasher::verifyPassword(password, "invalid_hash"),
        "Reject a malformed encoded hash"
    );

    // Test 11: Current hash should not need rehashing.
    check(
        !PasswordHasher::needsRehash(*hash1),
        "Current hash does not need rehashing"
    );

    // Test 12: Empty hash should need rehashing.
    check(
        PasswordHasher::needsRehash(""),
        "Empty hash needs rehashing"
    );

    // Test 13: Legacy hash should need rehashing.
    const std::string legacy_hash = createLegacyHash();

    check(
        !legacy_hash.empty(),
        "Create a legacy hash for testing"
    );

    if (!legacy_hash.empty()) {
        check(
            PasswordHasher::needsRehash(legacy_hash),
            "Legacy hash needs rehashing"
        );
    }

    std::cout << "\n========== Test Summary ==========\n";
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';

    return failed == 0 ? 0 : 1;
}
