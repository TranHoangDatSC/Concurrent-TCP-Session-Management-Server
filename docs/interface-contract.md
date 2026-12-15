# CTSMS — Interface Contract

**Version:** 1.1
**Language:** C++17
**Platform:** Linux / POSIX
**Project:** Concurrent TCP Session Management Server

---

## 1. Purpose

This document defines the responsibilities, interfaces, ownership rules, and interaction boundaries between CTSMS components.

The purpose is to:

- Define clear responsibilities for each module.
- Prevent incorrect resource ownership.
- Describe how components interact.
- Maintain consistent interfaces between modules.
- Support unit testing and future maintenance.

The actual C++ header declarations are the source of truth for public method signatures.

## 2. Component Overview

| Component | Responsibility |
|---|---|
| TCPServer | Creates and manages the listening socket, accepts connections, and controls worker threads. |
| ClientHandler | Handles one connected client, processes requests, and manages connection cleanup. |
| TCPClient | Provides client-side TCP communication for testing and demonstration. |
| UniqueFd | Provides RAII-based ownership of POSIX file descriptors. |
| Protocol | Handles message framing, request/response parsing, and serialization. |
| UserManager | Manages registered user accounts and authentication-related operations. |
| PasswordHasher | Generates and verifies Argon2id password hashes. |
| SessionManager | Manages authentication sessions associated with client connections. |
| AuthenticationRateLimiter | Limits repeated failed authentication attempts by client IPv4 address. |
| TerminalUI | Provides synchronized terminal output. |

### Component Relationships

- TCPServer owns the shared manager objects.
- TCPServer creates ClientHandler instances for accepted connections.
- ClientHandler uses Protocol to process incoming requests and generate responses.
- ClientHandler uses UserManager for account operations.
- PasswordHasher handles password hashing and verification.
- ClientHandler uses AuthenticationRateLimiter to check and record failed login attempts.
- ClientHandler uses SessionManager to manage authentication sessions.
- TCPClient uses Protocol to send requests and process responses.
- TerminalUI provides thread-safe terminal output.

## 3. Resource Ownership Rules

### 3.1 File Descriptor Ownership

The project uses RAII to manage POSIX file descriptors.

| Resource | Owner | Ownership Type |
|---|---|---|
| Listening socket | TCPServer | Exclusive |
| Accepted client socket | ClientHandler | Exclusive |
| Duplicated client shutdown descriptor | TCPServer | Exclusive |
| Outgoing client socket | TCPClient | Exclusive |
| User records | UserManager | Logical ownership |
| Authentication session records | SessionManager | Logical ownership |

#### Ownership Rules

1. Every owned file descriptor must be managed by `UniqueFd`.
2. Copying a `UniqueFd` is not allowed.
3. Ownership transfer must use move semantics.
4. `get()` provides non-owning access to the descriptor.
5. `release()` transfers ownership without closing the descriptor.
6. `reset()` replaces or releases the currently owned descriptor.
7. A component must not close a descriptor owned by another component.

#### Accepted Client Socket

- TCPServer accepts a client connection.
- The accepted descriptor is transferred to ClientHandler.
- ClientHandler owns the original accepted descriptor through `UniqueFd`.

#### Duplicated Shutdown Descriptor

TCPServer maintains duplicated client descriptors for shutdown coordination.

- TCPServer duplicates an accepted client descriptor using `dup()`.
- The duplicated descriptor is stored as an owned `UniqueFd`.
- ClientHandler continues to own the original accepted descriptor.
- Both descriptors refer to the same underlying socket.
- TCPServer uses its duplicate to call `shutdown()` when stopping the server.
- Each descriptor is closed by its own `UniqueFd` owner.

The active client registry is therefore an owning registry of duplicated descriptors, not a non-owning collection of the original client descriptors.

### 3.2 Thread Ownership

