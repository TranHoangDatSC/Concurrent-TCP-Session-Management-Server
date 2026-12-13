
#include "session_manager.hpp"

#include <array>
#include <cerrno>
#include <cstdint>
#include <stdexcept>
#include <sys/random.h>
#include <sys/types.h>
#include <utility>

namespace {
    constexpr std::size_t TOKEN_BYTES = 32;
    constexpr char HEX_CHARS[] = "0123456789abcdef";

    // Fills buffer with secure random bytes. Returns false on failure
    bool generateSecureRandom(std::array<std::uint8_t, TOKEN_BYTES>& buffer) {
        std::size_t total_bytes = 0;

        while (total_bytes < buffer.size()) {
            const ssize_t result = getrandom(
                buffer.data() + total_bytes,
                buffer.size() - total_bytes,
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

    // // Converts a fixed-size byte array into a lowercase hexadecimal string
    std::string toHex(const std::array<std::uint8_t, TOKEN_BYTES>& bytes) {
        std::string result;
        result.reserve(bytes.size() * 2);

        for (const std::uint8_t byte : bytes) {
            result.push_back(HEX_CHARS[(byte >> 4) & 0x0F]);
            result.push_back(HEX_CHARS[byte & 0x0F]);
        } return result;
    }
}

SessionManager::SessionManager(std::chrono::milliseconds session_ttl)
    : session_ttl_(session_ttl) {

    if (session_ttl_ <= std::chrono::milliseconds::zero()) {
        throw std::invalid_argument(
            "Session TTL must be greater than zero"
        );
    }
}

std::optional<std::string>
SessionManager::generateUniqueSessionID() {
    // Caller must hold mutex_.
    while (true) {
        std::array<std::uint8_t, TOKEN_BYTES> random_bytes{};

        if (!generateSecureRandom(random_bytes))
            return std::nullopt;

        const std::string candidate = toHex(random_bytes);

        if (sessions_.find(candidate) == sessions_.end())
            return candidate;
    }
}

std::size_t SessionManager::cleanupExpiredSessionsLocked(std::chrono::steady_clock::time_point now) {
    // Caller must hold mutex_.
    std::size_t removed_count = 0;

    for (auto it = sessions_.begin(); it != sessions_.end();) {
        if (it->second.expires_at > now) {
            ++it;
            continue;
        }

        const std::string& username = it->second.username;
        const std::string& session_id = it->first;

        auto user_it = user_sessions_.find(username);

        // Avoid deleting a newer mapping if the maps ever become
        // inconsistent.
        if (user_it != user_sessions_.end() &&
            user_it->second == session_id) {
            user_sessions_.erase(user_it);
        }

        it = sessions_.erase(it);
        ++removed_count;
    } return removed_count;
}

std::optional<std::string> SessionManager::createSession(const std::string& username) {
    if (username.empty())
        return std::nullopt;

    std::lock_guard<std::mutex> lock(mutex_);

    const auto now = std::chrono::steady_clock::now();

    // Remove expired sessions before checking duplicate login.
    cleanupExpiredSessionsLocked(now);

    if (user_sessions_.find(username) != user_sessions_.end())
        return std::nullopt;

    const auto session_id = generateUniqueSessionID();

    if (!session_id.has_value())
        return std::nullopt;

    Session new_session{
        *session_id,
        username,
        std::chrono::system_clock::now(),
        now + session_ttl_
    };

    const auto [session_it, session_inserted] =
        sessions_.emplace(*session_id, std::move(new_session));

    if (!session_inserted)
        return std::nullopt;

    try {
        const auto [user_it, user_inserted] =
            user_sessions_.emplace(username, *session_id);

        if (!user_inserted) {
            sessions_.erase(session_it);
            return std::nullopt;
        }
    }
    catch (...) {
        // Roll back the first insertion if the second map fails.
        sessions_.erase(session_it);
        throw;
    }

    return session_id;
}

std::optional<Session> SessionManager::findSession(const std::string& session_id) const {
    if (session_id.empty())
        return std::nullopt;

    std::lock_guard<std::mutex> lock(mutex_);

    const auto it = sessions_.find(session_id);

    if (it == sessions_.end())
        return std::nullopt;

    if (it->second.expires_at <=
        std::chrono::steady_clock::now()) {
        return std::nullopt;
    }

    return it->second;
}

bool SessionManager::isUserLoggedIn(const std::string& username) const {
    if (username.empty())
        return false;

    std::lock_guard<std::mutex> lock(mutex_);

    const auto user_it = user_sessions_.find(username);

    if (user_it == user_sessions_.end())
        return false;

    const auto session_it = sessions_.find(user_it->second);

    if (session_it == sessions_.end())
        return false;

    return session_it->second.expires_at >
        std::chrono::steady_clock::now();
}

bool SessionManager::removeSession(const std::string& session_id) {
    if (session_id.empty())
        return false;

    std::lock_guard<std::mutex> lock(mutex_);

    const auto it = sessions_.find(session_id);

    if (it == sessions_.end())
        return false;

    const std::string username = it->second.username;
    sessions_.erase(it);

    const auto user_it = user_sessions_.find(username);
    if (user_it != user_sessions_.end() &&
        user_it->second == session_id) {
        user_sessions_.erase(user_it);
    }

    return true;
}

bool SessionManager::removeUserSession(const std::string& username) {
    if (username.empty())
        return false;

    std::lock_guard<std::mutex> lock(mutex_);

    const auto user_it = user_sessions_.find(username);

    if (user_it == user_sessions_.end())
        return false;

    const std::string session_id = user_it->second;

    user_sessions_.erase(user_it);
    sessions_.erase(session_id);

    return true;
}

std::size_t SessionManager::getActiveSessionCount() const {
    std::lock_guard<std::mutex> lock(mutex_);

    const auto now = std::chrono::steady_clock::now();

    std::size_t count = 0;

    for (const auto& [session_id, session] : sessions_) {
        if (session.expires_at > now) {
            ++count;
        }
    }

    return count;
}

std::size_t SessionManager::cleanupExpiredSessions() {
    std::lock_guard<std::mutex> lock(mutex_);

    return cleanupExpiredSessionsLocked(
        std::chrono::steady_clock::now()
    );
}
