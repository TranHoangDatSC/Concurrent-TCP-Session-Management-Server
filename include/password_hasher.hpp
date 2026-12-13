#pragma once

#include <optional>
#include <string>


// Stateless utility class:
// All methods are `static` and can be called without instantiation
class PasswordHasher {
public:
    static std::optional<std::string> hashPassword(const std::string& password);

    static bool verifyPassword(const std::string& password, const std::string& password_hash);

    static bool needsRehash(const std::string& password_hash);
};

/**
 * Notes:
    1. Transport security: Argon2id only protects passwords at rest, not in transit.
        LOGIN|username|password currently sends plaintext passwords over TCP, and CTSMS
        lacks transport security (only auth and session management are in place).
        Next phase: integrate TLS via OpenSSL.
    2. Rate limiting & concurrency: Repeated failed LOGIN attempts can exhaust Argon2id
        resources. MAX_CLIENTS = 20 caps connections, not password-guess rate.
        Add failed-login rate limiting and cap concurrent verification tasks.
 */
