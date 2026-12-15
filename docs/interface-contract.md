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
- Prevent duplicated or incorrect resource ownership.
- Describe how components interact.
- Maintain consistent interfaces between modules.
- Support unit testing and future maintenance.

The actual C++ header declarations are the source of truth for public method signatures.

---

## 2. Component Overview

| Component | Responsibility |
| :--- | :--- |
| **TCPServer** | Creates and manages the listening socket, accepts connections, and controls worker threads. |
| **ClientHandler** | Handles one connected client, processes requests, and manages connection cleanup. |
| **TCPClient** | Provides client-side TCP communication for testing and demonstration. |
| **UniqueFd** | Provides RAII-based ownership of POSIX file descriptors. |
| **Protocol** | Handles message framing, request/response parsing, and serialization. |
| **UserManager** | Manages registered user accounts and authentication-related operations. |
| **PasswordHasher** | Generates and verifies Argon2id password hashes. |
| **SessionManager** | Manages authentication sessions associated with client connections. |
| **AuthenticationRateLimiter** | Limits repeated failed authentication attempts by client IPv4 address. |
| **TerminalUI** | Provides synchronized terminal output. |

### Component Relationships
- `TCPServer` owns the shared manager objects.
- `TCPServer` creates `ClientHandler` instances for accepted connections.
- `ClientHandler` uses `Protocol` to process incoming requests and generate responses.
- `ClientHandler` uses `UserManager` for account operations.
- `ClientHandler` uses `PasswordHasher` through the authentication workflow.
- `ClientHandler` uses `AuthenticationRateLimiter` to check and record failed login attempts.
- `ClientHandler` uses `SessionManager` to manage authentication sessions.
- `TCPClient` uses `Protocol` to send requests and process responses.
- `TerminalUI` provides thread-safe output for server messages.

---

## 3. Resource Ownership Rules

### 3.1 File Descriptor Ownership

The project uses RAII to manage POSIX file descriptors.

| Resource | Owner | Ownership Type |
| :--- | :--- | :--- |
| Listening socket | `TCPServer` | Exclusive |
| Accepted client socket | `ClientHandler` | Exclusive |
| Duplicated client shutdown descriptor | `TCPServer` | Exclusive |
| Outgoing client socket | `TCPClient` | Exclusive |
| User records | `UserManager` | Logical ownership |
| Authentication session records | `SessionManager` | Logical ownership |

#### Ownership Rules
1. Every owned file descriptor must be managed by `UniqueFd`.
2. Copying a `UniqueFd` is not allowed.
3. Ownership transfer must use move semantics.
4. `get()` provides non-owning access to the descriptor.
5. `release()` transfers ownership without closing the descriptor.
6. `reset()` replaces or releases the currently owned descriptor.
7. A component must not close a descriptor owned by another component.

#### Accepted Client Socket
- `TCPServer` accepts a client connection.
- The accepted descriptor is transferred to `ClientHandler`.
- `ClientHandler` owns the original accepted descriptor through `UniqueFd`.

#### Duplicated Shutdown Descriptor
`TCPServer` maintains duplicated client descriptors for shutdown coordination.
- `TCPServer` duplicates an accepted client descriptor using `dup()`.
- The duplicated descriptor is stored as an owned `UniqueFd`.
- `ClientHandler` continues to own the original accepted descriptor.
- Both descriptors refer to the same underlying socket.
- `TCPServer` uses its duplicate to call `shutdown()` when stopping the server.
- Each descriptor is closed by its own `UniqueFd` owner.

> The active client registry is therefore an owning registry of duplicated descriptors, not a non-owning collection of the original client descriptors.

### 3.2 Thread Ownership
- `TCPServer` controls the lifecycle of the accept thread and worker threads.
- Each `ClientHandler` is associated with one client connection.
- Worker threads remain joinable.
- Detached worker threads are not used.
- Shared manager data must be protected by mutexes.
- Blocking socket operations must not execute while holding manager mutexes.
- Shared manager objects must remain alive until worker threads have finished.

---

## 4. Module Interfaces

### 4.1 UniqueFd
- **Header:** `include/unique_fd.hpp`
- **Responsibility:** Provide exclusive ownership and automatic cleanup of a POSIX file descriptor.

**Ownership contract:**
- Takes ownership of a supplied descriptor.
- Closes the owned descriptor during destruction.
- Transfers ownership through move operations.
- Does not allow accidental copying.
- Supports safe descriptor replacement and release.

### 4.2 Protocol
- **Header:** `include/protocol.hpp`
- **Implementation:** `src/protocol.cpp`
- **Responsibility:** Handle application-level protocol processing independently of socket operations.

The `Protocol` module defines the request, response, and frame result data structures.

**Main data structures:**
- `Protocol::Request`
  - `command`
  - `raw_parameters`
  - `params`
- `Protocol::Response`
  - `ok`
  - `code`
  - `payload`
  - `description`
- `Protocol::FrameResult`
  - `frames`
  - `too_large`

**Main operations:**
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
- Command-specific parameter validation and business rules are handled by `ClientHandler`.
- A frame exceeding the size limit is treated as a connection-level protocol error.

### 4.3 TCPServer
- **Header:** `include/tcp_server.hpp`
- **Implementation:** `src/tcp_server.cpp`
- **Responsibility:** Manage the listening socket, accepted client connections, shared managers, and worker threads.

**Main public operations:**
```cpp
bool start();
void stop();
