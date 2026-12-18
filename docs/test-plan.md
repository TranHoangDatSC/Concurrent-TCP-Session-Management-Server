# CTSMS End-to-End & Security Test Plan

**Project:** Concurrent TCP Session Management Server (CTSMS)\
**Version:** 2.0\
**Language:** C++17\
**Platform:** Linux (Ubuntu / WSL)\
**Default server port:** 8080\
**Test type:** Automated, manual integration, robustness, and security
checks

------------------------------------------------------------------------

## 1. Purpose and Scope

This document is the practical test procedure for validating CTSMS from
a clean build to real TCP client/server operation.

It covers:

-   Build and automated regression tests.
-   TCP connection and line-framed protocol behavior.
-   User registration and password authentication.
-   Session creation, logout, and disconnect cleanup.
-   Authentication rate limiting by client IP.
-   Multiple simultaneous clients.
-   Server capacity and shutdown behavior.
-   Input validation, malformed frames, and selected edge cases.

### 1.1 Current implementation boundaries

The following behavior is known from the current project implementation
and must be treated accurately during testing:

-   The server uses TCP over IPv4 and listens on port `8080` by default.
-   The server currently has a maximum of 20 simultaneous clients.
-   Protocol messages are newline-delimited. The maximum frame payload
    is 1024 bytes, excluding the newline delimiter.
-   `PING` and `QUIT` are public commands.
-   `REGISTER` and `LOGIN` are authentication commands.
-   A successful login creates a session associated with that client
    connection.
-   A connection can own only its own session. Disconnect cleanup
    removes that connection's session.
-   The default session lifetime is 30 minutes.
-   Authentication rate limiting is keyed by client IPv4 address. The
    default policy is 5 failed login attempts in a 5-minute window,
    followed by a 15-minute block.
-   Rate-limit state is in memory. Restarting the server resets it.
-   Commands such as `LIST_USERS`, `CREATE_SESSION`, `ACCEPT_SESSION`,
    `REJECT_SESSION`, `END_SESSION`, and `LIST_SESSIONS` may pass the
    authentication gate but currently return `NOT_IMPLEMENTED`. Do not
    treat `NOT_IMPLEMENTED` after successful authentication as an
    authentication failure.
-   TLS is not implemented. Do not send real passwords over an untrusted
    network. Perform manual protocol tests only on localhost or another
    isolated test network.

### 1.2 What this test plan does not claim

Passing this plan does not prove production-grade security, resistance
to every denial-of-service attack, memory safety under every possible
schedule, or TLS confidentiality. It provides repeatable evidence for
the current project scope.

------------------------------------------------------------------------

## 2. Test Environment

### 2.1 Required software

-   Ubuntu or WSL Ubuntu
-   GCC / G++
-   CMake
-   Ninja (if the build directory uses Ninja)
-   Git
-   Visual Studio Code (optional)
-   `netcat-openbsd` (`nc`) for raw TCP protocol tests (optional but
    recommended)

Install netcat if it is not available:

``` bash
sudo apt update
sudo apt install netcat-openbsd
```

### 2.2 Open the project

``` bash
cd ~/projects/"Concurrent TCP Sessions Management Server"
pwd
ls
```

Run project commands from the project root unless a test explicitly says
otherwise.

### 2.3 Build from the project root

Configure:

``` bash
cmake -S . -B build
```

Build all targets:

``` bash
cmake --build build -j"$(nproc)"
```

Expected result: CMake configuration and compilation complete without
errors.

### 2.4 Clean rebuild

Use this when checking whether the project builds from a clean state:

``` bash
cmake --build build --clean-first -j"$(nproc)"
```

If CMake configuration or target definitions changed, configure again
first:

``` bash
cmake -S . -B build
cmake --build build -j"$(nproc)"
```

Do not run `cmake -S . -B build` while the current directory is already
`build`. Return to the project root first.

------------------------------------------------------------------------

## 3. Automated Regression Tests

### 3.1 Run every registered test

From the project root:

``` bash
ctest --test-dir build --output-on-failure
```

Expected result:

``` text
100% tests passed, 0 tests failed
```

The current project is expected to register these six suites:

1.  `ProtocolTests`
2.  `ClientHandlerTests`
3.  `PasswordHasherTests`
4.  `SessionManagerTests`
5.  `UserManagerTests`
6.  `AuthenticationRateLimiterTests`

Check the actual registered names:

``` bash
ctest --test-dir build -N
```

### 3.2 Run one test suite

``` bash
ctest --test-dir build -R ProtocolTests --output-on-failure
ctest --test-dir build -R ClientHandlerTests --output-on-failure
ctest --test-dir build -R PasswordHasherTests --output-on-failure
ctest --test-dir build -R SessionManagerTests --output-on-failure
ctest --test-dir build -R UserManagerTests --output-on-failure
ctest --test-dir build -R AuthenticationRateLimiterTests --output-on-failure
```

### 3.3 Run test executables directly

``` bash
./build/protocol_tests
./build/client_handler_tests
./build/password_hasher_tests
./build/session_manager_tests
./build/user_manager_tests
./build/authentication_rate_limiter_tests
```

Run these from the project root. If an executable name differs, check:

