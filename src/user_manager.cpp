
#include "user_manager.hpp"

#include <utility>

// User implementation

User::User(
    const std::string& username,
    const std::string& password
)
    : username_(username),
    password_(password) {
}

const std::string& User::getUsername() const noexcept {
    return username_;
}

bool User::verifyPassword(
    const std::string& input_password
) const {
    return password_ == input_password;
}

// UserManager implementation

UserManager::UserManager() {
    // Create an initial test account
    users_.try_emplace("dat", "dat", "123456");
}

bool UserManager::registerUser(
    const std::string& username,
    const std::string& password
) {
    if (username.empty() || password.empty()) {
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);

    // Check whether the username already exists
    if (users_.find(username) != users_.end()) {
        return false;
    }

    // Construct and insert the new user
    users_.try_emplace(username, username, password);

    return true;
}

bool UserManager::authenticate(
    const std::string& username,
    const std::string& password
) const {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = users_.find(username);

    if (it == users_.end()) {
        return false;
    }

    return it->second.verifyPassword(password);
}

bool UserManager::userExists(
    const std::string& username
) const {
    std::lock_guard<std::mutex> lock(mutex_);

    return users_.find(username) != users_.end();
}
