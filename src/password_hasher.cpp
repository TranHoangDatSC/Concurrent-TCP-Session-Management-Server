#include "password_hasher.hpp"

#include <argon2.h>

#include <array>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <sys/random.h>
#include <cstdio>

namespace {

    // Argon2id configuration
    constexpr std::uint32_t TIME_COST = 3;
    constexpr std::uint32_t MEMORY_COST = 65536; // 64 MiB
    constexpr std::uint32_t PARALLELISM = 1;

    constexpr std::size_t SALT_SIZE = 16;
    constexpr std::size_t HASH_SIZE = 32;

    // Fill the buffer using Linux kernel CSPRNG.
    bool generateSalt(std::array<std::uint8_t, SALT_SIZE>& salt) {
        std::size_t total_bytes = 0;

        while (total_bytes < salt.size()) {
            const ssize_t result = getrandom(
                salt.data() + total_bytes,
                salt.size() - total_bytes,
                0
            );

            if (result < 0) {
                if (errno == EINTR) continue;

                return false;
            }

            if (result == 0) return false;
            total_bytes += static_cast<std::size_t>(result);
        }
        return true;
    }

} // namespace

std::optional<std::string> PasswordHasher::hashPassword(const std::string& password) {
    if (password.empty())
        return std::nullopt;

    if (password.size() > ARGON2_MAX_PWD_LENGTH)
        return std::nullopt;

    // Generate a cryptographically secure random salt.
    std::array<std::uint8_t, SALT_SIZE> salt{};

    if (!generateSalt(salt))
        return std::nullopt;

    // Calculate the required output buffer size.
    const std::size_t encoded_length = argon2_encodedlen(
        TIME_COST,
        MEMORY_COST,
        PARALLELISM,
        static_cast<std::uint32_t>(SALT_SIZE),
        static_cast<std::uint32_t>(HASH_SIZE),
        Argon2_id
    );

    if (encoded_length == 0)
        return std::nullopt;

    std::string encoded_hash(encoded_length, '\0');

    // Generate an Argon2id encoded password hash.
    const int result = argon2id_hash_encoded(
        TIME_COST,
        MEMORY_COST,
        PARALLELISM,
        password.data(),
        password.size(),
        salt.data(),
        salt.size(),
        HASH_SIZE,
        encoded_hash.data(),
        encoded_hash.size()
    );

    if (result != ARGON2_OK)
        return std::nullopt;

    // Remove unused null characters from the output buffer.
    encoded_hash.resize(std::strlen(encoded_hash.c_str()));

    return encoded_hash;
}

bool PasswordHasher::verifyPassword(const std::string& password, const std::string& password_hash) {
    if (password.empty() || password_hash.empty())
        return false;

    if (password.size() > ARGON2_MAX_PWD_LENGTH)
        return false;

    const int result = argon2id_verify(
        password_hash.c_str(),
        password.data(),
        password.size()
    );

    return result == ARGON2_OK;
}

bool PasswordHasher::needsRehash(const std::string& password_hash) {
    if (password_hash.empty())
        return true;

    unsigned int version = 0;
    unsigned int memory_cost = 0;
    unsigned int time_cost = 0;
    unsigned int parallelism = 0;

    const int parsed = std::sscanf(
        password_hash.c_str(),
        "$argon2id$v=%u$m=%u,t=%u,p=%u$",
        &version,
        &memory_cost,
        &time_cost,
        &parallelism
    );

    if (parsed != 4) {
        return true;
    }

    return version != ARGON2_VERSION_13 ||
        memory_cost != MEMORY_COST ||
        time_cost != TIME_COST ||
        parallelism != PARALLELISM;
}
