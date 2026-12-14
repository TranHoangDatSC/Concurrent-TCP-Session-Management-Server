
#include "authentication_rate_limiter.hpp"

#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>

int passed = 0;
int failed = 0;

void check(bool condition, const std::string& test_name) {
    if (condition) {
        std::cout << "[PASS] " << test_name << '\n';
        ++passed;
    }
    else {
        std::cout << "[FAIL] " << test_name << '\n';
        ++failed;
    }
}

void testDefaultConfiguration() {
    AuthenticationRateLimiter limiter;

    const std::string ip = "192.168.1.10";

    for (int i = 0; i < 4; ++i) {
        limiter.recordFailure(ip);
    }

    check(
        !limiter.isBlocked(ip),
        "Default configuration allows fewer than five failures."
    );

    limiter.recordFailure(ip);

    check(
        limiter.isBlocked(ip),
        "Default configuration blocks after five failures."
    );
}

void testCustomThreshold() {
    AuthenticationRateLimiter limiter(
        3,
        std::chrono::minutes(5),
        std::chrono::minutes(15)
    );

    const std::string ip = "192.168.1.20";

    limiter.recordFailure(ip);
    limiter.recordFailure(ip);

    check(
        !limiter.isBlocked(ip),
        "IP is not blocked before reaching the threshold."
    );

    limiter.recordFailure(ip);

    check(
        limiter.isBlocked(ip),
        "IP is blocked after reaching the threshold."
    );
}

void testFailureWindow() {
    using Clock = AuthenticationRateLimiter::Clock;

    AuthenticationRateLimiter limiter(
        3,
        std::chrono::seconds(10),
        std::chrono::seconds(20)
    );

    const std::string ip = "192.168.1.30";
    const Clock::time_point start{};

    limiter.recordFailure(ip, start);
    limiter.recordFailure(ip, start + std::chrono::seconds(1));

    // The first two failures are now outside the 10-second window.
    limiter.recordFailure(ip, start + std::chrono::seconds(12));

    check(
        !limiter.isBlocked(ip, start + std::chrono::seconds(12)),
        "Old failures are removed after the failure window."
    );
}

void testBlockExpiration() {
    using Clock = AuthenticationRateLimiter::Clock;

    AuthenticationRateLimiter limiter(
        2,
        std::chrono::seconds(10),
        std::chrono::seconds(20)
    );

    const std::string ip = "192.168.1.40";
    const Clock::time_point start{};

    limiter.recordFailure(ip, start);
    limiter.recordFailure(
        ip,
        start + std::chrono::seconds(1)
    );

    check(
        limiter.isBlocked(ip, start + std::chrono::seconds(2)),
        "IP is blocked during the block period."
    );

    check(
        !limiter.isBlocked(ip, start + std::chrono::seconds(22)),
        "IP is unblocked after the block period expires."
    );
}

void testSuccessfulLoginClearsFailures() {
    AuthenticationRateLimiter limiter(
        3,
        std::chrono::minutes(5),
        std::chrono::minutes(15)
    );

    const std::string ip = "192.168.1.50";

    limiter.recordFailure(ip);
    limiter.recordFailure(ip);

    limiter.recordSuccess(ip);

    limiter.recordFailure(ip);
    limiter.recordFailure(ip);

    check(
        !limiter.isBlocked(ip),
        "Successful login clears previous failures."
    );
}

void testIPIsolation() {
    AuthenticationRateLimiter limiter(
        2,
        std::chrono::minutes(5),
        std::chrono::minutes(15)
    );

    const std::string ip_a = "192.168.1.60";
    const std::string ip_b = "192.168.1.61";

    limiter.recordFailure(ip_a);
    limiter.recordFailure(ip_a);

    check(
        limiter.isBlocked(ip_a),
        "IP A is blocked after reaching the threshold."
    );

    check(
        !limiter.isBlocked(ip_b),
        "Blocking IP A does not block IP B."
    );
}

void testCleanupExpiredEntries() {
    using Clock = AuthenticationRateLimiter::Clock;

    AuthenticationRateLimiter limiter(
        3,
        std::chrono::seconds(10),
        std::chrono::seconds(20)
    );

    const std::string ip = "192.168.1.70";
    const Clock::time_point start{};

    limiter.recordFailure(ip, start);

    const std::size_t removed =
        limiter.cleanupExpiredEntries(
            start + std::chrono::seconds(11)
        );

    check(
        removed == 1,
        "Cleanup removes entries with no recent failures."
    );

    check(
        !limiter.isBlocked(ip, start + std::chrono::seconds(11)),
        "Cleaned IP is not blocked."
    );
}

void testInvalidConfiguration() {
    bool zero_threshold_thrown = false;
    bool zero_window_thrown = false;
    bool zero_block_duration_thrown = false;

    try {
        AuthenticationRateLimiter limiter(
            0,
            std::chrono::minutes(5),
            std::chrono::minutes(15)
        );
    }
    catch (const std::invalid_argument&) {
        zero_threshold_thrown = true;
    }

    try {
        AuthenticationRateLimiter limiter(
            5,
            std::chrono::milliseconds(0),
            std::chrono::minutes(15)
        );
    }
    catch (const std::invalid_argument&) {
        zero_window_thrown = true;
    }

    try {
        AuthenticationRateLimiter limiter(
            5,
            std::chrono::minutes(5),
            std::chrono::milliseconds(0)
        );
    }
    catch (const std::invalid_argument&) {
        zero_block_duration_thrown = true;
    }

    check(
        zero_threshold_thrown,
        "Constructor rejects a zero failure threshold."
    );

    check(
        zero_window_thrown,
        "Constructor rejects a zero failure window."
    );

    check(
        zero_block_duration_thrown,
        "Constructor rejects a zero block duration."
    );
}

void testEmptyIP() {
    AuthenticationRateLimiter limiter;

    limiter.recordFailure("");

    check(
        !limiter.isBlocked(""),
        "Empty IP does not create a blocked entry."
    );
}

int main() {
    std::cout << "=== Authentication Rate Limiter Tests ===\n\n";

    testDefaultConfiguration();
    testCustomThreshold();
    testFailureWindow();
    testBlockExpiration();
    testSuccessfulLoginClearsFailures();
    testIPIsolation();
    testCleanupExpiredEntries();
    testInvalidConfiguration();
    testEmptyIP();

    std::cout << "\n==========================================\n";
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';

    return failed == 0 ? 0 : 1;
}
