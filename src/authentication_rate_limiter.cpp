#include "authentication_rate_limiter.hpp"

#include <stdexcept>

AuthenticationRateLimiter::AuthenticationRateLimiter(
    std::size_t max_failed_attempts,
    std::chrono::milliseconds failure_window,
    std::chrono::milliseconds block_duration
) : max_failed_attempts_(max_failed_attempts),
failure_window_(failure_window),
block_duration_(block_duration) {
    if (max_failed_attempts_ == 0) {
        throw std::invalid_argument(
            "Maxium failed attempts must be greater than zero"
        );
    }

    if (failure_window_.count() <= 0) {
        throw std::invalid_argument(
            "Failure window muste be greater than zero"
        );
    }

    if (block_duration_.count() <= 0) {
        throw std::invalid_argument(
            "Block duration must be greater than zero"
        );
    }
}

void AuthenticationRateLimiter::removeExpiredFailures(
    Entry& entry, // Deque
    TimePoint now
) {
    while (!entry.failed_attempts.empty()) {
        const auto elapsed = now - entry.failed_attempts.front();

        if (elapsed < failure_window_)
            break;
        entry.failed_attempts.pop_front();
    }
}

bool AuthenticationRateLimiter::isBlocked(
    const std::string& ip,
    TimePoint now
) {
    if (ip.empty()) return false;

    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(ip);

    if (it == entries_.end()) return false;

    Entry& entry = it->second; // Blocked until

    if (entry.blocked_until.has_value()) {
        if (now < entry.blocked_until.value())
            return true;
        entry.blocked_until.reset();
    }

    removeExpiredFailures(entry, now);

    if (entry.failed_attempts.empty()) entries_.erase(it);

    return false;
}

void AuthenticationRateLimiter::recordFailure(
    const std::string& ip,
    TimePoint now
) {
    if (ip.empty()) return;

    std::lock_guard<std::mutex> lock(mutex_);

    Entry& entry = entries_[ip];

    // Don't extend an active block with more failed attempts
    if (entry.blocked_until.has_value()) {
        if (now < entry.blocked_until.value()) return;
        entry.blocked_until.reset();
    }

    removeExpiredFailures(entry, now);

    entry.failed_attempts.push_back(now);

    if (entry.failed_attempts.size() >= max_failed_attempts_) {
        entry.blocked_until = now + block_duration_;
        entry.failed_attempts.clear();
    }
}

void AuthenticationRateLimiter::recordSuccess(const std::string& ip) {
    if (ip.empty()) return;
    std::lock_guard<std::mutex> lock(mutex_);

    // A successful login clears this IP's failure history.
    entries_.erase(ip);
}

std::size_t AuthenticationRateLimiter::cleanupExpiredEntries(TimePoint now) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::size_t remove_count = 0;

    for (auto it = entries_.begin(); it != entries_.end();) {
        Entry& entry = it->second;

        if (entry.blocked_until.has_value()) {
            if (now < entry.blocked_until.value()) {
                ++it; continue;
            } entry.blocked_until.reset();
        } removeExpiredFailures(entry, now);

        if (entry.failed_attempts.empty()) {
            it = entries_.erase(it);
            ++remove_count;
        }
        else ++it;
    }
    return remove_count;
}
