# CTSMS — System Architecture

**Project:** Concurrent TCP Session Management Server (CTSMS)
**Document Version:** 1.1
**Status:** Updated Implementation Design
**Language:** C++17
**Platform:** Linux
**Network:** TCP/IP

---

## 1. Introduction

### 1.1 Purpose

This document describes the software architecture of the Concurrent TCP Session Management Server (CTSMS).

It explains the main components, their responsibilities, communication flow, resource ownership, thread management, and security-related design.

The document reflects the current implementation. Features that are planned but not implemented are clearly marked.

### 1.2 System Scope

CTSMS is a terminal-based TCP client-server application. It supports multiple clients connecting to one server at the same time.

The current implementation provides:

- TCP server startup and client connection handling.
- Multiple client connections using worker threads.
- Text-based message framing.
- User registration and authentication.
- Password hashing with Argon2id.
- Listing registered usernames.
- Connection-scoped authentication session management.
- Authentication rate limiting by client IPv4 address.
- A 45-second client idle timeout.
- Safe socket ownership using RAII.
- Server shutdown and client connection cleanup.

The current implementation does not provide two-party logical communication sessions.

The following commands are reserved but not implemented:

- `CREATE_SESSION`
- `ACCEPT_SESSION`
- `REJECT_SESSION`
- `END_SESSION`
- `LIST_SESSIONS`

These commands currently return a `NOT_IMPLEMENTED` response.

CTSMS is an educational networking project. It is not a production telecommunications platform, SIP server, IMS/CSCF implementation, PBX, or media server.

### 1.3 Design Constraints

The system follows these design constraints:

- The project uses C++17.
- The server runs on Linux.
- The application uses TCP sockets for network communication.
- The server supports multiple clients concurrently.
- Each connected client is handled by a separate worker thread.
- Shared data must be protected against concurrent access.
- Socket descriptors must have clear ownership.
- Network messages use newline-based framing.
- The maximum message payload is 1024 bytes, excluding the newline delimiter.
- User and session data are stored in memory.
- The current server uses IPv4 addresses for client connections and authentication rate limiting.

### 1.4 Design Principles

The architecture follows these principles:

1. **Single Responsibility:** Each component has a clear responsibility.
2. **Encapsulation:** Internal data is accessed through public methods.
3. **RAII:** Resource lifetime is managed by C++ object lifetime.
4. **Thread Safety:** Shared data is protected by mutexes or atomic variables.
5. **Separation of Concerns:** Network I/O, protocol handling, authentication, and session management are separated.
6. **Error Handling:** Network and system errors are handled without relying on successful operations.
7. **Implementation Accuracy:** Documentation must not describe planned features as completed features.

---

## 2. Architecture Diagram and Component Overview

### 2.1 High-Level Architecture

CTSMS uses a multi-client TCP server architecture.

```text
                         TCP CLIENTS
                    +---------+---------+
                    |                   |
               +---------+         +---------+
               | Client 1|         | Client 2|
               +----+----+         +----+----+
                    |                   |
                    +---------+---------+
                              |
                         TCP Connection
                              |
                    +---------v---------+
                    |     TCPServer     |
                    |                   |
                    | - Listen Socket   |
                    | - Accept Thread   |
                    | - Worker Threads  |
                    | - Client Registry |
                    +---------+---------+
                              |
                    +---------v---------+
                    |   ClientHandler   |
                    |                   |
                    | - Receive Data    |
                    | - Frame Messages  |
                    | - Handle Commands|
                    | - Send Responses  |
                    +---------+---------+
                              |
                    +---------v---------+
                    |      Protocol     |
                    |                   |
                    | - Parse Messages  |
                    | - Format Responses|
                    +---------+---------+
                              |
              +---------------+----------------+
              |               |                |
       +------v------+ +------v-------+ +------v----------------+
       | UserManager | | SessionManager| | AuthenticationRate   |
       |             | |              | | Limiter               |
       +------+------+-+------+-------+ +-----------------------+
              |               |
       +------v------+ +------v------+
       |PasswordHasher| | Session Data|
       +-------------+ +-------------+

       Cross-cutting utility:
       UniqueFd — RAII ownership of file descriptors
```

