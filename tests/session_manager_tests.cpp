#include "session_manager.hpp"

#include <atomic>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

int passed = 0;
int failed = 0;

void check(bool condition, const std::string& name) {
    if (condition) {
        std::cout << "[PASS] " << name << '\n';
        ++passed;
    }
    else {
        std::cout << "[FAIL] " << name << '\n';
        ++failed;
    }
}

int main() {
    using namespace std::chrono_literals;

    std::cout << "\n========== SessionManager Tests ==========\n";

    SessionManager manager;

    // Input validation
    check(
        !manager.createSession("").has_value(),
        "Reject empty username"
    );

    // Session creation
    const auto dat_token = manager.createSession("dat");

    check(
        dat_token.has_value(),
        "Create a session"
    );

    check(
        dat_token.has_value() && dat_token->size() == 64,
        "Session token contains 256 bits represented as 64 hex characters"
    );

    bool valid_hex = true;

    if (dat_token.has_value()) {
        for (const char ch : *dat_token) {
            if (!((ch >= '0' && ch <= '9') ||
                (ch >= 'a' && ch <= 'f'))) {
                valid_hex = false;
                break;
            }
        }
    }
    else {
        valid_hex = false;
    }

    check(valid_hex, "Session token uses hexadecimal characters");

    check(
        manager.createSession("dat") == std::nullopt,
        "Reject duplicate active session for the same user"
    );

    check(
        manager.isUserLoggedIn("dat"),
        "Recognize an active logged-in user"
    );

    // Session lookup
    if (dat_token.has_value()) {
        const auto session = manager.findSession(*dat_token);

        check(
            session.has_value(),
            "Find an existing session"
        );

        check(
            session.has_value() &&
            session->username == "dat",
            "Session contains the correct username"
        );

        check(
            session.has_value() &&
            session->session_id == *dat_token,
            "Session contains the correct session ID"
        );
    }

    check(
        !manager.findSession("invalid-token").has_value(),
        "Reject an unknown session token"
    );

    check(
        manager.getActiveSessionCount() == 1,
        "Count active sessions"
    );

    // Remove by session ID
    if (dat_token.has_value()) {
        check(
            manager.removeSession(*dat_token),
            "Remove session by session ID"
        );
    }

    check(
        !manager.isUserLoggedIn("dat"),
        "User is logged out after session removal"
    );

    check(
        manager.getActiveSessionCount() == 0,
        "Session count becomes zero after removal"
    );

    check(
        dat_token.has_value() &&
        !manager.removeSession(*dat_token),
        "Reject removal of an already removed session"
    );

    // Remove by username
    const auto bob_token = manager.createSession("bob");

    check(
        bob_token.has_value(),
        "Create another user's session"
    );

    check(
        manager.removeUserSession("bob"),
        "Remove session by username"
    );

    check(
        !manager.isUserLoggedIn("bob"),
        "User is logged out after username-based removal"
    );

    check(
        !manager.removeUserSession("bob"),
        "Reject removal when user has no session"
    );

    // Expiration
    SessionManager short_lived_manager(100ms);

    const auto short_token =
        short_lived_manager.createSession("short_user");

    check(
        short_token.has_value(),
        "Create a short-lived session"
    );

    std::this_thread::sleep_for(150ms);

    check(
        !short_lived_manager.findSession(*short_token).has_value(),
        "Reject an expired session"
    );

    check(
        !short_lived_manager.isUserLoggedIn("short_user"),
        "Expired user is no longer considered logged in"
    );

    check(
        short_lived_manager.getActiveSessionCount() == 0,
        "Do not count expired sessions as active"
    );

    check(
        short_lived_manager.cleanupExpiredSessions() == 1,
        "Clean up one expired session"
    );

    check(
        short_lived_manager.cleanupExpiredSessions() == 0,
        "Do not clean up the same session twice"
    );

    check(
        short_lived_manager.createSession("short_user").has_value(),
        "Allow login again after session expiration"
    );

    // Invalid TTL
    bool invalid_ttl_rejected = false;

    try {
        SessionManager invalid_manager(0ms);
    }
    catch (const std::invalid_argument&) {
        invalid_ttl_rejected = true;
    }

    check(
        invalid_ttl_rejected,
        "Reject a zero session TTL"
    );

    // Concurrent creation: same username
    SessionManager concurrent_manager;

    constexpr int THREAD_COUNT = 16;

    std::atomic<bool> start{ false };
    std::atomic<int> successful_creations{ 0 };

    std::vector<std::thread> workers;

    for (int i = 0; i < THREAD_COUNT; ++i) {
        workers.emplace_back([&]() {
            while (!start.load()) {
                std::this_thread::yield();
            }

            if (concurrent_manager.createSession("shared_user")) {
                ++successful_creations;
            }
            });
    }

    start.store(true);

    for (auto& worker : workers) {
        worker.join();
    }

    check(
        successful_creations == 1,
        "Only one concurrent session can be created for the same user"
    );

    check(
        concurrent_manager.getActiveSessionCount() == 1,
        "Concurrent duplicate login preserves session count"
    );

    // Concurrent creation: different usernames
    SessionManager multi_user_manager;

    std::vector<std::string> tokens(THREAD_COUNT);
    workers.clear();

    for (int i = 0; i < THREAD_COUNT; ++i) {
        workers.emplace_back([&, i]() {
            const std::string username =
                "user_" + std::to_string(i);

            const auto token =
                multi_user_manager.createSession(username);

            if (token.has_value()) {
                tokens[i] = *token;
            }
            });
    }

    for (auto& worker : workers) {
        worker.join();
    }

    bool all_created = true;
    bool all_tokens_unique = true;

    for (int i = 0; i < THREAD_COUNT; ++i) {
        if (tokens[i].empty()) {
            all_created = false;
        }

        for (int j = i + 1; j < THREAD_COUNT; ++j) {
            if (!tokens[i].empty() && tokens[i] == tokens[j]) {
                all_tokens_unique = false;
            }
        }
    }

    check(
        all_created,
        "Create sessions concurrently for different users"
    );

    check(
        multi_user_manager.getActiveSessionCount() == THREAD_COUNT,
        "Preserve all concurrent sessions"
    );

    check(
        all_tokens_unique,
        "Generate unique session tokens"
    );

    std::cout << "\n========== Test Summary ==========\n";
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';

    return failed == 0 ? 0 : 1;
}
