#include "client_handler.hpp"

#include "protocol.hpp"
#include "terminal_ui.hpp"

#include <sys/socket.h>
#include <unistd.h>
#include <poll.h>
#include <cerrno>
#include <cstddef>
#include <exception>
#include <string>
#include <unordered_map>
#include <utility>
#include <chrono>
#include <algorithm>

namespace {

    // Protocol fields cannot contain delimiters or control characters.
    bool isValidProtocolField(const std::string& value) {
        if (value.empty()) {
            return false;
        }

        for (unsigned char ch : value) {
            if (ch < 0x20 || ch == 0x7F || ch == '|') {
                return false;
            }
        }

        return true;
    }

}

ClientHandler::ClientHandler(
    UniqueFd client_fd,
    UserManager& user_manager,
    SessionManager& session_manager,
    AuthenticationRateLimiter& auth_rate_limiter,
    std::string client_ip
) noexcept
    : client_fd_(std::move(client_fd)),
    user_manager_(user_manager),
    session_manager_(session_manager),
    auth_rate_limiter_(auth_rate_limiter),
    client_ip_(std::move(client_ip)
    ) {
}

int ClientHandler::getClientFd() const noexcept {
    return client_fd_.get();
}

bool ClientHandler::sendAll(const std::string& data) {
    if (!client_fd_.valid())
        return false;

    std::size_t sent = 0;

    while (sent < data.size()) {
        const ssize_t n = ::send(
            client_fd_.get(),
            data.data() + sent,
            data.size() - sent,
            MSG_NOSIGNAL
        );

        if (n > 0) {
            sent += static_cast<std::size_t>(n);
        }
        else if (n < 0 && errno == EINTR) {
            continue;
        }
        else {
            return false;
        }
    }

    return true;
}

bool ClientHandler::isAuthenticated() {
    if (session_id_.empty()) {
        return false;
    }

    const auto session =
        session_manager_.findSession(session_id_);

    if (!session.has_value()) {
        // The session may have expired.
        session_id_.clear();
        return false;
    }

    return true;
}

void ClientHandler::cleanupSession() {
    if (session_id_.empty()) {
        return;
    }

    // Remove only the session belonging to this connection.
    session_manager_.removeSession(session_id_);

    session_id_.clear();
}

void ClientHandler::run() {
    if (!client_fd_.valid())
        return;

    constexpr auto IDLE_TIMEOUT = std::chrono::seconds(45);
    using Clock = std::chrono::steady_clock;
    auto last_activity = Clock::now();

    char temp[1024];

    try {
        while (true) {
            const auto now = Clock::now();
            const auto elapsed = now - last_activity;

            if (elapsed >= IDLE_TIMEOUT) {
                TerminalUI::print_warning(
                    "[CLIENT] Client connection time out"
                ); break;
            }

            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                IDLE_TIMEOUT - elapsed
            );

            // poll() accepts an integer timeout in milliseconds
            // Round up to avoid timing out slightly earlier than 45 seconds
            const auto timeout_ms = static_cast<int>(remaining.count() + 1);

            struct pollfd pfd {};
            pfd.fd = client_fd_.get();
            pfd.events = POLLIN;

            const int poll_result = ::poll(
                &pfd, 1, timeout_ms
            );

            // The waiting period has expired
            // Recheck the actual elapsed time before disconnecting
            if (poll_result == 0) continue;

            // Check errors
            if (poll_result < 0) {
                if (errno == EINTR) continue;
                break;
            }

            // Validate pfd
            if (pfd.revents & POLLNVAL) break;

            if (pfd.revents & (POLLIN | POLLHUP | POLLERR)) {
                const ssize_t n = ::recv(
                    client_fd_.get(),
                    temp,
                    sizeof(temp),
                    0
                );
                if (n > 0) {
                    // Receiving data resets the idle timer.
                    last_activity = Clock::now();

                    recv_buffer_.append(
                        temp,
                        static_cast<std::size_t>(n)
                    );

                    auto framed = Protocol::extractFrames(recv_buffer_);

                    if (framed.too_large) {
                        sendAll(Protocol::formatError(
                            "ERR_FRAME_TOO_LARGE",
                            "Frame exceeds max payload size"
                        )); break;
                    }

                    bool keep_running = true;

                    for (const auto& line : framed.frames) {
                        if (!handleLine(line)) {
                            keep_running = false;
                            break;
                        }
                    }

                    if (!keep_running) break;
                }
                else if (n == 0) break;
                else {
                    if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
                        continue;
                    break;
                }
            }
        }
    }

    catch (const std::exception&) {
        // Do not log request contents: they may contain credentials.
        TerminalUI::print_warning(
            "[CLIENT] An exception occurred while handling a client"
        );

        sendAll(Protocol::formatError(
            "INTERNAL_ERROR",
            "An internal server error occurred"
        ));
    }
    catch (...) {
        TerminalUI::print_warning(
            "[CLIENT] An unknown exception occurred"
        );

        sendAll(Protocol::formatError(
            "INTERNAL_ERROR",
            "An internal server error occurred"
        ));
    }

    // Revoke the session before closing the connection.
    try {
        cleanupSession();
    }
    catch (...) {
        TerminalUI::print_warning(
            "[CLIENT] Failed to clean up the client session"
        );
    }

    client_fd_.reset();
}