`UniqueFd` is a resource-management utility. It is used by components that own socket file descriptors. It is not a separate message-processing stage.

### 2.2 Main Components

| Component | Main Responsibility |
|---|---|
| TCPServer | Creates the listening socket, accepts clients, manages worker threads, and coordinates shutdown. |
| ClientHandler | Handles one connected client, receives data, extracts messages, processes commands, and sends responses. |
| Protocol | Parses protocol messages and formats responses. |
| TCPClient | Connects to the server and sends requests from the terminal client application. |
| UserManager | Registers users, authenticates users, and stores registered user information. |
| PasswordHasher | Creates and verifies Argon2id password hashes. |
| SessionManager | Creates, finds, checks, and removes connection-scoped authentication sessions. |
| AuthenticationRateLimiter | Tracks failed authentication attempts by client IPv4 address. |
| UniqueFd | Owns and automatically closes one file descriptor. |
| TerminalUI | Prints formatted terminal messages and protects shared terminal output. |

---

## 3. Component Design

### 3.1 TCPServer

`TCPServer` manages the main server lifecycle.

Its responsibilities include:

- Creating an IPv4 TCP listening socket.
- Setting socket options such as `SO_REUSEADDR`.
- Binding the socket to the configured port.
- Listening for incoming connections.
- Accepting new clients.
- Creating a worker thread for each client.
- Tracking active client connections.
- Coordinating worker shutdown.
- Closing server resources safely.

The server uses a maximum client limit of 20 connections.

The accept loop uses `poll()` to wait for incoming connections. This allows the server to check its running state periodically.

The `start()` method returns a boolean value:

- `true` when the server starts successfully.
- `false` when startup fails.

The listening socket is managed through `UniqueFd`.

### 3.2 ClientHandler

Each `ClientHandler` manages one connected client.

Its responsibilities include:

- Owning the accepted client socket.
- Receiving data from the client.
- Maintaining a receive buffer.
- Extracting complete messages using newline framing.
- Processing multiple messages received together.
- Handling fragmented messages received across multiple reads.
- Validating and dispatching commands.
- Sending responses to the client.
- Managing the client's authentication state.
- Cleaning up the connection when it ends.

The handler uses `poll()` to monitor incoming client data.

The idle timeout is 45 seconds. The timeout is based on the time when the server last received data from the client.

Receiving data resets the idle timer. The received data does not need to contain a complete or valid message.

If the timeout is reached, the handler closes the connection through its normal cleanup path.

The receive buffer is preserved while waiting for more data. Therefore, a partial message is not discarded just because a `poll()` call times out.

`ClientHandler` uses the `Protocol` component to parse messages and format responses.

### 3.3 TCPClient

`TCPClient` provides the client-side network interface.

Its responsibilities include:

- Creating a TCP socket.
- Connecting to the server.
- Sending protocol requests.
- Receiving server responses.
- Closing the client socket safely.

The terminal client uses `TCPClient` to communicate with the server.

The client currently follows a request-response model. It sends a request and reads its response.

### 3.4 Protocol

The `Protocol` component handles protocol message parsing and response formatting.

It does not perform socket operations.

The protocol uses text messages with fields separated by the `|` character.

Each complete message ends with a newline character (`\n`).

Example requests:

```text
PING
REGISTER|alice|password123
LOGIN|alice|password123
LIST_USERS
QUIT
```

Example responses:

```text
OK|PONG
OK|REGISTERED
OK|LOGIN
OK|USER_LIST|alice,bob
OK|BYE
ERROR|INVALID_COMMAND
```

The maximum message payload is 1024 bytes, excluding the newline delimiter.

The `ClientHandler` is responsible for receiving TCP bytes and extracting complete frames. The `Protocol` component handles the message content after a complete frame is available.

### 3.5 UserManager and PasswordHasher

