#include "tcp_server.hpp"
#include "terminal_ui.hpp"

#include <iostream>
#include <string>

int main() {
    constexpr std::uint16_t SERVER_PORT = 8080;

    TCPServer server(SERVER_PORT);

    if (!server.start()) return 1;

    TerminalUI::print_system("[MAIN] Type 'quit' to stop the server\n");

    std::string command;

    while (std::getline(std::cin, command)) {
        if (command == "quit") break;
        TerminalUI::print_system("[MAIN] Type 'quit' to stop the server\n");
    }

    server.stop();

    return 0;
}
