# CTSMS Authentication Test Plan

**Project:** Concurrent TCP Session Management Server (CTSMS)
**Version:** 1.0
**Language:** C++17
**Platform:** Linux (Ubuntu / WSL)
**Server Port:** 8080

---

## 1. Purpose

This document describes how to test the authentication system of CTSMS.

The main goals are:

- Test user registration.
- Test user login and logout.
- Test password verification.
- Test session creation and removal.
- Test access control for protected commands.
- Test client disconnection.
- Check that the server works correctly with multiple clients.

All tests are performed on the local machine.

## 2. Test Environment

### 2.1 Required Software

- Ubuntu or WSL Ubuntu
- GCC / G++
- CMake
- Ninja (if configured in the project)
- Git
- Visual Studio Code (optional)

### 2.2 Project Directory

Open the WSL terminal and go to the project directory:

```bash
cd ~/projects/"Concurrent TCP Sessions Management Server"
```

Check the current directory:

```bash
pwd
```

List project files:

```bash
ls
```

### 2.3 Build the Project

Create the build directory if it does not exist:

```bash
mkdir -p build
```

Configure the project:

```bash
cmake -S . -B build
```

Build all targets:

```bash
cmake --build build -j$(nproc)
```

If the build is successful, the executables will be available in the `build` directory.

**Expected result:** No compilation errors.

## 3. Automated Tests

### 3.1 Run All Tests

Run all registered tests:

```bash
ctest --test-dir build --output-on-failure
```

This command runs all tests registered in CMake.

**Expected result:**

- All tests pass.
- No test fails.
- The final result shows 100% tests passed.

### 3.2 Run One Test

To run only one test, use:

```bash
ctest --test-dir build -R ProtocolTests --output-on-failure
```

Other test names can be checked with:

```bash
ctest --test-dir build -N
```

Examples:

```bash
ctest --test-dir build -R PasswordHasherTests --output-on-failure
ctest --test-dir build -R SessionManagerTests --output-on-failure
ctest --test-dir build -R UserManagerTests --output-on-failure
ctest --test-dir build -R ClientHandlerTests --output-on-failure
```

**Note:** A test name must match a test registered in CMake. Check the available names with `ctest -N`.

## 4. Start the Server

Open Terminal 1.

Go to the project directory:

```bash
cd ~/projects/"Concurrent TCP Sessions Management Server"
```

Start the server:

```bash
./build/ctsms_server
```

**Expected result:**

- The server starts successfully.
- The server listens on port 8080.
- The terminal displays a server startup message.

Keep this terminal open while testing.

## 5. Start the Client

Open Terminal 2.

Go to the project directory:

```bash
cd ~/projects/"Concurrent TCP Sessions Management Server"
```

Start the client:

```bash
./build/ctsms_client
```

**Expected result:**

- The client connects to the server.
- The client displays a connection message.
- The client accepts user commands.

## 6. Manual Authentication Tests

### Test Case 01: Register a New User

**Objective:** Check whether a new user can register successfully.

**Steps:**

1. Start the client.
2. Enter:

```text
REGISTER
```

3. Enter a new username, for example:

```text
alice
```

4. Enter a password when requested.
5. Check the server response.

**Expected result:**

- Registration is successful.
- The password is not displayed in the terminal.
- The user is stored with a password hash.

### Test Case 02: Register an Existing Username

**Objective:** Prevent duplicate usernames.

**Steps:**

1. Register the username `alice`.
2. Try to register `alice` again.

**Expected result:**

- The second registration fails.
- The existing account is not overwritten.

### Test Case 03: Register an Invalid Username

**Objective:** Check username validation.

Try the following usernames:

```text
empty username
user name
user@name
```

**Expected result:**

- Invalid usernames are rejected.
- No invalid account is created.

**Note:** The exact validation rules depend on the current `UserManager` implementation.

### Test Case 04: Login with the Correct Password

**Objective:** Check successful authentication.

**Steps:**

1. Register a new user.
2. Enter:

```text
LOGIN
```

3. Enter the registered username.
4. Enter the correct password.

**Expected result:**

- Login is successful.
- A new session is created.
- The client can access protected commands.

### Test Case 05: Login with an Incorrect Password

**Objective:** Reject incorrect passwords.

**Steps:**

1. Enter:

```text
LOGIN
```

2. Enter an existing username.
3. Enter an incorrect password.

**Expected result:**

- Login fails.
- No authenticated session is created.
- Protected commands remain unavailable.

### Test Case 06: Login with a Non-existing Username

**Objective:** Reject unknown accounts.

**Steps:**

1. Enter:

```text
LOGIN
```

2. Enter a username that has not been registered.
3. Enter any password.

**Expected result:**

- Login fails.
- No session is created.

### Test Case 07: Access a Protected Command Without Login

**Objective:** Check access control.

**Steps:**

1. Start a new client connection.
2. Do not log in.
3. Enter a protected command, for example:

```text
LIST_USERS
```

**Expected result:**

- The server rejects the command.
- The client cannot access protected functions.

### Test Case 08: Access a Protected Command After Login

**Objective:** Check authenticated access.

**Steps:**

1. Log in with a valid account.
2. Enter a protected command.

**Expected result:**

- The authentication check passes.
- The server processes the command according to its implementation.

**Note:** A command may still return `NOT_IMPLEMENTED` if its business logic has not been developed. This is different from an authentication failure.

### Test Case 09: Logout