`UserManager` manages registered user accounts.

Its responsibilities include:

- Validating usernames.
- Registering new users.
- Authenticating users.
- Checking whether a username exists.
- Deleting user records.
- Returning all registered usernames.

Usernames must contain between 1 and 32 characters. Allowed characters are:

- Letters (`a-z`, `A-Z`)
- Numbers (`0-9`)
- Underscore (`_`)
- Hyphen (`-`)
- Period (`.`)

`UserManager` protects its shared user data with a mutex.

Password hashing and verification are handled by the separate `PasswordHasher` component.

`PasswordHasher` uses Argon2id with the following parameters:

| Parameter | Value |
|---|---:|
| Algorithm | Argon2id |
| Time Cost | 3 |
| Memory Cost | 65536 KiB |
| Parallelism | 1 |
| Salt Size | 16 bytes |
| Hash Size | 32 bytes |

The salt is generated using Linux `getrandom()`.

Password verification is performed outside the `UserManager` mutex to avoid holding the user-data lock during an expensive hashing operation.

User records are currently stored in memory. They are not saved to a persistent database or file.

**Important:** `LIST_USERS` returns registered usernames, not online users. `UserManager` does not track active client connections or online status.

### 3.6 SessionManager

`SessionManager` currently manages connection-scoped authentication sessions.

Its responsibilities include:

- Creating authentication sessions.
- Generating random session identifiers.
- Finding sessions.
- Checking whether a user has an active session.
- Removing sessions.
- Checking session expiration.
- Removing expired sessions during session creation.

Session identifiers contain 32 random bytes and are represented as 64 hexadecimal characters.

The default session lifetime is 30 minutes.

The system allows only one active authentication session per user.

Each `ClientHandler` stores its own session identifier. The client does not provide or choose this identifier.

`SessionManager` protects its shared session data with a mutex.

**Important distinction:**

These authentication sessions are not two-party logical communication sessions.

The two-party session commands are reserved but are not implemented in the current version. The current `SessionManager` does not implement invitation, acceptance, rejection, or communication-session listing workflows.

---

## 4. Client Connection Lifecycle

The normal client connection lifecycle is:

1. `TCPServer::start()` creates the listening socket.
2. The server binds the socket to the configured IP address and port.
3. The server starts listening for incoming connections.
4. The accept thread waits for new client connections.
5. When a client connects, the server accepts the connection.
6. The server creates a `ClientHandler` for that connection.
7. The server starts a worker thread for the handler.
8. The handler receives data and extracts complete protocol messages.
9. The handler processes each command.
10. The handler sends the appropriate response.
11. The connection continues until the client disconnects, sends `QUIT`, an error occurs, or the idle timeout is reached.
12. The handler removes its connection-scoped authentication session when necessary.
13. The handler closes its owned client socket.
14. The worker thread finishes.

The registered user account remains in `UserManager` after a client disconnects.

Disconnecting a client does not delete the registered account.

The current implementation does not maintain an online-user list.

---

## 5. Communication Protocol

### 5.1 Transport

CTSMS uses TCP over IPv4.

TCP provides a reliable, ordered byte stream. However, TCP does not preserve application message boundaries.

Therefore, CTSMS uses newline-based message framing.

### 5.2 Message Format

The protocol uses the following format:

```text
COMMAND|PARAMETER1|PARAMETER2\n
```

The `|` character separates fields.

The newline character (`\n`) marks the end of a complete message.

### 5.3 Message Size

The maximum message payload is 1024 bytes, excluding the newline delimiter.

Messages larger than the configured limit are rejected.

### 5.4 Supported Commands

The current command set includes:

| Command | Authentication Required | Status |
|---|---|---|
| PING | No | Implemented |
| QUIT | No | Implemented |
| REGISTER | No | Implemented |
| LOGIN | No | Implemented |
| LOGOUT | No | Implemented |
| LIST_USERS | Yes | Implemented |
| CREATE_SESSION | Yes | Reserved / Not Implemented |
| ACCEPT_SESSION | Yes | Reserved / Not Implemented |
| REJECT_SESSION | Yes | Reserved / Not Implemented |
| END_SESSION | Yes | Reserved / Not Implemented |
| LIST_SESSIONS | Yes | Reserved / Not Implemented |