- TCPServer controls the lifecycle of the accept thread and worker threads.
- Each ClientHandler is associated with one client connection.
- Worker threads remain joinable.
- Detached worker threads are not used.
- Shared manager data must be protected by mutexes.
- Blocking socket operations must not execute while holding manager mutexes.
- Shared manager objects must remain alive until worker threads have finished.

## 4. Module Interfaces

### 4.1 UniqueFd

**Header:** `include/unique_fd.hpp`

**Responsibility:** Provide exclusive ownership and automatic cleanup of a POSIX file descriptor.

Public interface:

```cpp
class UniqueFd {
public:
    static constexpr int kInvalidFd = -1;

    UniqueFd() noexcept;
    explicit UniqueFd(int fd) noexcept;
    ~UniqueFd() noexcept;

    UniqueFd(const UniqueFd&) = delete;
    UniqueFd& operator=(const UniqueFd&) = delete;

    UniqueFd(UniqueFd&& other) noexcept;
    UniqueFd& operator=(UniqueFd&& other) noexcept;

    int get() const noexcept;
    bool valid() const noexcept;
    int release() noexcept;
    void reset(int new_fd = kInvalidFd) noexcept;
};
```

**Ownership contract:**

- Takes ownership of a supplied descriptor.
- Closes the owned descriptor during destruction.
- Transfers ownership through move operations.
- Does not allow accidental copying.
- Supports safe descriptor replacement and release.

### 4.2 Protocol

**Header:** `include/protocol.hpp`
**Implementation:** `src/protocol.cpp`

**Responsibility:** Handle application-level protocol processing independently of socket operations.

The Protocol module defines request, response, and frame result data structures.

Main data structures:

- `Protocol::Request`: contains the command, raw parameters, and parsed parameters.
- `Protocol::Response`: contains the response status, code, payload, and description.
- `Protocol::FrameResult`: contains extracted frames and an oversized-frame indicator.

Main operations:

- `extractFrames()` extracts complete LF-delimited messages from a buffer.
- `parseRequest()` parses a request line.
- `parseResponse()` parses a response line.
- `formatOK()` creates a success response.
- `formatError()` creates an error response.

**Contract:**

- TCP framing uses LF (`\n`) as the delimiter.
- Maximum message payload is 1024 bytes, excluding LF.
- Incomplete frames must remain buffered.
- Multiple complete frames may be extracted from one buffer.
- Request parsing handles protocol syntax.
- Command-specific parameter validation and business rules are handled by ClientHandler.
- A frame exceeding the size limit is treated as a connection-level protocol error.

### 4.3 TCPServer

**Header:** `include/tcp_server.hpp`
**Implementation:** `src/tcp_server.cpp`

**Responsibility:** Manage the listening socket, accepted client connections, shared managers, and worker threads.

Main public operations:

```cpp
bool start();
void stop();
```

**Responsibilities:**

- Create and configure the listening socket.
- Configure socket options.
- Bind and listen on the configured port.
- Accept incoming client connections.
- Enforce the maximum client limit.
- Create and manage ClientHandler instances.
- Maintain active client shutdown descriptors.
- Coordinate server shutdown.
- Join the accept thread and worker threads.

**Shared components owned by TCPServer:**

- UserManager
- SessionManager
- AuthenticationRateLimiter

These shared objects must remain alive while worker threads may access them.

**Ownership contract:**

- TCPServer exclusively owns the listening socket.
- Accepted sockets are transferred to ClientHandler.
- TCPServer owns duplicated client descriptors used for shutdown.
- TCPServer controls worker thread lifecycles.
- TCPServer must not directly close the original client descriptor owned by ClientHandler.

**Startup contract:**

- `start()` returns `true` when startup succeeds.
- `start()` returns `false` when startup fails.
- The caller must handle startup failure.
- The application must not enter its normal server control loop after failed startup.

### 4.4 ClientHandler

**Header:** `include/client_handler.hpp`
**Implementation:** `src/client_handler.cpp`

**Responsibility:** Manage one connected client and its request-response lifecycle.

Main public operations:

