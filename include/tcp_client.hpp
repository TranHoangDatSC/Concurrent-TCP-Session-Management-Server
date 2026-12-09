#pragma once

#include <optional>
#include <string>
#include <cstdint>

#include "unique_fd.hpp"

class TCPClient {
private:
    // Owns the TCP socket
    UniqueFd socket_fd_;

    // Stores incoming data until complete lines are available
    std::string recv_buffer_;

    // Send all bytes, handle partial sends and interruptions (EINTR)
    bool sendAll(const std::string& data);

    // Keep extra receive data in recv_buffer_ until a complete line is received
    std::optional<std::string> receiveLine();

public:
    // Constructor initializes the TCPClient with an optional socket file descriptor
    explicit TCPClient() = default;

    // Destructor releases the socket file descriptor
    ~TCPClient() noexcept = default;

    // Prevent copying because the socket has unique ownership
    TCPClient(const TCPClient&) = delete;
    TCPClient& operator=(const TCPClient&) = delete;

    // Allow ownership transfer
    TCPClient(TCPClient&&) noexcept = default;
    TCPClient& operator=(TCPClient&&) noexcept = default;

    std::string connectToServer(const std::string& ip, std::uint16_t port);
    std::optional<std::string> sendRequest(const std::string& request);
    std::optional<std::string> receiveResponse();

    void close();
    bool isConnected() const noexcept;
};