### 5.5 Request and Response Flow

The communication flow is:

1. The client sends a request.
2. The server receives TCP bytes.
3. `ClientHandler` extracts a complete message.
4. The handler processes the command.
5. The server sends a response.
6. The client reads the response.

Example:

```text
Client: PING
Server: OK|PONG
```

---

## 6. Logical Communication Session Design

This section describes the planned two-party logical communication session feature.

**This feature is not implemented in the current version.**

The planned design allows one authenticated user to create a logical session with another authenticated user.

The intended workflow is:

1. An authenticated user requests a new session.
2. The server checks the target user.
3. The server creates a pending session.
4. The target user accepts or rejects the request.
5. An accepted session becomes active.
6. Either participant may end the session.
7. Users may request a list of their logical sessions.

The planned states are:

| State | Description |
|---|---|
| PENDING | A session request is waiting for a response. |
| ACTIVE | Both users have accepted the session. |
| REJECTED | The target user rejected the request. |
| ENDED | The session has ended. |

These states describe a future feature only. They are not the current states managed by `SessionManager`.

The current implementation only manages connection-scoped authentication sessions.

---

## 7. Concurrency and Thread Safety

### 7.1 Thread-per-Client Model

CTSMS uses a thread-per-client model.

The main threads are:

- The main application thread.
- The server accept thread.
- One worker thread for each connected client.

The accept thread waits for incoming connections.

When a new client connects, the server creates a worker thread to handle that client.

Each worker thread runs its own `ClientHandler`.

This model provides a simple way to handle multiple clients concurrently.

The server limits active client connections to 20.

### 7.2 Shared Data Protection

Several components are shared between worker threads.

Their shared data is protected as follows:

| Component | Shared Data | Protection |
|---|---|---|
| UserManager | Registered users and password hashes | Mutex |
| SessionManager | Authentication session records and indexes | Mutex |
| AuthenticationRateLimiter | Failed login records by IPv4 address | Mutex |
| TerminalUI | Terminal output | Mutex |
| TCPServer | Running state | Atomic variable |
| TCPServer | Active client registry and worker management | Mutex |

Each `ClientHandler` also has its own connection state, including its socket and receive buffer.

That connection state is not shared directly with other handlers.

### 7.3 Thread Management

`TCPServer` is responsible for creating and joining worker threads.

The server stores worker threads and joins them during shutdown.

During shutdown, the server stops accepting new connections, shuts down active client sockets, and waits for worker threads to finish.

This prevents the server from destroying shared components while worker threads may still be using them.

---

## 8. Resource Ownership

CTSMS uses `UniqueFd` to manage file descriptors.

`UniqueFd` provides:

- Automatic descriptor closing.
- Disabled copy operations.
- Move construction and move assignment.
- Explicit descriptor access and release operations.

### 8.1 Socket Ownership

| Resource | Owner | Description |
|---|---|---|
| Listening socket | TCPServer | The server owns the listening socket through `UniqueFd`. |
| Accepted client socket | ClientHandler | Each handler owns its accepted socket through `UniqueFd`. |
| Duplicated shutdown descriptor | TCPServer | The server owns a duplicated descriptor used to shut down an active client socket. |
| Outgoing client socket | TCPClient | The client owns its connection socket through `UniqueFd`. |

### 8.2 Duplicated Client Descriptors

When a client connects, `TCPServer` creates a duplicated file descriptor for shutdown management.

The original accepted descriptor is transferred to `ClientHandler`.

The duplicated descriptor is stored in the server's active-client registry.

Both descriptors refer to the same underlying socket, but they are separate file descriptor handles.

This allows `TCPServer` to call `shutdown()` on the client socket during server shutdown, including while the worker thread is waiting for incoming data.