``` bash
ls build
```

### 3.4 Automated test acceptance

-   [ ] All targets compile.
-   [ ] All six registered test suites pass.
-   [ ] No test hangs.
-   [ ] No test reports an unexpected failure.
-   [ ] Test output is saved in the result record at the end of this
    document.

------------------------------------------------------------------------

## 4. Start and Stop the Real Server

### 4.1 Start the server

Open Terminal 1:

``` bash
cd ~/projects/"Concurrent TCP Sessions Management Server"
./build/ctsms_server
```

Expected:

-   The process starts without an error.
-   The server reports that it is listening on port `8080`.
-   The terminal remains active while clients connect.

### 4.2 Verify the listening socket

Open Terminal 2:

``` bash
ss -ltnp | grep ':8080'
```

Expected: a listening TCP socket on port `8080`.

If nothing appears, check the server terminal for startup errors.

### 4.3 Start the normal client

Open Terminal 2 or Terminal 3:

``` bash
cd ~/projects/"Concurrent TCP Sessions Management Server"
./build/ctsms_client
```

Expected: the client connects and accepts interactive commands.

### 4.4 Stop the server

Use the server's documented quit command if available. Otherwise press
`Ctrl+C` in the server terminal.

Expected:

-   The server stops accepting new clients.
-   Active client sockets are shut down.
-   Worker threads are joined.
-   The listening socket is released.
-   The process exits without hanging.

After shutdown, verify that port `8080` is no longer listening:

``` bash
ss -ltnp | grep ':8080'
```

No output is expected. If another unrelated process uses the port,
identify it before taking action.

------------------------------------------------------------------------

## 5. Manual Test Rules

1.  Use test-only usernames and passwords.
2.  Run tests against `127.0.0.1`; do not expose the test server to an
    untrusted network.
3.  Use a fresh server process when a test requires a clean in-memory
    rate limiter or session registry.
4.  Do not assume user accounts persist after server restart. Verify the
    actual current storage behavior before writing a persistence claim.
5.  Record the actual response, not only whether the client printed a
    success message.
6.  If a command returns `NOT_IMPLEMENTED` after authentication, record
    that separately from authentication status.
7.  Do not use the same account in two tests if one test leaves it
    logged in.
8.  For rate-limit tests, remember that all local clients normally
    appear to the server as the same IP address (`127.0.0.1`).

### 5.1 Raw TCP testing with netcat

The normal client may provide hidden password input and command prompts.
For protocol edge cases, a raw TCP connection is useful.

Open a terminal:

``` bash
nc 127.0.0.1 8080
```

Type one protocol frame per line, for example:

``` text
PING
```

Expected response:

``` text
OK|PONG
```

To close the raw client, press `Ctrl+C` or send `QUIT` if appropriate.

**Warning:** Raw `LOGIN|username|password` testing sends the password as
ordinary TCP text. Use only disposable credentials on localhost.

------------------------------------------------------------------------

## 6. Authentication End-to-End Tests

### TC-AUTH-01 --- Register a new user

**Purpose:** Verify that a new account can be registered.

**Steps:**

1.  Start the server.
2.  Start a client.
3.  Enter `REGISTER`.
4.  Enter a new username, for example `e2e_alice`.
5.  Enter a strong test password when prompted.

**Expected:**

-   Registration succeeds.
-   The response indicates successful registration.
-   The password is not echoed by the interactive client.
-   Registration does not return a plaintext password or password hash.

**Record:** actual response and result.

### TC-AUTH-02 --- Register the same username twice

**Purpose:** Prevent duplicate accounts.

**Steps:**

1.  Register `e2e_duplicate`.
2.  Attempt to register `e2e_duplicate` again with another password.

**Expected:**

-   First registration succeeds.
-   Second registration fails.
-   The existing account is not silently overwritten.
-   The original password remains valid.

### TC-AUTH-03 --- Username validation boundaries

**Purpose:** Check username validation.

Try these values using the interactive client:

  -----------------------------------------------------------------------
  Input                               Expected
  ----------------------------------- -----------------------------------
  Empty username                      Reject

  `a`                                 Accept if not already registered

  32-character valid username         Accept if not already registered

  33-character username               Reject

  `user name`                         Reject

  `user@name`                         Reject

  `user/name`                         Reject

  `user.name`                         Accept

  `user_name`                         Accept

  `user-name`                         Accept

  Non-ASCII username                  Reject under the current
                                      ASCII-oriented validation
  -----------------------------------------------------------------------

Do not reuse a username that already exists when testing the valid
boundary cases.

### TC-AUTH-04 --- Password validation

**Purpose:** Check password input validation.

Try:

-   Empty password.
-   A normal strong test password.
-   A password near the implementation's maximum accepted length.
-   A password longer than the Argon2 library's accepted maximum.

**Expected:**

-   Empty and over-limit passwords are rejected safely.
-   The server remains responsive after invalid input.
-   No crash or hang occurs.

Do not assume an undocumented minimum password complexity policy. Record
only behavior actually enforced by the current implementation.

### TC-AUTH-05 --- Login with the correct password

**Steps:**

1.  Register `e2e_login_ok`.
2.  Log in using the correct password.

