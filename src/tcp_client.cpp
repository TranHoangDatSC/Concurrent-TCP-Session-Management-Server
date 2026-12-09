#include "tcp_client.hpp"
#include "protocol.hpp"

#include <sys/socket.h> // POSIX socket I/O (recv, send)
#include <arpa/inet.h>  // For sockaddr_in and inet_pton

#include <cerrno>
#include <cstring>
#include <utility>

bool TCPClient::sendAll(const std::string& data) {
    if (!socket_fd_.valid()) return false;

    std::size_t sent = 0;

    while (sent < data.size()) {
        const ssize_t n = ::send(
            socket_fd_.get(),
            data.data() + sent,
            data.size() - sent,
            MSG_NOSIGNAL
        );

        if (n > 0) sent += static_cast<std::size_t>(n);
        else if (n < 0 && errno == EINTR) continue;
        else return false;
    } return true;
}

std::optional<std::string> TCPClient::receiveLine() {
    if (!socket_fd_.valid()) return std::nullopt;

    while (true) {
        // Check whether the buffer already contains a complete line
        const std::size_t position = recv_buffer_.find('\n');

        if (position != std::string::npos) {
            if (position > MAX_MESSAGE_SIZE) {
                close();
                return std::nullopt;
            }

            std::string line = recv_buffer_.substr(0, position);

            // Remove the returned line and its newline delimiter from the buffer
            recv_buffer_.erase(0, position + 1);
            return line;
        }

        // Reject an incomplete frame that exceeds the size limit
        if (recv_buffer_.size() > MAX_MESSAGE_SIZE) {
            close();
            return std::nullopt;
        }

        char buffer[1024];
        const ssize_t n = ::recv(
            socket_fd_.get(),
            buffer,
            sizeof(buffer),
            0
        );

        if (n > 0) {
            recv_buffer_.append(
                buffer,
                static_cast<std::size_t>(n)
            );
        }

        else if (n == 0) {
            // The server has closed the connection
            close();
            return std::nullopt;
        }

        else if (errno == EINTR) continue;

        else {
            close();
            return std::nullopt;
        }
    }
}

std::string TCPClient::connectToServer(const std::string& ip, std::uint16_t port) {
    if (socket_fd_.valid())
        return "Already connected to a server";

    // Create a temporary socket
    UniqueFd new_socket_fd(::socket(AF_INET, SOCK_STREAM, 0));

    if (!new_socket_fd.valid())
        return "Failed to create socket: " + std::string(std::strerror(errno));

    sockaddr_in server_addr{};

    // Set address family to IPv4 and Convert port to network byte order
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);

    // Convert the IPv4 address from string to binary format
    const int result = inet_pton(
        AF_INET,
        ip.c_str(),
        &server_addr.sin_addr
    );

    if (result == 0) return "Invalid IPv4 address: " + ip;

    if (result < 0) return "IP conversion error: " + std::string(std::strerror(errno));

    // Establish the TCP connection
    if (::connect(
        new_socket_fd.get(),
        // Cast address struct pointer to sockaddr* for bind()
        reinterpret_cast<sockaddr*>(&server_addr),
        sizeof(server_addr)
    ) < 0) return "Failed to connect: " + std::string(std::strerror(errno));

    // Transfer socket ownership to the client
    socket_fd_ = std::move(new_socket_fd);

    recv_buffer_.clear();

    return "Successfully connected to server at " + ip + ":" + std::to_string(port);
}

std::optional<std::string> TCPClient::sendRequest(const std::string& request) {
    if (!socket_fd_.valid())
        return std::nullopt;

    // A request must contain exactly one frame
    if (request.empty()
        || request.find('\n') != std::string::npos
        || request.size() > MAX_MESSAGE_SIZE)
        return std::nullopt;

    // Append the newline delimiter
    const std::string request_with_newline = request + '\n';

    if (!sendAll(request_with_newline)) {
        close();
        return std::nullopt;
    }

    return receiveResponse();
}

std::optional<std::string> TCPClient::receiveResponse() {
    // Return one complete response line
    return receiveLine();
}

void TCPClient::close() {
    socket_fd_.reset();
    recv_buffer_.clear();
}

bool TCPClient::isConnected() const noexcept {
    return socket_fd_.valid();
}