The server owns and closes its duplicated descriptor. The handler owns and closes the original descriptor.

### 8.3 Ownership Rules

The architecture follows these rules:

1. Every owned file descriptor has one clear RAII owner.
2. File descriptor owners cannot be copied.
3. Ownership transfer uses move operations.
4. A component must not close a descriptor owned by another component.
5. The server may use a duplicated descriptor for shutdown coordination, but it must manage that descriptor's lifetime separately.

---

## 9. Heartbeat and Idle Timeout

### 9.1 PING/PONG

CTSMS supports a simple `PING` command.

Example:

```text
Client: PING
Server: OK|PONG
```

This is a normal request-response command.

The current implementation does not include:

- Automatic periodic client heartbeats.
- Server-pushed heartbeat messages.
- A missed-heartbeat counter.
- A separate heartbeat monitoring protocol.

### 9.2 Idle Timeout

The server uses a 45-second idle timeout for each client connection.

`ClientHandler` uses:

- `poll()` to wait for incoming socket events.
- `std::chrono::steady_clock` to measure elapsed time.

The idle timer is reset whenever the server receives data bytes from the client.

The timeout does not depend on whether the received bytes form a complete or valid protocol message.

When the idle timeout is reached, the handler exits its receive loop and performs normal connection cleanup.

The receive buffer is kept while waiting for more data. A partial message is not removed just because a `poll()` call reaches its timeout.

The idle timeout monitors incoming data activity. It does not provide a timeout for every possible blocking operation, such as a blocked response send.

---

## 10. Graceful Shutdown

The server provides a controlled shutdown process.

The shutdown process includes:

1. Set the server running state to false.
2. Stop accepting new client connections.
3. Close or release the listening socket through its RAII owner.
4. Join the accept thread.
5. Shut down active client sockets using the duplicated descriptors.
6. Allow worker threads to leave their receive loops.
7. Join worker threads.
8. Clear the active client registry.
9. Release remaining server resources.

`UniqueFd` helps ensure that owned file descriptors are closed when their owners are destroyed or reset.

The shutdown process is designed to prevent worker threads from accessing shared server components after those components are destroyed.

---

## 11. Error Handling and Logging

CTSMS handles errors from network operations and internal components.

Examples include:

- Socket creation failure.
- Socket option failure.
- Bind failure.
- Listen failure.
- Accept failure.
- Receive failure.
- Send failure.
- Invalid protocol messages.
- Invalid command parameters.
- Authentication failure.
- Duplicate username registration.
- Rate-limited authentication attempts.
- Client disconnection.
- Idle timeout.

The server uses terminal logging to display important events.

`TerminalUI` provides formatted messages and protects terminal output with a mutex.

System calls that may be interrupted are handled where required.

Network errors are handled without assuming that every send or receive operation completes all requested bytes.

The server also uses `MSG_NOSIGNAL` when sending data to avoid process termination from a broken pipe signal.

---

## 12. Functional Requirement Mapping

The following table describes the implementation status of the main functional requirements.

| Requirement | Description | Current Status |
|---|---|---|
| FR-001 | Start the TCP server | Implemented |
| FR-002 | Accept client connections | Implemented |
| FR-003 | Handle multiple clients | Implemented |
| FR-004 | Extract messages using newline framing | Implemented |
| FR-005 | Enforce maximum message size | Implemented |
| FR-006 | Register and authenticate users | Implemented |
| FR-007 | Authorize protected commands | Implemented |
| FR-008 | List online users | Partially implemented: `LIST_USERS` returns registered usernames, not online users |
| FR-009 | Create a two-party logical session | Not implemented |
| FR-010 | Accept a logical session | Not implemented |
| FR-011 | Reject a logical session | Not implemented |
| FR-012 | End a logical session | Not implemented |
| FR-013 | List logical sessions | Not implemented |
| FR-014 | Heartbeat mechanism | Partially implemented: simple PING/PONG only |
| FR-015 | Disconnect idle clients | Implemented: 45-second idle timeout |
| FR-016 | Clean up disconnected clients | Partially implemented: connection-scoped authentication session and socket cleanup are implemented; online-user and two-party session cleanup are not applicable yet |
| FR-017 | Graceful server shutdown | Implemented |
| FR-018 | Handle network and protocol errors | Implemented for the current command and network paths |