**Expected:**

-   Login succeeds.
-   A session is created for this connection.
-   The response does not expose the session token.
-   A protected command passes the authentication gate. It may return
    `NOT_IMPLEMENTED` if its business logic is unfinished.

### TC-AUTH-06 --- Login with an incorrect password

**Steps:**

1.  Register `e2e_wrong_password`.
2.  Attempt login using the wrong password.

**Expected:**

-   Login fails with a generic credential error.
-   No authenticated session is created.
-   The response does not reveal whether the username or password was
    wrong.
-   A protected command remains blocked.

### TC-AUTH-07 --- Login with a non-existing username

**Steps:**

1.  Use a username that has never been registered.
2.  Attempt login with a test password.

**Expected:**

-   Login fails.
-   The error is generic and does not reveal account existence.
-   No session is created.

### TC-AUTH-08 --- Login twice on the same connection

**Steps:**

1.  Register and log in as `e2e_double_login`.
2.  Without logging out, attempt another `LOGIN` on the same connection.

**Expected:**

-   The second login is rejected or handled according to the current
    already-authenticated guard.
-   The first session is not silently replaced.
-   The connection remains usable.

### TC-AUTH-09 --- Logout

**Steps:**

1.  Log in successfully.
2.  Send `LOGOUT`.
3.  Send a protected command again.

**Expected:**

-   Logout succeeds.
-   The session is removed.
-   The protected command is rejected after logout.
-   Public `PING` still works.

### TC-AUTH-10 --- Disconnect without logout

**Steps:**

1.  Log in successfully.
2.  Close the client connection without sending `LOGOUT`.
3.  Reconnect using a new client.
4.  Try a protected command without logging in.

**Expected:**

-   The old connection is no longer authenticated.
-   The new connection is unauthenticated.
-   The previous connection's session is cleaned up.
-   The server remains responsive.

### TC-AUTH-11 --- Protected command before and after login

Use `LIST_USERS` as the example command.

**Steps:**

1.  Connect without logging in.
2.  Send `LIST_USERS`.
3.  Log in successfully.
4.  Send `LIST_USERS` again.

**Expected:**

-   Before login: authentication-required error.
-   After login: the request passes the authentication gate.
    `NOT_IMPLEMENTED` is acceptable while the business function is not
    implemented.
-   Do not mark `NOT_IMPLEMENTED` as an authentication failure.

### TC-AUTH-12 --- Public commands without login

**Steps:**

1.  Connect without logging in.
2.  Send `PING`.
3.  Send `QUIT` in a separate connection.

**Expected:**

-   `PING` returns `OK|PONG`.
-   `QUIT` returns `OK|BYE` and closes that client connection.
-   Public commands do not require authentication.

### TC-AUTH-13 --- Password is not echoed by the interactive client

**Steps:**

1.  Start the normal client.
2.  Choose `REGISTER` or `LOGIN`.
3.  Enter a disposable password.

**Expected:**

-   Password characters are not displayed while typing.
-   Normal terminal echo is restored after password input.
-   The password is not included in client-side status messages.

This tests local terminal display only. It does not provide network
encryption.

### TC-AUTH-14 --- Inline credential format

Try entering credentials as part of the command in the normal
interactive client:

``` text
LOGIN|e2e_alice|DisposablePassword123!
REGISTER|e2e_bob|DisposablePassword123!
```

**Expected:**

-   The interactive client rejects the format or handles it according to
    its input parser.
-   It should not accidentally print the password in an error message.
-   Use the intended hidden-password prompt for normal manual
    authentication tests.

------------------------------------------------------------------------

## 7. Authentication Rate-Limit Tests

### Rate-limit policy under test

Current default policy:

-   Key: client IPv4 address.
-   Maximum failed attempts: 5.
-   Failure window: 5 minutes.
-   Block duration: 15 minutes.
-   Successful authentication clears that IP's failure history, provided
    the IP is not already blocked.
-   State is held in memory and resets when the server process restarts.

Use a fresh server process before each independent rate-limit scenario.
All localhost clients normally share `127.0.0.1`, so attempts from
different local client processes contribute to the same IP counter.

### TC-RATE-01 --- First four failures are not yet blocked

**Steps:**

1.  Start a fresh server.
2.  Ensure a test account exists, for example `e2e_rate_user`.
3.  Submit four incorrect login attempts from `127.0.0.1`.

**Expected:**

-   Each attempt is rejected as invalid credentials.
-   The IP is not yet blocked.
-   The server remains responsive.

### TC-RATE-02 --- Fifth failure activates the block

**Steps:**

1.  Continue from TC-RATE-01.
2.  Submit the fifth incorrect login attempt.
3.  Submit one more login attempt.

**Expected:**

-   The fifth incorrect attempt is rejected.
-   The next attempt is rejected with `RATE_LIMITED`.
-   The rate-limit response does not reveal password or account details.

### TC-RATE-03 --- Block is shared across client connections

**Steps:**

1.  Start a fresh server.
2.  From Client A, make five failed login attempts.
3.  Open Client B from the same machine.
4.  Attempt login from Client B.

**Expected:**

-   Client B is also rate-limited because both connections originate
    from the same IPv4 address.