```cpp
explicit ClientHandler(UniqueFd client_fd);

void run();

int getClientFd() const noexcept;
```

**Responsibilities:**

- Own the accepted client socket.
- Receive incoming TCP data.
- Maintain an input buffer.
- Monitor incoming data using `poll()`.
- Enforce the 45-second idle timeout.
- Extract complete frames using Protocol.
- Validate frame sizes.
- Parse and validate requests.
- Process supported commands.
- Check authentication requirements.
- Perform user authentication.
- Apply authentication rate limiting.
- Manage the client's authentication session.
- Send responses.
- Detect client disconnection and socket errors.
- Clean up connection-related state.

**Important rules:**

- Each handler processes one client connection.
- No incomplete TCP frame may be passed to the request parser.
- Partial frames must remain buffered until more data arrives.
- Oversized frames terminate the affected client connection.
- The idle timer resets whenever incoming data bytes are received.
- The idle timeout does not require a complete or valid request.
- Connection cleanup must run when the client disconnects or the handler exits.
- The accepted socket remains owned by ClientHandler throughout its lifetime.

### 4.5 TCPClient

**Header:** `include/tcp_client.hpp`
**Implementation:** `src/tcp_client.cpp`

**Responsibility:** Provide client-side TCP communication for testing and demonstration.

**Responsibilities:**

- Create and own the outgoing socket.
- Establish a TCP connection.
- Send protocol requests.
- Handle partial socket writes.
- Receive and buffer server responses.
- Extract complete response frames.
- Parse responses using Protocol.
- Disconnect safely.
- Report local connection state.

**Communication contract:**

- Requests and responses use the same LF-delimited protocol.
- A TCP read does not necessarily contain one complete response.
- Response processing must account for TCP stream fragmentation.
- `sendRequest()` sends a request and reads its corresponding response.
- Callers must not perform a second receive operation for the same response.

**Connection-state note:**

The client's local connection-state check indicates whether its local file descriptor is valid. It does not independently guarantee that the remote server is still reachable.

### 4.6 UserManager

**Header:** `include/user_manager.hpp`
**Implementation:** `src/user_manager.cpp`

**Responsibility:** Manage registered user accounts.

**Responsibilities:**

- Validate usernames.
- Register new users.
- Store password hashes rather than plaintext passwords.
- Authenticate users by verifying submitted passwords.
- Check whether a user exists.
- Delete user records.
- Return all registered usernames in alphabetical order.

**Username validation rules:**

- Username length must be between 1 and 32 characters.
- Allowed characters are letters, digits, underscore (`_`), hyphen (`-`), and period (`.`).

**Authentication contract:**

- Password hashing and verification are performed through PasswordHasher.
- Password verification must not hold the UserManager mutex.
- Account data is protected by a mutex.
- Registration must prevent duplicate usernames.

**Storage limitations:**

- User records are stored in memory.
- User records are not persistent across server restarts.
- UserManager does not track online users.
- UserManager does not associate usernames with client file descriptors.
- The user list contains registered accounts, not currently connected clients.

### 4.7 PasswordHasher

**Header:** `include/password_hasher.hpp`
**Implementation:** `src/password_hasher.cpp`

**Responsibility:** Provide password hashing and verification.

**Responsibilities:**

- Generate random salts.
- Create Argon2id password hashes.
- Verify submitted passwords against stored hashes.
- Check whether stored hash parameters require an update.

**Current Argon2id configuration:**

| Parameter | Value |
|---|---:|
| Algorithm | Argon2id |
| Time cost | 3 |
| Memory cost | 65536 KiB (64 MiB) |
| Parallelism | 1 |
| Salt size | 16 bytes |
| Hash size | 32 bytes |

**Security contract:**

- Passwords must never be stored as plaintext.
- Random salt generation uses the Linux `getrandom()` system call.
- Password verification must use the Argon2 verification function.
- Empty passwords and passwords exceeding the supported maximum length are rejected.
- Plaintext passwords must never be written to application logs.

