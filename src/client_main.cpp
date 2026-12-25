#include "tcp_client.hpp"
#include "protocol.hpp"
#include "terminal_ui.hpp"

#include <iostream>
#include <string>
#include <termios.h>
#include <unistd.h>

class TerminalEchoGuard {
private:
    // Stores the original terminal configuration to restore it upon exit
    termios original_settings_{};
    bool active_ = false;

public:
    TerminalEchoGuard() noexcept {
        if (tcgetattr(
            STDIN_FILENO,
            &original_settings_
        ) != 0) return;

        termios hidden_settings = original_settings_;
        hidden_settings.c_lflag &= ~ECHO;

        if (tcsetattr(
            STDIN_FILENO,
            TCSAFLUSH,
            &hidden_settings) == 0)
            active_ = true;
    }

    ~TerminalEchoGuard() noexcept {
        if (active_)
            tcsetattr(
                STDIN_FILENO,
                TCSAFLUSH,
                &original_settings_
            );
    }

    TerminalEchoGuard(const TerminalEchoGuard&) = delete;
    TerminalEchoGuard& operator=(const TerminalEchoGuard&) = delete;

    bool isActive() const noexcept {
        return active_;
    }
};

bool readHiddenPassword(std::string& password) {
    TerminalUI::print_prompt("Password: ");

    TerminalEchoGuard echo_guard;

    if (!echo_guard.isActive()) {
        std::cout << '\n';
        TerminalUI::print_error("Unable to disable terminal echo.");
        return false;
    }

    const bool success = static_cast<bool>(
        std::getline(std::cin, password)
        );

    // echo_guard restores terminal settings when leaving this function
    std::cout << '\n';
    return success;
}

int main() {
    const std::string server_ip = "127.0.0.1";
    constexpr int server_port = 8080;

    // Initialize with an invalid socket
    TCPClient client;

    const std::string result = client.connectToServer(server_ip, server_port);

    if (!client.isConnected()) {
        TerminalUI::print_error(result);
        return 1;
    }

    TerminalUI::print_success(result);

    // Display and parse a raw server response
    auto printResponse = [](const std::string& raw_response) {
        const auto response = Protocol::parseResponse(raw_response);

        if (!response.has_value()) {
            TerminalUI::print_error("Invalid response format: " + raw_response);
            return;
        }

        std::string formatted = response->code;
        if (!response->payload.empty()) {
            formatted += " | " + response->payload;
        }

        if (response->ok) {
            TerminalUI::print_success(formatted);
        } else {
            TerminalUI::print_error(formatted);
        }
        };

    while (true) {
        std::string request;
        TerminalUI::print_prompt("Enter request (or 'exit' to quit): ");

        if (!std::getline(std::cin, request)) break;

        if (request == "exit") {
            // Ask the server to close the session gracefully
            const auto response = client.sendRequest("QUIT");
            if (response.has_value()) printResponse(*response);
            break;
        }

        // Handle authentication commands separately to hide passwords
        if (request == "REGISTER" || request == "LOGIN") {
            const std::string command = request;
            std::string username;
            std::string password;

            TerminalUI::print_prompt("Username: ");
            if (!std::getline(std::cin, username)) break;
            if (!readHiddenPassword(password)) break;

            request = command + "|" + username + "|" + password;
        }

        else if (request.rfind("REGISTER|", 0) == 0 ||
            request.rfind("LOGIN|", 0) == 0) {
            TerminalUI::print_warning("Please enter REGISTER or LOGIN without parameters "
                "to use hidden password input.");
            continue;
        }

        const auto response = client.sendRequest(request);
        if (response.has_value())
            printResponse(*response);

        else {
            TerminalUI::print_error("Failed to receive a response.");
            if (!client.isConnected())
                break;
        }
    }

    client.close();
    return 0;
}
