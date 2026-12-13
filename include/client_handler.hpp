#pragma once

#include "unique_fd.hpp"
#include "user_manager.hpp"
#include "session_manager.hpp"

#include <string>

class ClientHandler {
private:
    UniqueFd client_fd_;
    std::string recv_buffer_;

    // Shared managers are owned by TCPServer.
    UserManager& user_manager_;
    SessionManager& session_manager_;

    // The session belongs exclusively to this connection.
    std::string session_id_;

    bool sendAll(const std::string& data);
    bool handleLine(const std::string& line);

    bool isAuthenticated();
    void cleanupSession();

public:
    ClientHandler(
        UniqueFd client_fd,
        UserManager& user_manager,
        SessionManager& session_manager
    ) noexcept;

    ~ClientHandler() noexcept = default;

    ClientHandler(const ClientHandler&) = delete;
    ClientHandler& operator=(const ClientHandler&) = delete;

    ClientHandler(ClientHandler&&) noexcept = default;
    ClientHandler& operator=(ClientHandler&&) noexcept = default;

    void run();

    int getClientFd() const noexcept;
};
