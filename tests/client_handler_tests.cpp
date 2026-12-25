#include "client_handler.hpp"
#include "protocol.hpp"
#include "unique_fd.hpp"
#include "terminal_ui.hpp"
#include "user_manager.hpp"
#include "session_manager.hpp"
#include "authentication_rate_limiter.hpp"

#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <cstddef>
#include <algorithm>
#include <iostream>
#include <string>
#include <thread>
#include <cerrno>
#include <chrono>

// Test result counters
int passed = 0;
int failed = 0;

// Print the result of one test case
void check(bool condition, const std::string& test_name) {
    if (condition) {
        TerminalUI::print_success("[PASS] " + test_name);
        ++passed;
    }
    else {
        TerminalUI::print_error("[FAIL] " + test_name);
        ++failed;
    }
}

// Helper simulating a fake TCP link between test code and ClientHandler
struct TestConnection {
    UniqueFd client_fd;
    std::thread worker; // Background thread running ClientHandler::run()

    UserManager user_manager;
    SessionManager session_manager;

    AuthenticationRateLimiter auth_rate_limiter{
        2,
        std::chrono::minutes(5),
        std::chrono::minutes(15)
    };

    const std::string client_ip = "127.0.0.1";

    bool start() {
        // Two connected socket FDs:
        int sockets[2]; // [0] for handler, [1] for test

        // Create an in-memory connected stream socket pair
        if (::socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) < 0)
            return false;

        // Set a 2-second read timeout on the test endpoint
        timeval timeout{};
        timeout.tv_sec = 2;
        timeout.tv_usec = 0;

        if (::setsockopt(
            sockets[1],
            SOL_SOCKET,
            SO_RCVTIMEO,
            &timeout,
            sizeof(timeout)
        ) < 0) {
            ::close(sockets[0]);
            ::close(sockets[1]);
            return false;
        }

        // Test owns sockets[1]
        client_fd.reset(sockets[1]);

        // Move sockets[0] into ClientHandler
        ClientHandler handler{
            UniqueFd(sockets[0]),
            user_manager,
            session_manager,
            auth_rate_limiter,
            client_ip
        };

        // Run handler on a separate thread
        worker = std::thread(
            [handler = std::move(handler)]() mutable {
                handler.run();
            }
        );

        return true;
    }

    // Send all bytes to the handler
    bool sendData(const std::string& data) {
        std::size_t sent = 0;

        while (sent < data.size()) {
            ssize_t n = ::send(
                client_fd.get(),
                data.data() + sent,
                data.size() - sent,
                MSG_NOSIGNAL
            );

            if (n > 0) sent += static_cast<std::size_t>(n);
            else if (n < 0 && errno == EINTR) continue;
            else return false;
        }

        return true;
    }

    // Receive one complete line ending with '\n'
    // Return true only when the complete line is received
    bool receiveLine(std::string& response) {
        response.clear();
        char ch;

        while (true) {
            ssize_t n = ::recv(client_fd.get(), &ch, 1, 0);

            if (n == 1) {
                if (ch == '\n') return true;
                response += ch;
            }

            else if (n < 0 && errno == EINTR) continue;

            // EOF, timeout, or another socket error
            else return false;
        }
    }

    // Stop the connection and wait for the worker
    void stop() {
        // Tell the handler that the client will not send more data
        if (client_fd.valid())
            ::shutdown(client_fd.get(), SHUT_WR);

        if (worker.joinable())
            worker.join();

        client_fd.reset();
    }

    ~TestConnection() {
        stop();
    }
};

// Test 1: PING should receive PONG
void testPing() {
    TestConnection connection;

    if (!connection.start()) {
        check(false, "Start ClientHandler for PING");
        return;
    }

    const bool sent = connection.sendData("PING\n");

    std::string response;
    const bool received = connection.receiveLine(response);

    check(sent, "Send PING request");
    check(
        received && response == "OK|PONG",
        "PING returns OK|PONG"
    );

    connection.stop();
}