A status of "Implemented" means that the described behaviour exists in the current code. It does not mean that every possible production requirement has been satisfied.

---

## 13. Project Directory Structure

The following structure describes the main project files.

```text
Concurrent-TCP-Session-Management-Server/
|
|-- CMakeLists.txt
|
|-- include/
|   |-- authentication_rate_limiter.hpp
|   |-- client_handler.hpp
|   |-- password_hasher.hpp
|   |-- protocol.hpp
|   |-- session_manager.hpp
|   |-- tcp_client.hpp
|   |-- tcp_server.hpp
|   |-- terminal_ui.hpp
|   |-- unique_fd.hpp
|   |-- user_manager.hpp
|
|-- src/
|   |-- authentication_rate_limiter.cpp
|   |-- client_handler.cpp
|   |-- client_main.cpp
|   |-- main.cpp
|   |-- password_hasher.cpp
|   |-- protocol.cpp
|   |-- session_manager.cpp
|   |-- tcp_client.cpp
|   |-- tcp_server.cpp
|   |-- user_manager.cpp
|
|-- tests/
|   |-- authentication_rate_limiter_tests.cpp
|   |-- client_handler_tests.cpp
|   |-- password_hasher_tests.cpp
|   |-- protocol_tests.cpp
|   |-- session_manager_tests.cpp
|   |-- user_manager_tests.cpp
|
|-- docs/
|   |-- architecture.md
|   |-- interface-contract.md
|   |-- protocol.md
|   |-- test-plan.md
|
|-- build/
|
|-- README.md
```

The `include/` directory contains header files.

The `src/` directory contains implementation files and application entry points.

The `tests/` directory contains automated test files.

The `docs/` directory contains project documentation.

The `build/` directory contains generated build files and executable programs. It is not source code.

---

## 14. Future Improvements

The following improvements are outside the current implementation scope.

### 14.1 Persistent Storage

Store user accounts and session data in a database or another persistent storage system.

This would prevent all user data from being lost when the server restarts.

### 14.2 Two-Party Logical Sessions

Implement the planned session workflow, including:

- Session creation.
- Session invitations.
- Accept and reject operations.
- Session termination.
- Session listing.
- Participant authorization.

### 14.3 Secure Network Communication

Add TLS to protect credentials and protocol messages while they travel over the network.

### 14.4 Authentication and Rate-Limit Improvements

Improve authentication protection with:

- Persistent rate-limit state.
- Better handling of many unique client addresses.
- More complete denial-of-service protection.
- Additional operational monitoring.

The current rate limiter is an in-memory IPv4-based mechanism. It is not a complete denial-of-service protection system.

### 14.5 Scalability

Evaluate an event-driven network model such as `epoll()` if the server needs to support a much larger number of concurrent connections.

### 14.6 Production Deployment

Add deployment configuration, structured logging, monitoring, backup, and operational security controls.

### 14.7 Telecommunications Integration

Explore concepts related to SIP, IMS, and communication-session management.

These improvements would require additional design, implementation, and testing.

---

## 15. Conclusion

CTSMS uses a modular C++17 TCP client-server architecture.

The current implementation demonstrates:

- Linux TCP socket programming.
- Concurrent client handling.
- Newline-based protocol framing.
- RAII-based socket ownership.
- User registration and authentication.
- Argon2id password hashing.
- Connection-scoped authentication session management.
- Authentication rate limiting.
- Idle connection timeout.
- Thread synchronization.
- Controlled server shutdown.

The architecture separates network communication, protocol processing, account management, password hashing, and authentication session management.

The current implementation does not yet provide two-party logical communication sessions, persistent storage, or TLS.

This document describes the current implementation and identifies planned features separately to keep the architecture accurate.
