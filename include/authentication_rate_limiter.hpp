#pragma once

#include <chrono>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

class AuthenticationRateLimiter {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

private:
    struct Entry {
        // Timestamps of recent failed attempts in chronological order
        std::deque<TimePoint> failed_attempts;

        // Expiration timestamp if currently blocked, or nullopt
        std::optional<TimePoint> blocked_until;
    };

    // Rate-limit state keyed by client identifier (e.g., IP or user ID)
    std::unordered_map<std::string, Entry> entries_;

    // Guards concurrent access to entries_
    mutable std::mutex mutex_;

    const std::size_t max_failed_attempts_;

    // Sliding time window for counting failed attempts
    const std::chrono::milliseconds failure_window_;

    // Cooldown duration applied when threshold is exceeded
    const std::chrono::milliseconds block_duration_;

    void removeExpiredFailures(
        Entry& entry,
        TimePoint now
    );

public:
    explicit AuthenticationRateLimiter(
        std::size_t max_failed_attempts = 5,
        std::chrono::milliseconds failure_window =
        std::chrono::minutes(5),
        std::chrono::milliseconds block_duration =
        std::chrono::minutes(15)
    );

    AuthenticationRateLimiter(const AuthenticationRateLimiter&) = delete;
    AuthenticationRateLimiter& operator=(const AuthenticationRateLimiter&) = delete;

    bool isBlocked(
        const std::string& ip,
        TimePoint now = Clock::now()
    );

    void recordFailure(
        const std::string& ip,
        TimePoint now = Clock::now()
    );

    void recordSuccess(const std::string& ip);

    std::size_t cleanupExpiredEntries(
        TimePoint now = Clock::now()
    );
};