// Test 2: QUIT should respond and close the connection
void testQuit() {
    TestConnection connection;

    if (!connection.start()) {
        check(false, "Start ClientHandler for QUIT");
        return;
    }

    const bool sent = connection.sendData("QUIT\n");

    std::string response;
    const bool received = connection.receiveLine(response);

    check(sent, "Send QUIT request");
    check(
        received && response == "OK|BYE",
        "QUIT returns OK|BYE"
    );

    // The handler should close its socket after processing QUIT
    char ch;
    const ssize_t n = ::recv(connection.client_fd.get(), &ch, 1, 0);

    check(n == 0, "QUIT closes the client connection");

    connection.stop();
}

// Test 3: Unknown commands should be rejected
void testInvalidCommand() {
    TestConnection connection;

    if (!connection.start()) {
        check(false, "Start ClientHandler for invalid command");
        return;
    }

    const bool sent = connection.sendData("UNKNOWN\n");

    std::string response;
    const bool received = connection.receiveLine(response);

    check(sent, "Send unknown command");

    check(
        received &&
        response == "ERROR|INVALID_COMMAND|Unsupported command",
        "Reject unknown command"
    );

    connection.stop();
}

// Test 4: Incorrect parameter count should be rejected
void testInvalidParameters() {
    TestConnection connection;

    if (!connection.start()) {
        check(false, "Start ClientHandler for invalid parameters");
        return;
    }

    const bool sent = connection.sendData("LOGIN|alice\n");

    std::string response;
    const bool received = connection.receiveLine(response);

    check(sent, "Send LOGIN with missing parameter");

    check(
        received &&
        response == "ERROR|INVALID_PARAMETERS|Incorrect number of parameters",
        "Reject incorrect parameter count"
    );

    connection.stop();
}

// Test 5: Multiple requests in one TCP write should be processed separately
void testMultipleRequests() {
    TestConnection connection;

    if (!connection.start()) {
        check(false, "Start ClientHandler for multiple requests");
        return;
    }

    const bool sent = connection.sendData("PING\nPING\n");

    std::string response1;
    std::string response2;

    const bool received1 = connection.receiveLine(response1);
    const bool received2 = connection.receiveLine(response2);

    check(sent, "Send multiple requests in one write");

    check(
        received1 && response1 == "OK|PONG",
        "Receive first PONG"
    );

    check(
        received2 && response2 == "OK|PONG",
        "Receive second PONG"
    );

    connection.stop();
}

// Test 6: A request split across multiple writes should still be parsed
void testFragmentedRequest() {
    TestConnection connection;

    if (!connection.start()) {
        check(false, "Start ClientHandler for fragmented request");
        return;
    }

    const bool sent_first = connection.sendData("PI");
    const bool sent_second = connection.sendData("NG\n");

    std::string response;
    const bool received = connection.receiveLine(response);

    check(
        sent_first && sent_second,
        "Send fragmented PING request"
    );

    check(
        received && response == "OK|PONG",
        "Process fragmented PING correctly"
    );

    connection.stop();
}

// Test 7: Repeated failed logins should block the client's IP
void testAuthenticationRateLimit() {
    TestConnection connection;

    if (!connection.start()) {
        check(false, "Start ClientHandler for rate limit test");
        return;
    }

    // Register an account first.
    bool sent = connection.sendData(
        "REGISTER|rate_limit_user|StrongPassword123!\n"
    );

    std::string response;
    bool received = connection.receiveLine(response);
    std::cout << "[DEBUG] Response: " << response << '\n';

    check(
        sent && received &&
        response == "OK|REGISTERED|rate_limit_user",
        "Register account for rate limit test"
    );

    // First failed login.
    sent = connection.sendData(
        "LOGIN|rate_limit_user|WrongPassword123!\n"
    );

    received = connection.receiveLine(response);
    std::cout << "[DEBUG] Response: " << response << '\n';

    check(
        sent && received &&
        response == "ERROR|INVALID_CREDENTIALS|Invalid username or password",
        "First failed login is rejected"
    );

    // Second failed login reaches the configured threshold.
    sent = connection.sendData(
        "LOGIN|rate_limit_user|WrongPassword123!\n"
    );

    received = connection.receiveLine(response);
    std::cout << "[DEBUG] Response: " << response << '\n';

    check(
        sent && received &&
        response == "ERROR|INVALID_CREDENTIALS|Invalid username or password",
        "Second failed login is rejected"
    );

    // Third login should be blocked before password verification.
    sent = connection.sendData(
        "LOGIN|rate_limit_user|StrongPassword123!\n"
    );

    received = connection.receiveLine(response);
    std::cout << "[DEBUG] Response: " << response << '\n';

    check(
        sent && received &&
        response ==
        "ERROR|RATE_LIMITED|Too many failed login attempts. Try again later",
        "Blocked IP cannot attempt another login"
    );

    connection.stop();
}