-   The limiter is shared by the server, not created separately for each
    connection.

This is a critical integration test. A pass in the isolated
`AuthenticationRateLimiterTests` suite does not replace this test.

### TC-RATE-04 --- Successful login clears failures before the threshold

**Steps:**

1.  Restart the server to reset limiter state.
2.  Make four failed login attempts from localhost.
3.  Log in successfully with a valid test account before the fifth
    failure.
4.  Make four more failed attempts.

**Expected:**

-   The valid login succeeds.
-   The previous failure history is cleared.
-   Four new failures do not trigger a block.
-   A fifth new failure should trigger the block.

If the valid login is made after the IP is already blocked, it should
not bypass the active block.

### TC-RATE-05 --- Block duration and expiry

**Purpose:** Verify that an active block eventually expires.

**Steps:**

1.  Trigger the IP block.
2.  Immediately retry and confirm `RATE_LIMITED`.
3.  Wait for the configured block duration (15 minutes) or use a
    dedicated deterministic unit test with an injected clock.
4.  Retry with a valid credential.

**Expected:**

-   Attempts during the active block are rejected.
-   After the block expires, the IP can attempt authentication again.
-   Do not change the production block duration just to make a manual
    test faster.

### TC-RATE-06 --- Different IP addresses are isolated

**Purpose:** Verify that one IP's failures do not automatically block a
different IP.

**Method:**

-   This requires a second host, network namespace, container, or
    another test setup that genuinely reaches the server from a
    different source IPv4 address.
-   Two clients on the same machine using `127.0.0.1` are not different
    IPs.

**Expected:**

-   The blocked source IP remains blocked.
-   A genuinely different source IP is not blocked by the first IP's
    failure history.

Mark this test `NOT TESTED` if the required network setup is
unavailable. Do not claim it passed using two localhost clients.

### TC-RATE-07 --- Rate limiter survives malformed attempts safely

**Steps:**

1.  Send malformed `LOGIN` frames with missing or extra parameters.
2.  Send valid-format login attempts with wrong credentials.
3.  Observe the responses and server process.

**Expected:**

-   Malformed requests are rejected safely.
-   The server does not crash.
-   Only attempts that reach the credential-verification failure path
    should count toward the current failed-login policy.
-   Record this behavior; malformed requests are not necessarily counted
    by the authentication limiter.

### TC-RATE-08 --- Restart resets in-memory limiter state

**Steps:**

1.  Trigger a block.
2.  Stop the server cleanly.
3.  Start the server again.
4.  Retry authentication from the same IP.

**Expected:**

-   The in-memory rate-limit state is reset after restart.
-   Record this as current behavior, not as persistent protection.

------------------------------------------------------------------------

## 8. Multi-client and Session Isolation Tests

Use separate terminal windows for separate clients.

### TC-MULTI-01 --- Two clients connect simultaneously

**Steps:**

1.  Start Client A.
2.  Start Client B.
3.  Send `PING` from both clients.

**Expected:**

-   Both clients connect.
-   Both receive `OK|PONG`.
-   One client's request does not interrupt the other.

### TC-MULTI-02 --- Two clients authenticate independently

**Steps:**

1.  Register two different users.
2.  Log in as User A on Client A.
3.  Log in as User B on Client B.
4.  Send a protected command from each.

**Expected:**

-   Each connection has its own authentication state.
-   One user's login does not authenticate the other connection.
-   Both clients remain usable.

### TC-MULTI-03 --- Same account on two connections

**Steps:**

1.  Log in as the same user on Client A.
2.  Attempt to log in as that same user on Client B.

**Expected:**

-   The second login is rejected while the first user's session is
    active.
-   The first connection remains authenticated.
-   The second connection does not take over the first session.

### TC-MULTI-04 --- Disconnect one client while another remains active

**Steps:**

1.  Connect Client A and Client B.
2.  Log in on both using different users.
3.  Close Client A without logging out.
4.  Send `PING` and a protected command from Client B.

**Expected:**

-   Client A's session is cleaned up.
-   Client B remains connected and authenticated.
-   The server remains running.

### TC-MULTI-05 --- Client sends QUIT

**Steps:**

1.  Connect two clients.
2.  Send `QUIT` from Client A.
3.  Send `PING` from Client B.

**Expected:**

-   Client A receives `OK|BYE` and disconnects.
-   Client B remains connected and can still communicate.

### TC-MULTI-06 --- Reconnect after disconnect

**Steps:**

1.  Log in on Client A.
2.  Disconnect Client A without logout.
3.  Reconnect as the same user from a new client.
4.  Attempt login.

**Expected:**

-   The previous connection's session has been cleaned up.
-   The new connection can log in successfully.

### TC-MULTI-07 --- Maximum client count

**Purpose:** Verify that the server enforces the configured `MAX_CLIENTS = 20`.

**Preparation:** Start the latest server build. Keep the server terminal visible to observe server logs.

**Step 1: Open 20 concurrent connections**

Open another terminal:

```bash
rm -f /tmp/ctsms_nc_pids

for i in $(seq 1 20); do
    (tail -f /dev/null | nc 127.0.0.1 8080) &
    echo $! >> /tmp/ctsms_nc_pids
done

sleep 2
```

