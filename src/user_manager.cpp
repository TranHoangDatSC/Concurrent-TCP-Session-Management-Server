
#include "user_manager.hpp"
#include "password_hasher.hpp"

#include <cctype>
#include <optional>
#include <utility>
#include <algorithm>

// User implementation
User::User(const std::string& username, const std::string& password_hash)
    : username_(username),
    password_hash_(password_hash) {
}

const std::string& User::getUsername() const noexcept {
    return username_;
}

const std::string& User::getPasswordHash() const noexcept {
    return password_hash_;
}

// UserManager implementation
bool UserManager::isValidUsername(const std::string& username) {
    if (username.empty() || username.size() > 32)
        return false;

    for (unsigned char ch : username) {
        if (!std::isalnum(ch) &&
            ch != '_' &&
            ch != '-' &&
            ch != '.') {
            return false;
        }
    }

    return true;
}

bool UserManager::registerUser(const std::string& username, const std::string& password) {
    if (!isValidUsername(username) || password.empty())
        return false;

    // Hash outside the mutex because Argon2 is computationally expensive.
    PasswordHasher hasher;
    const std::optional<std::string> password_hash =
        hasher.hashPassword(password);

    if (!password_hash.has_value())
        return false;

    // Only one concurrent registration can insert this username.
    std::lock_guard<std::mutex> lock(mutex_);

    const auto [it, inserted] = users_.try_emplace(
        username,
        username,
        *password_hash
    );

    return inserted;
}

bool UserManager::authenticate(const std::string& username, const std::string& password) const {
    if (!isValidUsername(username) || password.empty())
        return false;

    std::string stored_hash;

    {
        // Copy the hash while protected by the mutex.
        std::lock_guard<std::mutex> lock(mutex_);

        const auto it = users_.find(username);

        if (it == users_.end()) {
            return false;
        }

        stored_hash = it->second.getPasswordHash();
    }

    // Argon2 verification runs outside the mutex.
    PasswordHasher hasher;
    return hasher.verifyPassword(password, stored_hash);
}

bool UserManager::userExists(const std::string& username) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return users_.find(username) != users_.end();
}

std::vector<std::string> UserManager::getAllUsernames() const {
    std::vector<std::string> usernames;

    std::lock_guard<std::mutex> lock(mutex_);

    // Retain and save != Reverse
    // Count the number of users here
    usernames.reserve(users_.size());

    for (const auto& entry : users_)
        usernames.push_back(entry.first); // Just take `username`

    std::sort(usernames.begin(), usernames.end());

    return usernames;
}

bool UserManager::deleteUser(const std::string& username) {
    std::lock_guard<std::mutex> lock(mutex_);
    return users_.erase(username) > 0;
}