### 4.8 SessionManager

**Header:** `include/session_manager.hpp`
**Implementation:** `src/session_manager.cpp`

**Responsibility:** Manage authentication sessions associated with client connections.

This component manages authentication state. It does not currently implement two-party logical communication sessions.

**Responsibilities:**

- Create authentication sessions.
- Associate a session with a username.
- Generate random session identifiers.
- Track session creation and expiration times.
- Find existing sessions.
- Check whether a user has an active authentication session.
- Remove sessions.
- Clean up expired sessions.
- Prevent a user from having multiple active authentication sessions.

**Current session properties:**

| Property | Value |
|---|---|
| Session identifier | 32 random bytes represented as 64 hexadecimal characters |
| Default lifetime | 30 minutes |
| Expiration clock | `std::chrono::steady_clock` |
| Creation timestamp | `std::chrono::system_clock` |
| Active session limit | One per user |

**Security and ownership rules:**

- Session identifiers are generated by the server.
- Session identifiers are not supplied by clients.
- ClientHandler maintains its own session identifier.
- Session records and indexes are protected by a mutex.
- Disconnect cleanup removes the authentication session associated with the connection.

**Implementation boundary:**

The following commands are reserved but not implemented:

- `CREATE_SESSION`
- `ACCEPT_SESSION`
- `REJECT_SESSION`
- `END_SESSION`
- `LIST_SESSIONS`

These commands do not currently create or manage two-party communication sessions.

### 4.9 AuthenticationRateLimiter

**Header:** `include/authentication_rate_limiter.hpp`
**Implementation:** `src/authentication_rate_limiter.cpp`

**Responsibility:** Limit repeated failed authentication attempts.

**Responsibilities:**

- Track authentication failures by client IPv4 address.
- Check whether an address is currently blocked.
- Record failed authentication attempts.
- Clear failure history after successful authentication.
- Clean up expired rate-limit entries.

**Current default configuration:**

| Parameter | Value |
|---|---:|
| Maximum failed attempts | 5 |
| Failure window | 5 minutes |
| Block duration | 15 minutes |

**Rules:**

- Shared rate-limit data is protected by a mutex.
- Empty IP addresses are ignored.
- Invalid zero-valued configuration parameters are rejected.
- Successful authentication clears the corresponding failure history.

**Limitations:**

- Rate-limit state is stored in memory.
- State is reset when the server restarts.
- Tracking currently uses IPv4 addresses.
- This component is not a complete denial-of-service protection system.

### 4.10 TerminalUI

**Header:** `include/terminal_ui.hpp`

**Responsibility:** Provide readable and synchronized terminal output.

**Responsibilities:**

- Print success messages.
- Print error messages.
- Print warning messages.
- Print system messages.
- Print session-related messages.
- Prevent concurrent log output from becoming mixed.

**Rules:**

- Logging operations must use the shared console mutex.
- ANSI colors must be reset after formatting.
- Passwords must never appear in log messages.
- Terminal output must not interfere with socket protocol data.

---

## 5. Component Interaction

### 5.1 Server Startup

```text
main()
  |
  v
TCPServer::start()
  |
  v
Create listening socket
  |
  v
Configure socket options
  |
  v
bind()
  |
  v
listen()
  |
  v
Start accept thread
  |
  v
Return startup result
  |
  +---- Success: enter server control loop
  |
  +---- Failure: exit with error code
```

### 5.2 Client Connection

```text
TCPServer
  |
  | accept()
  v
Accepted socket
  |
  | transfer ownership
  v
ClientHandler
  |
  v
Worker thread
  |
  v
poll() / recv()
  |
  v
Input buffer
  |
  v
Protocol::extractFrames()
  |
  v
Protocol::parseRequest()
  |
  v
Request validation
  |
  v
Authentication / command processing
  |
  +---- UserManager
  |
  +---- PasswordHasher
  |
  +---- AuthenticationRateLimiter
  |
  +---- SessionManager
  |
  v
Protocol response formatting
  |
  v
send()
```

