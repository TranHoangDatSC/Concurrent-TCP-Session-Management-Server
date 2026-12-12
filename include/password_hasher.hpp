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
