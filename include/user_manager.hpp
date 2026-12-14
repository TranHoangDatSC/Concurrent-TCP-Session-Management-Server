
#pragma once

#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

class User {
private:
    std::string username_;
    std::string password_hash_;

public:
    User(const std::string& username, const std::string& password_hash);

    ~User() noexcept = default;

    User(const User&) = default;
    User& operator=(const User&) = default;

    const std::string& getUsername() const noexcept;
    const std::string& getPasswordHash() const noexcept;
};

class UserManager {
private:
    std::unordered_map<std::string, User> users_;
    mutable std::mutex mutex_;

    static bool isValidUsername(const std::string& username);

public:
    UserManager() = default;
    ~UserManager() noexcept = default;

    UserManager(const UserManager&) = delete;
    UserManager& operator=(const UserManager&) = delete;

    bool registerUser(
        const std::string& username,
        const std::string& password
    );

    bool authenticate(
        const std::string& username,
        const std::string& password
    ) const;

    bool userExists(const std::string& username) const;

    std::vector<std::string> getAllUsernames() const;

    bool deleteUser(const std::string& username);
};
