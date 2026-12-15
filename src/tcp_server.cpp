#include "tcp_server.hpp"
#include "client_handler.hpp"
#include "terminal_ui.hpp"

#include <sys/socket.h>
#include <netinet/in.h>
#include <poll.h>
#include <unistd.h>

/**
 * Provides inet_ntop() to convert an IPv4 address
 * from binary form to a string representation.
 */
#include <arpa/inet.h>

#include <cerrno>
#include <cstring>
#include <iostream>
#include <utility>
#include <exception>

TCPServer::TCPServer(std::uint16_t port) noexcept : port_(port) {}
TCPServer::~TCPServer() noexcept {
    // Ensure that if stop() is not called externally
    // The socket/thread are still cleaned up when the object is destroyed
    stop();
}

bool TCPServer::start() {
    if (running_.load() || accept_thread_.joinable()) {
        std::cerr << "[ERROR] Server is already running or not fully stopped\n";
        return false;
    }

    // Create an IPv4 TCP listening socket
    // (AF_INET = IPv4, SOCK_STREAM = TCP)
    UniqueFd server_fd(::socket(AF_INET, SOCK_STREAM, 0));
    if (!server_fd.valid()) {
        std::cerr << "[ERROR] socket(): "
            << std::strerror(errno) << '\n';
        return false;
    }

    // Allow the server to reuse its local address
    int reuse = 1;

    if (::setsockopt(
        server_fd.get(),
        SOL_SOCKET,   // Socket-level option
        SO_REUSEADDR, // Allow immediate reuse local addr/port (avoid TIME_WAIT errors)
        &reuse,
        sizeof(reuse)
    ) < 0) {
        std::cerr << "[ERROR] setsockopt(): "
            << std::strerror(errno) << '\n';
        return false;
    }

    // Configure the server address
    sockaddr_in server_address{};
    server_address.sin_family = AF_INET;                // IPv4-style Address
    server_address.sin_addr.s_addr = htonl(INADDR_ANY); // Listen on all IPs (0.0.0.0)
    server_address.sin_port = htons(port_);             // Assign the port to listen on

    // Bind the socket to the configured IP address and port
    if (::bind(
        server_fd.get(),
        // Cast address struct pointer to sockaddr* for bind()
        reinterpret_cast<sockaddr*>(&server_address),
        sizeof(server_address)
    ) < 0) {
        std::cerr << "[ERROR] bind(): "
            << std::strerror(errno) << '\n';
        return false;
    }

    // Start listening for incoming connections
    if (::listen(
        server_fd.get(),
        SOMAXCONN        // Max pending connections queue size allow by OS
    ) < 0) {
        std::cerr << "[ERROR] listen(): "
            << std::strerror(errno) << '\n';
        return false;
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
        return false;
    }

    std::cout << "[SERVER] Listening on port "
        << port_ << '\n';

    return true;
}

void TCPServer::acceptLoop() {
    while (running_.load()) {
        // Wait for incoming connections
        // A timeout allows the loop to periodically check running_
        pollfd server_poll{};
        server_poll.fd = listen_fd_.get();
        server_poll.events = POLLIN;

        // Wait for a maximum of 500ms
        // If no client is present, return 0 so that loop can cycle back to check running
        int poll_result = ::poll(&server_poll, 1, 500);

        // 500ms have passed and no one has connected -> repeat the loop
        if (poll_result == 0) continue;

        // Temporarily interrupted by a system signal -> retrying
        if (poll_result < 0) {
            if (errno == EINTR) continue;

            std::cerr << "[ERROR] poll(): "
                << std::strerror(errno) << '\n';
            break; // If an error actually occurs -> Exit the loop
        }

        // Check the running_ flag again after poll() returns (in case stop() was just called)
        if (!running_.load()) break;

        // Break loop if listening socket has an error, hangs up, or has an invalid fd
        if (server_poll.revents & (
            POLLERR            // Socket error condition
            | POLLHUP          // Hang-up / disconnected
            | POLLNVAL)) {     // Invalid fd (not open)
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
            // Temporarily no connection / disconnected / non-blocking -> retry in the next cycle
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
                continue;

            if (!running_.load()) break;

            std::cerr << "[ERROR] accept(): "
                << std::strerror(errno) << '\n';

            continue;
        }

        // TCPServer temporarily owns the accepted client socket
        UniqueFd client_fd(raw_client_fd);

        // Convert the client's IPv4 address to a readable string
        char client_ip_buffer[INET_ADDRSTRLEN];

        if (::inet_ntop(
            AF_INET,
            &client_address.sin_addr,
            client_ip_buffer,
            sizeof(client_ip_buffer)
        ) == nullptr) {
            std::cerr << "[ERROR] inet_ntop(): "
                << std::strerror(errno) << "\n";
            continue;
        }

        const std::string client_ip(client_ip_buffer);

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

                if (active_clients_.size() >= MAX_CLIENTS) {
                    std::cerr << "[SERVER] Maximum client limit reached\n";
                    continue;
                }

                client_id = next_client_id_++;

                active_clients_.emplace(
                    client_id,
                    std::move(shutdown_fd)
                );
            }

            // Transfer the accepted socket to ClientHandler
            workers_.emplace_back(
                [this,
                client_id,
                client_ip,
                client = std::move(client_fd)]() mutable {
                    try {
                        ClientHandler handler(
                            std::move(client),
                            user_manager_,
                            session_manager_,
                            auth_rate_limiter_,
                            client_ip
                        );

                        std::cout << "[SERVER] Client "
                            << client_id << " connected\n";

                        handler.run();

                        std::cout << "[SERVER] Client "
                            << client_id << " disconnected\n";
                    }
                    catch (const std::exception& e) {
                        std::cerr
                            << "[ERROR] Client worker exception: "
                            << e.what() << '\n';
                    }
                    catch (...) {
                        std::cerr
                            << "[ERROR] Unknown client worker exception\n";
                    }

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
    // Lock the mutex to ensure that deletion operations on active_clients_ are thread-safe
    std::lock_guard<std::mutex> lock(clients_mutex_);
    active_clients_.erase(client_id);
}

void TCPServer::stop() noexcept {
    // If the Server has completely stopped and there are no remaining threads/sockets, exit early
    if (!running_.load() &&
        !accept_thread_.joinable() &&
        workers_.empty() &&
        !listen_fd_.valid()) {
        return;
    }

    // Clear running_ flag to notify acceptLoop() and other threads that server is shutting down
    running_.store(false);

    // Wait until the accept loop has completely stopped
    if (accept_thread_.joinable())
        accept_thread_.join();

    // Interrupt all active client connections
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

    TerminalUI::print_system("[SERVER] Server stopped");
}
