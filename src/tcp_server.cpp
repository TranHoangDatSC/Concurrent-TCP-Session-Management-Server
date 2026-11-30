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

void TCPServer::acceptLoop() {
    while (running_.load()) {
        // Wait for incoming connections
        // A timeout allows the loop to periodically check running_
        pollfd server_poll{};
        server_poll.fd = listen_fd_.get();
        server_poll.events = POLLIN;

        int poll_result = ::poll(&server_poll, 1, 500);

        if (poll_result == 0) continue;

        if (poll_result < 0) {
            if (errno == EINTR) continue;

            std::cerr << "[ERROR] poll(): "
                << std::strerror(errno) << '\n';
            break;
        }

        if (!running_.load()) break;

        if (server_poll.revents & (POLLERR | POLLHUP | POLLNVAL)) {
            std::cerr << "[ERROR] Listening socket is no longer available\n";
            break;
        }

        // Accept a new client connection
        sockaddr_in client_address{};
        socklen_t client_length = sizeof(client_address);

        int raw_client_fd = ::accept(
            listen_fd_.get(),
            reinterpret_cast<sockaddr*>(&client_address),
            &client_length
        );

        if (raw_client_fd < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
                continue;

            if (!running_.load()) break;

            std::cerr << "[ERROR] accept(): "
                << std::strerror(errno) << '\n';

            continue;
        }

        // TCPServer temporarily owns the accepted client socket
        UniqueFd client_fd(raw_client_fd);

        // Enforce the maxium number of active clients
        {
            std::lock_guard<std::mutex> lock(clients_mutex_);

            if (active_clients_.size() >= MAX_CLIENTS) {
                std::cerr << "[SERVER] Maximum client limit reached\n";
                continue;
            }
        }

        // Duplicate the descriptor for safe server-side shutdown
        int shutdown_raw_fd = ::dup(client_fd.get());

        if (shutdown_raw_fd < 0) {
            std::cerr << "[ERROR] dup(): "
                << strerror(errno) << '\n';
            continue;
        }

        UniqueFd shutdown_fd(shutdown_raw_fd);
        std::size_t client_id = 0;

        try {
            // Register the client before starting its worker
            {
                std::lock_guard<std::mutex> lock(clients_mutex_);
                client_id = next_client_id_++;

                active_clients_.emplace(
                    client_id,
                    std::move(shutdown_fd)
                );
            }

            // Transfer the accepted socket to ClientHandler
            workers_.emplace_back(
                [this, client_id, client = std::move(client_fd)]() mutable {
                    ClientHandler handler(std::move(client));

                    std::cout << "[SERVER] Client "
                        << client_id << " connected\n";

                    handler.run();

                    std::cout << "[SERVER] Client "
                        << client_id << " disconnected\n";

                    removeClient(client_id);
                }
            );
        }

        catch (const std::exception& e) {
            removeClient(client_id);
            std::cerr << "[ERROR] Cannot create client worker: "
                << e.what() << '\n';
        }
    }

    running_.store(false);
    std::cout << "[SERVER] Accept loop stopped\n";
}

void TCPServer::removeClient(std::size_t client_id) noexcept {
    std::lock_guard<std::mutex> lock(clients_mutex_);
    active_clients_.erase(client_id);
}

void TCPServer::stop() noexcept {
    if (!running_.load() &&
        !accept_thread_.joinable() &&
        workers_.empty() &&
        !listen_fd_.valid()) {
        return;
    }

    running_.store(false);

    // Wait until the accept loop has completely stopped
    if (accept_thread_.joinable())
        accept_thread_.join();

    // Wake up all active client handlers
    {
        std::lock_guard<std::mutex> lock(clients_mutex_);

        for (auto& [client_id, shutdown_fd] : active_clients_) {
            if (shutdown_fd.valid())
                ::shutdown(shutdown_fd.get(), SHUT_RDWR);
        }
    }

    // Wait for all worker threads to finish
    for (auto& worker : workers_)
        if (worker.joinable())
            worker.join();

    workers_.clear();

    // Release all duplicated shutdown descriptors
    {
        std::lock_guard<std::mutex> lock(clients_mutex_);
        active_clients_.clear();
    }

    // Close the listening socket
    listen_fd_.reset();

    std::cout << "[SERVER] Server stopped\n";
}