**Step 2: Verify the active connections**

```bash
ss -tn state established '( sport = :8080 )' | tail -n +2 | wc -l
```

Expected output:

```text
20
```

**Step 3: Attempt the 21st connection**

Keep all 20 existing connections open. In the same terminal, run:

```bash
python3 - <<'PY'
import socket

try:
    with socket.create_connection(("127.0.0.1", 8080), timeout=3) as sock:
        sock.sendall(b"PING\n")
        sock.settimeout(3)
        response = sock.recv(1024)
        print("Server response:", repr(response))
except OSError as error:
    print("Connection rejected:", error)
PY
```

**Step 4: Verify the result**

Check the server terminal.

Expected:

- The server logs `Maximum client limit reached`.
- The 21st client does not receive `OK|PONG`.
- The 21st connection is closed or rejected by the application.
- The original 20 clients remain connected.
- The server remains responsive.

Check the established connection count again:

```bash
ss -tn state established '( sport = :8080 )' | tail -n +2 | wc -l
```

Expected output:

```text
20
```

**Cleanup the helper clients:**

```bash
if [ -f /tmp/ctsms_nc_pids ]; then
    xargs -r kill < /tmp/ctsms_nc_pids
    rm -f /tmp/ctsms_nc_pids
fi
```

If the test is interrupted, run the cleanup command before continuing. Do not kill unrelated processes.

------------------------------------------------------------------------

## 9. Protocol and Input Robustness Tests

Use `nc 127.0.0.1 8080` in a terminal. Send one line at a time unless
the test explicitly says otherwise.

### TC-PROTO-01 --- Basic PING

Input:

``` text
PING
```

Expected:

``` text
OK|PONG
```

### TC-PROTO-02 --- Unknown command

Input:

``` text
UNKNOWN_COMMAND
```

Expected:

-   An error response for an unknown command.
-   The connection remains usable unless the implementation explicitly
    closes it.

### TC-PROTO-03 --- Empty line

Input: press Enter without typing a command.

Expected:

-   The server handles the empty frame safely.
-   No crash, hang, or uncontrolled disconnect.
-   Record the exact response.

### TC-PROTO-04 --- Incorrect parameter count

Examples:

``` text
PING|extra
LOGIN|only_username
REGISTER|only_username
```

Expected:

-   Each malformed command is rejected.
-   The server remains responsive to a subsequent `PING`.

### TC-PROTO-05 --- Empty parameters

Examples:

``` text
LOGIN||
REGISTER||password
REGISTER|username|
```

Expected:

-   Invalid or empty required fields are rejected.
-   No account or session is created.
-   The server remains responsive.

### TC-PROTO-06 --- Delimiter injection

Examples:

``` text
REGISTER|name|part|password
LOGIN|name|part|password
```

Expected:

-   Extra `|` separators cause a parameter-count or field-validation
    error.
-   The server does not interpret the input as a valid two-field
    credential request.

### TC-PROTO-07 --- Control characters

Try a command containing a tab or another ASCII control character in a
field. For a newline-delimited protocol, do not assume an embedded
newline is part of the same frame; it normally ends a frame.

Expected:

-   Invalid fields are rejected safely.
-   No crash or memory error.

### TC-PROTO-08 --- Fragmented frame

Use the normal automated `ClientHandlerTests` for deterministic
fragmentation coverage. The existing suite already tests a fragmented
`PING`.

Expected:

-   A partial frame is not processed as a complete command.
-   Once the newline arrives, the complete frame is processed.

### TC-PROTO-09 --- Multiple frames in one write

Use the automated `ClientHandlerTests`, which already covers multiple
requests in one write.

Expected:

-   Each complete frame is processed separately.
-   Responses are returned in the correct order.

### TC-PROTO-10 --- Maximum-size frame boundary

The protocol limit is 1024 bytes excluding the newline delimiter.

Use a small Python socket client to send exact byte lengths. Run from
another terminal while the server is active:

``` bash
python3 - <<'PY'
import socket

def send_frame(length):
    data = b"X" * length + b"\n"
    with socket.create_connection(("127.0.0.1", 8080), timeout=3) as sock:
        sock.sendall(data)
        sock.settimeout(3)
        try:
            print(length, "bytes:", sock.recv(2048))
        except socket.timeout:
            print(length, "bytes: no response before timeout")

send_frame(1023)
send_frame(1024)
send_frame(1025)
PY
```

**Expected:**

-   A frame within the limit is handled or rejected as an unknown
    command, but not as oversized.
-   A frame exceeding the limit is rejected according to the
    oversized-frame handling.
-   The server does not crash.
-   Record the exact response and whether the connection is closed.

Note: these test payloads contain `X` bytes and are not valid commands.
The purpose is to test frame-size handling, not command parsing.

### TC-PROTO-11 --- Large input followed by a valid command

**Purpose:** Check recovery after an oversized frame.

Use a dedicated socket test or the existing oversized-frame unit test if
available.

Expected:

-   The oversized frame is rejected.
-   The server follows its documented close-or-continue behavior.
-   If the connection remains open, a subsequent valid `PING` must work.
-   If the connection is closed, a new connection must still be able to
    send `PING`.

