
#pragma once

#include <chrono>
#include <cstddef>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

struct Session {
    std::string session_id;
    std::string username;

    // Wall-clock timestamp for logging and display.
    std::chrono::system_clock::time_point created_at;

    // Monotonic timestamp for reliable expiration checks.
    std::chrono::steady_clock::time_point expires_at;
};

class SessionManager {
private:
    std::unordered_map<std::string, Session> sessions_;

    // Maps username to its active session ID.
    std::unordered_map<std::string, std::string> user_sessions_;

    mutable std::mutex mutex_;

    const std::chrono::milliseconds session_ttl_;

    // Must be called while mutex_ is locked.
    std::optional<std::string> generateUniqueSessionID();

    // Must be called while mutex_ is locked.
    std::size_t cleanupExpiredSessionsLocked(
        std::chrono::steady_clock::time_point now
    );

public:
    explicit SessionManager(
        std::chrono::milliseconds session_ttl =
        std::chrono::minutes(30)
    );

    SessionManager(const SessionManager&) = delete;
    SessionManager& operator=(const SessionManager&) = delete;

    std::optional<std::string> createSession(const std::string& username);

    std::optional<Session> findSession(const std::string& session_id) const;

    bool isUserLoggedIn(const std::string& username) const;

    bool removeSession(const std::string& session_id);

    bool removeUserSession(const std::string& username);

    std::size_t getActiveSessionCount() const;

    // Removes expired sessions and returns the number removed.
    std::size_t cleanupExpiredSessions();
};
