
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <unordered_map>

struct Session {
    std::string session_id;
    std::string username;
    std::chrono::system_clock::time_point created_at;
};

class SessionManager {
private:
    std::unordered_map<std::string, Session> sessions_;

    // Maps username to its active session ID
    std::unordered_map<std::string, std::string> user_sessions_;

    std::uint64_t next_session_id_{ 0 };

    mutable std::mutex mutex_;

    // Must be called while mutex_ is locked
    std::string generateUniqueSessionID();

public:
    SessionManager() = default;

    SessionManager(const SessionManager&) = delete;
    SessionManager& operator=(const SessionManager&) = delete;

    std::optional<std::string> createSession(const std::string& username);

    std::optional<Session> findSession(const std::string& session_id) const;

    bool isUserLoggedIn(const std::string& username) const;

    bool removeSession(const std::string& session_id);

    bool removeUserSession(const std::string& username);

    std::size_t getActiveSessionCount() const;
};
