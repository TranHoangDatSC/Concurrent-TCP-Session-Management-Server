#pragma once

#include "unique_fd.hpp"
#include "user_manager.hpp"
#include "session_manager.hpp"
#include "authentication_rate_limiter.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

class TCPServer {
private:
    static constexpr std::size_t MAX_CLIENTS = 20;

    // Unsigned 16-bit integer
    std::uint16_t port_;

    // Server owns the listening socket
    UniqueFd listen_fd_;

    // Controls the accept loop
    std::atomic<bool> running_{ false };

    // Thread responsible for accepting new connections
    std::thread accept_thread_;

    // Worker threads, one per client
    std::vector<std::thread> workers_;

    // Non-owning connection registry with duplicated shutdown handles
    std::mutex clients_mutex_;
    std::unordered_map<std::size_t, UniqueFd> active_clients_;

    std::size_t next_client_id_ = 1;

    // One shared account database and session registry for the server.
    // These must outlive all ClientHandler worker threads.
    UserManager user_manager_;
    SessionManager session_manager_;
    AuthenticationRateLimiter auth_rate_limiter_;

    void acceptLoop();
    void removeClient(std::size_t client_id) noexcept;

public:
    explicit TCPServer(std::uint16_t port = 8080) noexcept;

    ~TCPServer() noexcept;

    TCPServer(const TCPServer&) = delete;
    TCPServer& operator=(const TCPServer&) = delete;

    bool start();
    void stop() noexcept;
};
