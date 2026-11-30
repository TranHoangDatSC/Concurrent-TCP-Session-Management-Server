#include "tcp_server.hpp"
#include "client_handler.hpp"

#include <sys/socket.h>
#include <netinet/in.h>
#include <poll.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <iostream>
#include <utility>
#include <exception>

TCPServer::TCPServer(std::uint16_t port) noexcept : port_(port) {}
TCPServer::~TCPServer() noexcept { stop(); }

void TCPServer::start() {
    if (running_.load() || accept_thread_.joinable()) {
        std::cerr << "[ERROR] Server is already running or not fully stopped\n";
        return;
    }

    // Create an IPv4 TCP listening socket
    UniqueFd server_fd(::socket(AF_INET, SOCK_STREAM, 0));

    if (!server_fd.valid()) {
        std::cerr << "[ERROR] socket(): "
            << std::strerror(errno) << '\n';
        return;
    }

    // Allow the server to reuse its local address
    int reuse = 1;

    if (::setsockopt(
        server_fd.get(),
        SOL_SOCKET,
        SO_REUSEADDR,
        &reuse,
        sizeof(reuse)
    ) < 0) {
        std::cerr << "[ERROR] setsockopt(): "
            << std::strerror(errno) << '\n';
        return;
    }

    // Configure the server address
    sockaddr_in server_address{};
    server_address.sin_family = AF_INET;
    server_address.sin_addr.s_addr = htonl(INADDR_ANY);
    server_address.sin_port = htons(port_);

    // Bind the socket to the configured IP address and port
    if (::bind(
        server_fd.get(),
        reinterpret_cast<sockaddr*>(&server_address),
        sizeof(server_address)
    ) < 0) {
        std::cerr << "[ERROR] bind(): "
            << std::strerror(errno) << '\n';
        return;
    }

    // Start listening for incoming connections
    if (::listen(server_fd.get(), SOMAXCONN) < 0) {
        std::cerr << "[ERROR] listen(): "
            << std::strerror(errno) << '\n';
        return;
    }

    // Transfer ownership of the listening socket to TCPServer
    listen_fd_ = std::move(server_fd);
    running_.store(true);

    try {
        // Start the connection-accepting thread
        accept_thread_ = std::thread(
            &TCPServer::acceptLoop,
            this
        );
    }
    catch (const std::exception& e) {
        running_.store(false);
        listen_fd_.reset();

        std::cerr << "[ERROR] Cannot start accept thread: "
            << e.what() << '\n';
        return;
    }
    std::cout << "[SERVER] Listening on port "
        << port_ << '\n';
}

