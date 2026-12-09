#include "tcp_client.hpp"
#include "protocol.hpp"

#include <iostream>
#include <string>

int main() {
    const std::string server_ip = "127.0.0.1";
    constexpr int server_port = 8080;

    // Initialize with an invalid socket
    TCPClient client;

    const std::string result = client.connectToServer(server_ip, server_port);

    if (!client.isConnected()) {
        std::cerr << result << '\n';
        return 1;
    }

    std::cout << result << '\n';

    // Display and parse a raw server response
    auto printResponse = [](const std::string& raw_response) {
        const auto response = Protocol::parseResponse(raw_response);

        if (!response.has_value()) {
            std::cerr << "Invalid response format: " << raw_response << '\n';
            return;
        }

        std::cout << (response->ok ? "OK" : "ERROR") << " | " << response->code;

        if (!response->payload.empty()) std::cout << " | " << response->payload;

        std::cout << '\n';
        };

    while (true) {
        std::string request;
        std::cout << "Enter request (or 'exit' to quit): ";

        if (!std::getline(std::cin, request)) break;

        if (request == "exit") {
            // Ask the server to close the session gracefully
            const auto response = client.sendRequest("QUIT");

            if (response.has_value()) printResponse(*response);

            break;
        }

        const auto response = client.sendRequest(request);

        if (response.has_value())
            printResponse(*response);

        else {
            std::cerr << "Failed to receive a response \n";
            if (!client.isConnected())
                break;
        }
    }

    client.close();
    return 0;
}