### TC-PROTO-12 --- Client disconnect during response

**Purpose:** Check that a client closing the socket does not crash the
server.

Steps:

1.  Open a raw TCP connection.
2.  Send a command.
3.  Immediately close the client.
4.  Observe the server and connect a new client.

Expected:

-   No server crash.
-   The old client is cleaned up.
-   A new client can connect.

------------------------------------------------------------------------

## 10. Server Lifecycle and Resource Tests

### TC-SERVER-01 --- Port already occupied

1.  Start one CTSMS server.
2.  Attempt to start a second CTSMS server on the same port.

Expected:

-   The second server reports a bind/listen startup error.
-   The first server remains running.
-   No unrelated process is terminated.

### TC-SERVER-02 --- Shutdown with idle clients

1.  Connect two or more clients.
2.  Leave them idle.
3.  Stop the server.

Expected:

-   Server shutdown completes.
-   Worker threads are joined.
-   Clients are disconnected.
-   The server process does not hang indefinitely.

### TC-SERVER-03 --- Shutdown during client activity

1.  Connect a client.
2.  Send repeated `PING` commands.
3.  Stop the server while the client is active.

Expected:

-   Shutdown completes.
-   No deadlock or permanent hang.
-   No use-after-close symptom or crash.
-   A later server restart can bind to port `8080`.

### TC-SERVER-04 --- Restart after shutdown

1.  Stop the server.
2.  Verify the port is released.
3.  Start the server again.

Expected:

-   The server starts successfully.
-   A client can connect and send `PING`.

### TC-SERVER-05 — Repeated connect/disconnect

**Step 1: Start the server**

Open Terminal 1:

```bash
./build/ctsms_server
```

Keep the server running.

**Step 2: Run 30 connection cycles**

Open Terminal 2:

```bash
python3 - <<'PY'
import socket

HOST = "127.0.0.1"
PORT = 8080
CYCLES = 30

success = 0

for i in range(1, CYCLES + 1):
    try:
        with socket.create_connection((HOST, PORT), timeout=3) as sock:
            sock.settimeout(3)
            sock.sendall(b"PING\n")

            response = sock.recv(1024).decode().strip()

            if response.startswith("OK|PONG"):
                success += 1
                print(f"[PASS] Cycle {i}: {response}")
            else:
                print(f"[FAIL] Cycle {i}: Unexpected response: {response}")

    except (OSError, socket.timeout) as error:
        print(f"[FAIL] Cycle {i}: {error}")

print(f"\nSuccessful cycles: {success}/{CYCLES}")

if success == CYCLES:
    print("[PASS] All connection cycles completed.")
else:
    print("[FAIL] Some connection cycles failed.")
PY
```

**Step 3: Check the server process**

In Terminal 2:

```bash
pgrep -af ctsms_server
```

Expected: The server process is still running.

**Step 4: Check the listening port**

```bash
ss -ltnp | grep ':8080'
```

Expected: The server is still listening on port 8080.

**Step 5: Observe server logs**

Return to Terminal 1.

Check that the server continues running and handles repeated connections without crashing.

**Expected result:**

- All 30 connection cycles succeed.
- The server remains running.
- Port 8080 remains in LISTEN state.
- No obvious descriptor exhaustion or crash occurs.

**Result: PASS / FAIL**

Note: This is a basic smoke test. It does not prove that the server has no resource leaks.

------------------------------------------------------------------------

## 11. Security Review Checklist

This section reviews the security features implemented in CTSMS. It also records the current security limitations.

**Status definitions:**

- `PASS`: The feature has been tested successfully.
- `IMPLEMENTED – NOT VERIFIED`: The feature exists in the code, but a dedicated test has not been confirmed.
- `NOT IMPLEMENTED`: The feature is not available.
- `NEEDS VERIFICATION`: More code inspection or testing is required.

