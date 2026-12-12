
#include "session_manager.hpp"

#include <utility>

std::string SessionManager::generateUniqueSessionID() {
    static thread_local std::mt19937_64 rng{
        std::random_device{}()
    };

    std::uniform_int_distribution<std::uint64_t> dist;
    std::string candidate;

    do {
        ++next_session_id_;

        candidate = "sess_"
            + std::to_string(next_session_id_)
            + "_"
            + std::to_string(dist(rng));

    } while (sessions_.find(candidate) != sessions_.end());

    return candidate;
}

std::optional<std::string> SessionManager::createSession(const std::string& username) {
    if (username.empty())
        return std::nullopt;

    std::lock_guard<std::mutex> lock(mutex_);

    // Prevent one user from having multiple active sessions
    if (user_sessions_.find(username) != user_sessions_.end())
        return std::nullopt;

    const std::string session_id = generateUniqueSessionID();

    Session new_session{
        session_id,
        username,
        std::chrono::system_clock::now()
    };

    sessions_.emplace(session_id, new_session);

    user_sessions_.emplace(username, session_id);

    return session_id;
}

std::optional<Session> SessionManager::findSession(const std::string& session_id) const {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = sessions_.find(session_id);

    if (it == sessions_.end())
        return std::nullopt;

    return it->second;
}

bool SessionManager::isUserLoggedIn(const std::string& username) const {
    std::lock_guard<std::mutex> lock(mutex_);

    return user_sessions_.find(username) != user_sessions_.end();
}

bool SessionManager::removeSession(const std::string& session_id) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = sessions_.find(session_id);

    if (it == sessions_.end())
        return false;

    const std::string username = it->second.username;

    // Remove the session from both maps
    sessions_.erase(it);
    user_sessions_.erase(username);

    return true;
}

bool SessionManager::removeUserSession(const std::string& username) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = user_sessions_.find(username);

    if (it == user_sessions_.end())
        return false;

    const std::string session_id = it->second;

    // Remove the session from both maps
    sessions_.erase(session_id);
    user_sessions_.erase(it);

    return true;
}

std::size_t SessionManager::getActiveSessionCount() const {
    std::lock_guard<std::mutex> lock(mutex_);

    return sessions_.size();
}