// Test 8: LIST_USERS must fit the protocol frame limit and mark truncation.
void testListUsersResponseLimit() {
    TestConnection connection;
    const std::string password = "StrongPassword123!";
    bool all_registered = true;

    for (std::size_t i = 0; i < 31; ++i) {
        std::string suffix(27, '0');
        const std::string digits = std::to_string(i);
        suffix.replace(suffix.size() - digits.size(), digits.size(), digits);
        const std::string username = "user_" + suffix;

        all_registered =
            connection.user_manager.registerUser(username, password) &&
            all_registered;
    }

    if (!all_registered) {
        check(false, "Register users for LIST_USERS limit test");
        return;
    }

    if (!connection.start()) {
        check(false, "Start ClientHandler for LIST_USERS limit test");
        return;
    }

    std::string login_suffix(27, '0');
    const std::string login_digits = "0";
    login_suffix.replace(
        login_suffix.size() - login_digits.size(),
        login_digits.size(),
        login_digits
    );
    const std::string login_username = "user_" + login_suffix;

    const bool login_sent = connection.sendData(
        "LOGIN|" + login_username + "|" + password + "\n"
    );

    std::string response;
    const bool login_received = connection.receiveLine(response);

    check(
        login_sent && login_received &&
            response == "OK|LOGIN_SUCCESS|" + login_username,
        "Login for LIST_USERS limit test"
    );

    if (!login_sent || !login_received ||
        response != "OK|LOGIN_SUCCESS|" + login_username) {
        connection.stop();
        return;
    }

    const bool list_sent = connection.sendData("LIST_USERS\n");
    const bool list_received = connection.receiveLine(response);

    check(list_sent && list_received, "Send LIST_USERS request");

    if (!list_sent || !list_received) {
        connection.stop();
        return;
    }

    const std::string prefix = "OK|USER_LIST|";
    const std::string marker = "|MORE";

    check(response.size() <= MAX_MESSAGE_SIZE,
        "LIST_USERS response fits protocol frame limit");
    check(response.compare(0, prefix.size(), prefix) == 0,
        "LIST_USERS uses USER_LIST response");
    check(response.size() >= prefix.size() + marker.size() &&
            response.compare(
                response.size() - marker.size(),
                marker.size(),
                marker
            ) == 0,
        "LIST_USERS marks truncated response");

    if (response.compare(0, prefix.size(), prefix) == 0 &&
        response.size() >= prefix.size() + marker.size() &&
        response.compare(
            response.size() - marker.size(),
            marker.size(),
            marker
        ) == 0) {
        const std::string payload =
            response.substr(prefix.size(), response.size() - prefix.size() - marker.size());
        std::size_t username_count = 1;

        if (!payload.empty()) {
            username_count =
                1 + static_cast<std::size_t>(
                    std::count(payload.begin(), payload.end(), ',')
                );
        }

        check(username_count < 31,
            "LIST_USERS truncates oversized username list");
        check(
            payload.find(",,") == std::string::npos &&
            payload.empty() == false,
            "LIST_USERS payload contains valid comma-separated usernames"
        );
    }

    connection.stop();
}

int main() {
    TerminalUI::print_system("Running ClientHandler tests...");

    testPing();
    testQuit();
    testInvalidCommand();
    testInvalidParameters();
    testMultipleRequests();
    testFragmentedRequest();
    testAuthenticationRateLimit();
    testListUsersResponseLimit();

    TerminalUI::print_system(
        "ClientHandler tests completed. Passed: " +
        std::to_string(passed) +
        ", Failed: " +
        std::to_string(failed)
    );

    return failed == 0 ? 0 : 1;
}
