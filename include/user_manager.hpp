
#pragma once

#include <string>
#include <unordered_map>
#include <mutex>

class User {
private:
    std::string username_;
    std::string password_;

public:
    User(const std::string& username,
        const std::string& password);

    ~User() noexcept = default;

    const std::string& getUsername() const noexcept;

    bool verifyPassword(
        const std::string& input_password
    ) const;
};

class UserManager {
private:
    std::unordered_map<std::string, User> users_;

    // Allows const functions to lock the mutex
    mutable std::mutex mutex_;

public:
    UserManager();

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

    bool userExists(
        const std::string& username
    ) const;
};