| ID | Security Check | Status | Evidence / Notes |
|---|---|---|---|
| SEC-01 | Password storage | PASS | PasswordHasher uses Argon2id to store password hashes instead of plaintext passwords. |
| SEC-02 | Password verification | PASS | PasswordHasher tests cover correct and incorrect password verification. |
| SEC-03 | Generic login error | PASS | Unknown usernames and incorrect passwords return the same `INVALID_CREDENTIALS` error without revealing account existence. |
| SEC-04 | Duplicate registration | PASS | Duplicate registration of `security_test` is rejected without overwriting the existing account, and the original password still logs in successfully. |
| SEC-05 | Unauthenticated access | PASS | Sending `LIST_USERS` before authentication is rejected with `AUTHENTICATION_REQUIRED`. |
| SEC-06 | Logout | PASS | `LOGOUT` clears the active session and blocks subsequent access to protected commands (`LIST_USERS`). |
| SEC-07 | Disconnect cleanup | PASS | Abrupt disconnect (`Ctrl+C` without `QUIT`) cleans up the session so the account can log in again on reconnect. |
| SEC-08 | Session isolation | NOT IMPLEMENTED | Each `ClientHandler` stores its own `session_id_` and the protocol does not accept arbitrary session IDs, but cross-session business commands are not implemented yet to verify full isolation. |
| SEC-09 | Rate limit | PASS | Five consecutive failed login attempts from the same IP trigger `RATE_LIMITED` on the next attempt (5-minute failure window, 15-minute block duration). |
| SEC-10 | Shared limiter | PASS | Verified on a clean server restart that failed attempts across two connections from the same IP (3 + 2) share limiter state and block a third connection with `RATE_LIMITED`. |
| SEC-11 | Password terminal input | PASS | `ctsms_client` hides password characters during input, submits on Enter, and restores terminal echo afterward. |
| SEC-12 | Network confidentiality | NOT IMPLEMENTED | TLS is not implemented. Credentials are transmitted without network encryption. |
| SEC-13 | Input validation | PASS | Unknown commands, invalid parameter counts, malformed inputs, and oversized frames (> 1024 bytes) are rejected safely without crashing the server. |
| SEC-14 | Socket writes | PASS | `sendAll()` uses `MSG_NOSIGNAL` and handles partial writes and `EINTR`. |
| SEC-15 | Thread shutdown | PASS | `TCPServer` joins the accept thread and worker threads during shutdown. |
| SEC-16 | Resource limits | PASS | `TCPServer` enforces `MAX_CLIENTS = 20`. TC-MULTI-07 passed. |

**Note:** `IMPLEMENTED` does not automatically mean that a security feature has been fully tested. A dedicated test

------------------------------------------------------------------------

## 12. Troubleshooting

### 12.1 Port 8080 is already in use

``` bash
ss -ltnp | grep ':8080'
```

Identify the process before stopping it. Do not kill an unrelated
process.

### 12.2 Client cannot connect

Check:

-   Is the server running?
-   Is it listening on port `8080`?
-   Is the client configured for `127.0.0.1:8080`?
-   Is another process using the port?

### 12.3 Reconfigure and rebuild

From the project root:

``` bash
cmake -S . -B build
cmake --build build -j"$(nproc)"
```

### 12.4 Clean rebuild

``` bash
cmake --build build --clean-first -j"$(nproc)"
```

### 12.5 Run all tests again

``` bash
ctest --test-dir build --output-on-failure
```

### 12.6 Inspect Git changes

``` bash
git status
git diff
```

------------------------------------------------------------------------

## 13. Test Result Record

Fill in the status only after running the test.

Allowed statuses:

-   `PASS` --- actual behavior matches the expected result.
-   `FAIL` --- actual behavior differs from the expected result.
-   `NOT TESTED` --- test has not been performed.
-   `BLOCKED` --- test cannot be performed because the required setup is
    unavailable.

