# Concurrent TCP Session Management Server (CTSMS)

CTSMS is a C++17 networking project that implements a concurrent TCP server and a text-based terminal client on Linux.

The project focuses on TCP socket programming, multithreading, connection management, authentication, and basic security controls.

It was developed mainly to improve practical C++ networking skills. Security features are included as a supporting part of the project, not as a complete security product.

## Features

- Handles up to 20 concurrent TCP clients.
- Uses one worker thread for each connected client.
- Supports a newline-delimited text protocol.
- Handles fragmented and multiple messages over TCP.
- Supports user registration, login, and logout.
- Hashes passwords using Argon2id.
- Manages in-memory authentication sessions.
- Uses 256-bit random session identifiers.
- Sets a default authentication session lifetime of 30 minutes.
- Limits failed login attempts by client IPv4 address.
- Supports a 45-second idle connection timeout.
- Uses mutexes to protect shared user, session, and rate-limit data.
- Uses RAII for socket and file descriptor management.
- Includes C++ unit tests and Python integration test scripts.

## Technologies

- **Language:** C++17
- **Platform:** Linux / Ubuntu / WSL
- **Build system:** CMake
- **Build tool:** Ninja
- **Networking:** TCP sockets (IPv4)
- **Concurrency:** POSIX threads and C++ threads
- **Password hashing:** Argon2id
- **Testing:** C++ test executables, CTest, Python socket scripts

## Requirements

- Linux or WSL Ubuntu
- GCC or another C++17-compatible compiler
- CMake 3.16 or newer
- Ninja
- libargon2 development library
- POSIX threads

Install the required packages on Ubuntu:

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build libargon2-dev netcat-openbsd
```

## Build

Run these commands from the project root:

```bash
cmake -S . -B build
cmake --build build -j"$(nproc)"
```

## Run

Start the server:

```bash
./build/ctsms_server
```

The server listens on TCP port `8080`.

Start the client in another terminal:

```bash
./build/ctsms_client
```

The client connects to the local server and provides an interactive command interface.

Type `quit` in the server terminal to stop the server.

## Supported Commands

The current implemented commands include:

| Command | Description |
|---|---|
| `REGISTER` | Register a new user |
| `LOGIN` | Authenticate a user |
| `LOGOUT` | End the current authentication session |
| `LIST_USERS` | List registered usernames (authentication required) |
| `PING` | Check whether the connection is responsive |
| `QUIT` | Close the client connection |

The client asks for usernames and passwords when needed. Password input is hidden in the terminal.

### Reserved Commands

The protocol also defines the following commands:

- `CREATE_SESSION`
- `ACCEPT_SESSION`
- `REJECT_SESSION`
- `END_SESSION`
- `LIST_SESSIONS`

These commands are reserved for future logical session functionality. Their business logic is not implemented yet, so they currently return `NOT_IMPLEMENTED`.

## Protocol

CTSMS uses a simple text-based TCP protocol.

- Messages end with a newline (`\n`).
- Fields are separated by `|`.
- The maximum frame payload is 1024 bytes, excluding the newline.
- The server handles fragmented messages and multiple messages received together.

Example:

```text
PING
```

Response:

```text
OK|PONG
```

See [Protocol Documentation](docs/protocol.md) for details.

## Testing

Run all registered C++ tests:

```bash
ctest --test-dir build --output-on-failure
```

List registered test suites:

```bash
ctest --test-dir build -N
```

The project also includes Python scripts for integration and security-related testing:

- `scripts/test_oversized_register.py`
- `scripts/test_password_boundary.py`
- `scripts/test_rate_limit.py`

These scripts test selected cases that are useful to verify through real TCP connections.

See [Test Plan](docs/test-plan.md) for the manual and automated test procedures.

## Security

The project includes several basic security controls:

- Argon2id password hashing with random salts.
- Generic login failure responses.
- Authentication checks for protected commands.
- IPv4-based authentication rate limiting.
- Random authentication session identifiers.
- Session expiration and disconnect cleanup.
- Input and protocol validation.
- Maximum frame size and client connection limits.
- RAII-based resource management.

These controls provide useful security practice, but they do not make CTSMS production-ready.

## Limitations

The current implementation has the following limitations:

- User accounts and authentication sessions are stored in memory.
- Rate-limit state is not persistent.
- TLS is not implemented. TCP traffic is not encrypted.
- Role-Based Access Control (RBAC) is not implemented.
- Security audit logging and alerting are not implemented.
- Two-party logical session commands are not implemented.
- Full protection against denial-of-service attacks is not provided.

Do not use this project to transmit real credentials over an untrusted network.

## Documentation

- [Architecture](docs/architecture.md)
- [Protocol](docs/protocol.md)
- [Interface Contract](docs/interface-contract.md)
- [Security Notes](docs/security-notes.md)
- [Test Plan](docs/test-plan.md)

## Project Scope

CTSMS is a learning and portfolio project focused on C++ networking and concurrent server development.

Its main goal is to demonstrate an understanding of TCP communication, socket programming, multithreading, resource ownership, authentication, and basic security controls.

It is not a complete production server or a certified security solution.