bool ClientHandler::handleLine(const std::string& line) {
    const auto request = Protocol::parseRequest(line);

    if (!request.has_value()) {
        return sendAll(Protocol::formatError(
            "INVALID_REQUEST",
            "Malformed request"
        ));
    }

    static const std::unordered_map<std::string, std::size_t>
        expected_params = {
            { "REGISTER", 2 },
            { "LOGIN", 2 },
            { "LOGOUT", 0 },
            { "LIST_USERS", 0 },
            { "CREATE_SESSION", 1 },
            { "ACCEPT_SESSION", 1 },
            { "REJECT_SESSION", 1 },
            { "END_SESSION", 1 },
            { "LIST_SESSIONS", 0 },
            { "PING", 0 },
            { "QUIT", 0 }
    };

    const auto it = expected_params.find(request->command);

    if (it == expected_params.end()) {
        return sendAll(Protocol::formatError(
            "INVALID_COMMAND",
            "Unsupported command"
        ));
    }

    if (request->params.size() != it->second) {
        return sendAll(Protocol::formatError(
            "INVALID_PARAMETERS",
            "Incorrect number of parameters"
        ));
    }

    // Public commands
    if (request->command == "PING") {
        return sendAll(Protocol::formatOK("PONG"));
    }

    if (request->command == "QUIT") {
        if (!sendAll(Protocol::formatOK("BYE"))) {
            return false;
        }

        return false;
    }

    // REGISTER|username|password
    if (request->command == "REGISTER") {
        const std::string& username = request->params[0];
        const std::string& password = request->params[1];

        if (!isValidProtocolField(username) ||
            !isValidProtocolField(password)) {
            return sendAll(Protocol::formatError(
                "INVALID_CREDENTIAL_FORMAT",
                "Username or password contains invalid characters"
            ));
        }

        if (!user_manager_.registerUser(username, password)) {
            // Avoid revealing whether the username already exists.
            return sendAll(Protocol::formatError(
                "REGISTRATION_FAILED",
                "Unable to register this account"
            ));
        }

        return sendAll(Protocol::formatOK(
            "REGISTERED",
            username
        ));
    }

    // LOGIN|username|password
    if (request->command == "LOGIN") {
        const std::string& username = request->params[0];
        const std::string& password = request->params[1];

        if (!isValidProtocolField(username) ||
            !isValidProtocolField(password)) {
            return sendAll(Protocol::formatError(
                "INVALID_CREDENTIAL_FORMAT",
                "Invalid credential format"
            ));
        }

        if (isAuthenticated()) {
            return sendAll(Protocol::formatError(
                "ALREADY_AUTHENTICATED",
                "This connection already has an active session"
            ));
        }

        // Check the client's IP before performing expensive password verification.
        if (auth_rate_limiter_.isBlocked(client_ip_)) {
            return sendAll(Protocol::formatError(
                "RATE_LIMITED",
                "Too many failed login attempts. Try again later"
            ));
        }

        // Authenticate before attempting to create a session.
        if (!user_manager_.authenticate(username, password)) {
            auth_rate_limiter_.recordFailure(client_ip_);

            return sendAll(Protocol::formatError(
                "INVALID_CREDENTIALS",
                "Invalid username or password"
            ));
        }

        // A successful login clears the failure history for this IP.
        auth_rate_limiter_.recordSuccess(client_ip_);

        // SessionManager atomically prevents duplicate active logins.
        auto new_session =
            session_manager_.createSession(username);

        if (!new_session.has_value()) {
            return sendAll(Protocol::formatError(
                "SESSION_UNAVAILABLE",
                "Unable to create a session"
            ));
        }

        // Keep the session ID private to this ClientHandler.
        session_id_.swap(*new_session);

        return sendAll(Protocol::formatOK(
            "LOGIN_SUCCESS",
            username
        ));
    }

    // Logout
    if (request->command == "LOGOUT") {
        if (!isAuthenticated()) {
            return sendAll(Protocol::formatError(
                "NOT_AUTHENTICATED",
                "Please log in first"
            ));
        }

        cleanupSession();

        return sendAll(Protocol::formatOK("LOGOUT_SUCCESS"));
    }

    // Protected commands
    if (!isAuthenticated()) {
        return sendAll(Protocol::formatError(
            "AUTHENTICATION_REQUIRED",
            "Please log in before using this command"
        ));
    }

    // LIST_USERS
    if (request->command == "LIST_USERS") {
        const auto usernames = user_manager_.getAllUsernames();

        const std::string prefix = "OK|USER_LIST|";
        const std::string suffix = "|MORE";
        const std::size_t budget = MAX_MESSAGE_SIZE - prefix.size() - suffix.size();
        std::string payload;
        bool truncated = false;

        for (std::size_t i = 0; i < usernames.size(); ++i) {
            const std::size_t separator = payload.empty() ? 0 : 1;

            if (payload.size() > budget ||
                separator > budget - payload.size() ||
                usernames[i].size() > budget - payload.size() - separator) {
                truncated = true;
                break;
            }

            if (separator != 0) payload += ",";
            payload += usernames[i];
        }

        if (truncated) payload += suffix;

        return sendAll(Protocol::formatOK(
            "USER_LIST",
            payload
        ));
    }

    // These commands are reserved for the next implementation stage.
    // Authentication is already enforced.
    return sendAll(Protocol::formatError(
        "NOT_IMPLEMENTED",
        "Command is not implemented yet"
    ));
}