**Objective:** Check session removal.

**Steps:**

1. Log in with a valid account.
2. Enter:

```text
LOGOUT
```

3. Try a protected command again.

**Expected result:**

- Logout is successful.
- The session is removed.
- Protected commands are rejected after logout.

### Test Case 10: Disconnect Without Logout

**Objective:** Check session cleanup after disconnection.

**Steps:**

1. Log in with a valid account.
2. Close the client using:

```text
exit
```

3. Connect again.
4. Try to access a protected command without logging in.

**Expected result:**

- The old session is removed when the previous connection ends.
- The new connection is not authenticated.
- Protected commands are rejected.

### Test Case 11: Multiple Client Connections

**Objective:** Check whether multiple clients can connect to the server.

**Steps:**

1. Start the first client in Terminal 2.
2. Start another client in Terminal 3:

```bash
./build/ctsms_client
```

3. Register or log in using both clients.
4. Send `PING` from both clients.

**Expected result:**

- Both clients can connect.
- Both clients can communicate with the server.
- One client does not interrupt the other.

**Note:** The current server has a maximum client limit. Test within that limit.

### Test Case 12: Password Input Visibility

**Objective:** Check hidden password input.

**Steps:**

1. Start the client.
2. Enter:

```text
LOGIN
```

3. Enter a username.
4. Enter a password.

**Expected result:**

- Password characters are not displayed.
- Pressing Enter submits the password.
- The terminal displays characters normally after password input.

### Test Case 13: Invalid Authentication Command Format

**Objective:** Prevent users from entering passwords directly in command text.

**Steps:**

Try:

```text
LOGIN|alice|password123
```

Then try:

```text
REGISTER|bob|password123
```

**Expected result:**

- The client rejects these input formats.
- The client asks the user to enter `LOGIN` or `REGISTER` without parameters.
- Passwords should be entered through hidden password input.

## 7. Security Checks

| ID | Security Check | Expected Result |
|---|---|---|
| SEC-01 | Password storage | Passwords are stored as Argon2id hashes, not plaintext. |
| SEC-02 | Wrong password | Authentication fails. |
| SEC-03 | Duplicate username | Registration fails. |
| SEC-04 | Unauthenticated access | Protected commands are rejected. |
| SEC-05 | Logout | The active session is removed. |
| SEC-06 | Client disconnect | The connection session is cleaned up. |
| SEC-07 | Hidden password input | Password characters are not displayed. |
| SEC-08 | Multiple clients | Client sessions do not interfere with each other. |

**Important security note:**

Hidden password input only protects passwords from being displayed on the local terminal.

The current TCP connection does not provide encryption unless TLS is implemented. Passwords may still be visible to someone who can capture network traffic.

TLS and login rate limiting are planned security improvements.

## 8. Stop the Server

After testing, return to Terminal 1.

Press:

```text
Ctrl + C
```

If the server uses a `quit` command instead, follow the server's terminal instructions.

**Expected result:**

- The server stops.
- Worker threads are joined.
- Client connections are closed.
- The server releases its listening socket.

## 9. Troubleshooting

### 9.1 Port 8080 Is Already in Use

Check which process is using port 8080:

```bash
ss -ltnp | grep :8080
```

Stop the old server process if necessary.

Do not kill an unrelated process.

### 9.2 Build Errors

Clean and rebuild the project:

```bash
cmake --build build --clean-first -j$(nproc)
```

If CMake configuration files have changed, run:

```bash
cmake -S . -B build
cmake --build build -j$(nproc)
```

### 9.3 Client Cannot Connect

Check the following:

- Is the server running?
- Is the server listening on port 8080?
- Is the client using the correct IP address?
- Is another process using port 8080?

Check the listening port:

```bash
ss -ltnp | grep :8080
```

### 9.4 Check Git Changes

After testing, check modified files:

```bash
git status
```

Review the changes:

```bash
git diff
```

## 10. Test Result Record

Fill in this table after testing.

| Test ID | Test Name | Status | Notes |
|---|---|---|---|
| TC-01 | Register a new user | Not tested | |
| TC-02 | Register an existing username | Not tested | |
| TC-03 | Register an invalid username | Not tested | |
| TC-04 | Login with the correct password | Not tested | |
| TC-05 | Login with an incorrect password | Not tested | |
| TC-06 | Login with a non-existing username | Not tested | |
| TC-07 | Protected command without login | Not tested | |
| TC-08 | Protected command after login | Not tested | |
| TC-09 | Logout | Not tested | |
| TC-10 | Disconnect without logout | Not tested | |
| TC-11 | Multiple client connections | Not tested | |
| TC-12 | Hidden password input | Not tested | |
| TC-13 | Invalid authentication command format | Not tested | |

Possible test statuses:

- **PASS:** The actual result matches the expected result.
- **FAIL:** The actual result does not match the expected result.
- **NOT TESTED:** The test has not been performed.

## 11. Final Acceptance Criteria

The authentication system is ready for the next development stage when:

1. All automated tests pass.
2. New users can register successfully.
3. Duplicate usernames are rejected.
4. Correct passwords allow login.
5. Incorrect passwords are rejected.
6. Protected commands require authentication.
7. Logout removes the active session.
8. Client disconnection cleans up its session.
9. Multiple clients can connect without interfering with each other.
10. Passwords are not displayed during terminal input.

Any failed test must be investigated and fixed before the authentication system is considered complete.

---

**End of Document**