### 5.3 Authentication Flow

```text
Client
  |
  v
REGISTER or LOGIN
  |
  v
ClientHandler
  |
  v
Validate request
  |
  +---- REGISTER
  |       |
  |       v
  |   UserManager
  |       |
  |       v
  |   PasswordHasher
  |
  +---- LOGIN
          |
          v
   AuthenticationRateLimiter
          |
          v
      UserManager
          |
          v
     PasswordHasher
          |
          v
   SessionManager
          |
          v
   Authentication result
```

### 5.4 Graceful Shutdown

```text
TCPServer::stop()
  |
  v
Stop accepting new clients
  |
  v
Stop accept loop
  |
  v
Shutdown active client sockets
  |
  v
Join worker threads
  |
  v
Clear active client descriptors
  |
  v
Release listening socket
  |
  v
Server stopped
```

## 6. Concurrency and Synchronization

1. TCPServer controls the accept loop and worker thread collection.
2. Each worker handles one client independently.
3. UserManager protects registered user data using a mutex.
4. SessionManager protects authentication session data using a mutex.
5. AuthenticationRateLimiter protects rate-limit data using a mutex.
6. TerminalUI protects console output using a shared mutex.
7. Manager mutexes must not be held during blocking socket I/O.
8. Password verification should execute outside the UserManager mutex.
9. Shutdown must coordinate worker threads before destroying shared resources.
10. Shared manager objects must remain valid until all workers have finished.

## 7. Implementation Constraints

- Language standard: C++17.
- Operating system: Linux.
- Networking API: POSIX TCP sockets.
- Concurrency model: Thread-per-client.
- Maximum concurrent clients: 20.
- Maximum message payload: 1024 bytes, excluding LF.
- Idle timeout: 45 seconds.
- Connection activity: incoming client data bytes.
- Heartbeat command: PING/PONG request-response.
- Password hashing: Argon2id.
- Authentication rate limiting: IPv4-based.
- User storage: In-memory.
- Authentication session storage: In-memory.
- No persistent database storage.
- Two-party logical communication sessions are not implemented.
- No group sessions.
- No media streaming.
- No production-grade telecom protocol implementation.

## 8. Implementation Structure

The implementation is organized into the following modules:

| Module | Main files |
|---|---|
| Server entry point | `src/main.cpp` |
| TCP server | `include/tcp_server.hpp`, `src/tcp_server.cpp` |
| Client handler | `include/client_handler.hpp`, `src/client_handler.cpp` |
| TCP client | `include/tcp_client.hpp`, `src/tcp_client.cpp` |
| File descriptor ownership | `include/unique_fd.hpp` |
| Protocol | `include/protocol.hpp`, `src/protocol.cpp` |
| User management | `include/user_manager.hpp`, `src/user_manager.cpp` |
| Password hashing | `include/password_hasher.hpp`, `src/password_hasher.cpp` |
| Authentication sessions | `include/session_manager.hpp`, `src/session_manager.cpp` |
| Authentication rate limiting | `include/authentication_rate_limiter.hpp`, `src/authentication_rate_limiter.cpp` |
| Terminal output | `include/terminal_ui.hpp` and its implementation |
| Unit tests | `tests/` |

The test suite includes dedicated tests for:

- Protocol processing.
- ClientHandler behavior.
- UserManager operations.
- PasswordHasher behavior.
- SessionManager operations.
- AuthenticationRateLimiter behavior.

The exact source and test filenames are maintained by the project build configuration.

## 9. Contract Change Policy

- Public interfaces should remain consistent with their actual header declarations.
- Interface changes must be reflected in this document.
- Ownership changes must be reviewed carefully.
- New features must not be described as implemented before they are available in the code.
- Reserved commands must be clearly distinguished from implemented commands.
- Unit tests should be updated whenever observable behavior changes.
- Documentation must describe actual implementation behavior rather than planned functionality.

---

**End of Document**
