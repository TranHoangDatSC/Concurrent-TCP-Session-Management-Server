
#include "user_manager.hpp"

#include <atomic>
#include <iostream>
#include <string>
#include <vector>
#include <thread>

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
    std::cout << "\n========== UserManager Tests ==========\n";

    UserManager manager;

    // Registration
    check(
        manager.registerUser("dat", "DatStrongPassword123!"),
        "Register a valid user"
    );

    check(
        manager.userExists("dat"),
        "Registered user exists"
    );

    check(
        !manager.registerUser("dat", "AnotherPassword123!"),
        "Reject duplicate username"
    );

    // Authentication
    check(
        manager.authenticate("dat", "DatStrongPassword123!"),
        "Authenticate with correct password"
    );

    check(
        !manager.authenticate("dat", "WrongPassword123!"),
        "Reject incorrect password"
    );

    check(
        !manager.authenticate("unknown", "SomePassword123!"),
        "Reject unknown username"
    );

    // Input validation
    check(
        !manager.registerUser("", "SomePassword123!"),
        "Reject empty username"
    );

    check(
        !manager.registerUser("invalid username", "SomePassword123!"),
        "Reject username containing spaces"
    );

    check(
        !manager.registerUser("dat", ""),
        "Reject empty password"
    );

    check(
        !manager.registerUser(std::string(33, 'a'), "SomePassword123!"),
        "Reject username longer than 32 characters"
    );

    // Username listing
    check(
        manager.registerUser("zeta", "ZetaStrongPassword123!"),
        "Register user zeta for listing test"
    );

    check(
        manager.registerUser("alpha", "AlphaStrongPassword123!"),
        "Register user alpha for listing test"
    );

    const std::vector<std::string> usernames = manager.getAllUsernames();

    check(
        usernames == std::vector<std::string>{"alpha", "dat", "zeta"},
        "Return all usernames in alphabetical order"
    );

    check(
        usernames.size() == 3,
        "Return the correct number of usernames"
    );

    // Deletion
    check(
        manager.deleteUser("dat"),
        "Delete an existing user"
    );

    check(
        !manager.userExists("dat"),
        "Deleted user no longer exists"
    );

    check(
        !manager.authenticate("dat", "DatStrongPassword123!"),
        "Deleted user cannot authenticate"
    );

    check(
        !manager.deleteUser("dat"),
        "Reject deletion of nonexistent user"
    );

    // Concurrent read and registration
    std::atomic<bool> start{ false };
    std::atomic<int> read_count{ 0 };

    std::vector<std::thread> readers;

    for (int i = 0; i < 8; ++i) {
        readers.emplace_back([&]() {
            while (!start.load()) {
                std::this_thread::yield();
            }

            for (int j = 0; j < 1000; ++j) {
                manager.userExists("concurrent_user");
                ++read_count;
            }
            });
    }

    start.store(true);

    const bool registered = manager.registerUser(
        "concurrent_user",
        "ConcurrentPassword123!"
    );

    for (auto& thread : readers) {
        thread.join();
    }

    check(
        registered && manager.userExists("concurrent_user"),
        "Register user while other threads read concurrently"
    );

    check(
        read_count == 8000,
        "All concurrent read operations completed"
    );

    std::cout << "\n========== Test Summary ==========\n";
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';

    return failed == 0 ? 0 : 1;
}