| ID | Test Name | Status | Notes |
|---|---|---|---|
| AUTO-01 | Clean build | PASS | CMake configured and all targets built successfully under WSL Ubuntu with GCC 15.2.0. |
| AUTO-02 | All automated suites | PASS | CTest ran all six suites: 6/6 passed, 0 failed. |
| AUTH-01 | Register new user | PASS | Live server returned `OK\|REGISTERED\|e2e_audit`. |
| AUTH-02 | Duplicate username | PASS | Live duplicate registration returned `ERROR\|REGISTRATION_FAILED\|Unable to register this account`; the rerun did not overwrite the account. |
| AUTH-03 | Username boundaries | NOT TESTED | Automated suite behavior was reviewed, but the complete live boundary matrix was not executed. |
| AUTH-04 | Password boundaries | PASS | Live 1,000-character password boundary script registered a 1021-byte request successfully. The documented over-library-length edge was not exercised live. |
| AUTH-05 | Correct login | PASS | Live login returned `OK\|LOGIN_SUCCESS\|e2e_audit`. |
| AUTH-06 | Wrong password | PASS | Live and rate-limit scripts returned `ERROR\|INVALID_CREDENTIALS\|Invalid username or password`. |
| AUTH-07 | Unknown username | NOT TESTED | Generic login behavior was verified from source and incorrect-password runs, but no live nonexistent-username run was recorded. |
| AUTH-08 | Login twice on same connection | PASS | Live second login returned `ERROR\|ALREADY_AUTHENTICATED\|This connection already has an active session`. |
| AUTH-09 | Logout | PASS | Live logout returned `OK\|LOGOUT_SUCCESS`; subsequent `LIST_USERS` required authentication and `PING` still worked. |
| AUTH-10 | Disconnect without logout | NOT TESTED | No live abrupt-disconnect cleanup scenario was recorded. |
| AUTH-11 | Protected command before/after login | PASS | Live `LIST_USERS` returned authentication-required before login and `OK\|USER_LIST\|e2e_audit` after login. |
| AUTH-12 | Public commands | PASS | Live `PING` returned `OK\|PONG`; live `QUIT` returned `OK\|BYE`. |
| AUTH-13 | Hidden password input | NOT TESTED | Hidden terminal input was reviewed in `ctsms_client`, but not exercised interactively. |
| AUTH-14 | Inline credential format | NOT TESTED | The interactive parser clearly rejects inline register/login forms, but no interactive live run was recorded. |
| RATE-01 | Four failures below threshold | PASS | Live threshold scenario: all four initial failures returned `INVALID_CREDENTIALS`. |
| RATE-02 | Fifth failure and subsequent block | PASS | The live fifth failure returned `INVALID_CREDENTIALS`; attempt six returned `RATE_LIMITED`. |
| RATE-03 | Shared block across connections | PASS | Live scenario used separate socket connections and blocked the third connection after 3 + 2 failures. |
| RATE-04 | Successful login clears failures | PASS | Live reset scenario cleared four failures after a valid login, then enforced the block after five new failures. |
| RATE-05 | Block expiration | NOT TESTED | Production 15-minute block duration was not waited out; only deterministic unit coverage was reviewed. |
| RATE-06 | Different IP isolation | NOT TESTED | Required genuine second source IPv4 setup was unavailable. |
| RATE-07 | Malformed login behavior | PASS | Live malformed requests were rejected without failures being counted; five valid-format credential failures then triggered the block. |
| RATE-08 | Restart resets in-memory limiter | PASS | State was observed resetting across fresh server restarts, with an initially unblocked IP after restart. |
| MULTI-01 | Two simultaneous clients | PASS | Live maximum-client run held 20 sockets concurrently and 20/20 PING requests returned `OK\|PONG`. |
| MULTI-02 | Independent users/sessions | NOT TESTED | No two-user live session-isolation run was recorded. |
| MULTI-03 | Same account on two connections | NOT TESTED | Second-login guard passed on the same connection, but no two-connection same-account test was run. |
| MULTI-04 | Disconnect one client | NOT TESTED | No live two-client disconnect scenario was recorded. |
| MULTI-05 | QUIT one client | NOT TESTED | Live `QUIT` passed, but simultaneous two-client behavior was not recorded. |
| MULTI-06 | Reconnect after disconnect | NOT TESTED | No live login/reconnect cleanup scenario was recorded. |
| MULTI-07 | Maximum client count | PASS | Live test kept 20 PING sockets open; the 21st connection was reset and 20/20 original sockets remained responsive. |
| PROTO-01 | PING | PASS | Live response was `OK\|PONG`. |
| PROTO-02 | Unknown command | PASS | Live response was `ERROR\|INVALID_COMMAND\|Unsupported command` and the connection remained usable. |
| PROTO-03 | Empty line | PASS | Live empty frame returned `ERROR\|INVALID_REQUEST\|Malformed request` and the connection remained usable. |
| PROTO-04 | Wrong parameter count | PASS | Live `PING\|extra` returned `ERROR\|INVALID_PARAMETERS\|Incorrect number of parameters`. |
| PROTO-05 | Empty parameters | PASS | Live `LOGIN\|\|` returned `ERROR\|INVALID_CREDENTIAL_FORMAT\|Invalid credential format`. |
| PROTO-06 | Delimiter injection | PASS | Live extra delimiter forms were rejected as invalid parameter counts or credential format. |
| PROTO-07 | Control characters | NOT TESTED | No live tab/control-character matrix was executed. |
| PROTO-08 | Fragmented frame | PASS | `ClientHandlerTests` passed the split `PI` / `NG\n` case. |
| PROTO-09 | Multiple frames in one write | PASS | `ClientHandlerTests` passed two PING frames in one write. |
| PROTO-10 | Frame-size boundary | PASS | Live 1023- and 1024-byte payloads were parsed/rejected as unknown commands; 1025 bytes returned `ERR_FRAME_TOO_LARGE` and closed the connection. |
| PROTO-11 | Oversized frame recovery | PASS | The 1025-byte frame closed the affected connection; subsequent 30-cycle PING smoke test reached a responsive server. |
| PROTO-12 | Disconnect during response | NOT TESTED | No live send-and-abrupt-close scenario was recorded. |
| SERVER-01 | Port already occupied | PASS | A second server returned `bind(): Address already in use`; no unrelated process was stopped. |
| SERVER-02 | Shutdown with idle clients | NOT TESTED | No live idle-client shutdown scenario was recorded. |
| SERVER-03 | Shutdown during activity | NOT TESTED | No live active-client shutdown scenario was recorded. |
| SERVER-04 | Restart after shutdown | PASS | The server stopped cleanly through its `quit` command, port 8080 was released, and the server was restarted successfully. |
| SERVER-05 | Repeated connect/disconnect | PASS | Live smoke test completed 30/30 PING connection cycles. |

### 13.1 Final acceptance criteria

The current CTSMS scope can be considered complete when:

1.  Clean configuration and build succeed.
2.  All automated test suites pass.
3.  Core authentication manual tests pass.
4.  Rate limiting works across multiple connections from the same IP.
5.  Session cleanup and isolation tests pass.
6.  Multi-client tests pass within the configured limit.
7.  Protocol boundary and malformed-input tests do not crash or hang the
    server.
8.  Server shutdown and restart tests pass.
9.  Security limitations are documented accurately.
10. README and architecture/protocol/test documentation match the
    implementation.
11. Final source changes are reviewed, committed, and pushed to GitHub.

A test marked `BLOCKED` or `NOT TESTED` must not be reported as `PASS`.
Record any unavailable environment-dependent test honestly.

------------------------------------------------------------------------

**End of CTSMS Test Plan v2.0**
