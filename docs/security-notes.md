# CTSMS – Security Notes

## 1. Important Project Scope

**CTSMS is mainly a C++ networking project.** Its main goal is to help me learn and practice TCP/IP, socket programming, Linux, multithreading, and C++ OOP.

Security is a supporting part of this project. It includes some basic security controls and tests, but it is **not a complete security system or a security-focused product**.

This document describes what is implemented, what is missing, and what may be improved. It does not claim full security compliance or certification.

### Current Security Summary

| Area | Current Status |
|---|---|
| Password hashing | Implemented – Argon2id |
| Authentication | Implemented – basic username/password login |
| Authorization | Basic authentication checks only |
| RBAC | Not implemented |
| Rate limiting | Implemented – authentication attempts per IPv4 address |
| Session expiration | Implemented – 30-minute authentication session TTL |
| Input validation | Implemented – basic protocol and field validation |
| Idle timeout | Implemented – 45 seconds |
| TLS | Not implemented |
| Security audit logging | Not implemented |
| Zero Trust | Not implemented |
| Full DoS protection | Not implemented |

**Important limitations:**
- Network traffic is not encrypted. Passwords and other messages can be read by someone who can capture network traffic.
- There are no user roles or role-based permissions.
- The server does not have a complete security audit log.
- The project does not provide full protection against DoS attacks.
- Two-party logical session commands are reserved but not implemented.

---

## 2. Security Controls

### 2.1 Password Protection

- Passwords are hashed with Argon2id.
- The current settings use 64 MiB of memory, 3 iterations, and 1 parallel thread.
- Each password hash uses a random salt.
- Password verification uses the stored hash.
- Passwords are not written to application logs.

**Limit:** Passwords are not protected by TLS while they travel over the network.

### 2.2 Authentication and Authorization

The server supports:

- User registration.
- User login.
- User logout.
- Authentication checks before protected commands.

Some commands require an authenticated connection.

However, authentication only proves who the user is. It does not provide detailed permissions.

**RBAC is not implemented.** There are no roles such as Admin or User, and there is no role-to-permission mapping.

### 2.3 Rate Limiting

The authentication rate limiter tracks failed login attempts by IPv4 address.

Current default settings:

- 5 failed attempts.
- 5-minute failure window.
- 15-minute block period.

A successful login clears the failure history.

**Limit:** This is a basic protection. It is not a complete DoS solution. The rate limiter uses in-memory data and does not provide distributed protection.

### 2.4 Session Management

The server creates authentication sessions with:

- Random 256-bit session IDs.
- A default lifetime of 30 minutes.
- One active authentication session per user.
- Session cleanup when the client disconnects.

The session ID is managed by the server and is not supplied by the client.

**Limit:** Two-party application sessions are not implemented yet. Authentication sessions and application sessions are different features.

### 2.5 Input and Connection Handling

The server includes:

- Protocol field validation.
- Command and parameter count checks.
- A maximum message size of 1024 bytes, excluding the newline.
- Handling for fragmented and multiple TCP messages.
- A 45-second idle timeout.
- Basic socket error handling.
- RAII file descriptor management.

The idle timer resets when the server receives client data.

These controls help reduce invalid input and resource use, but they do not prevent every possible attack.

---

## 3. CIA Triad

| Principle | Status | Notes |
|---|---|---|
| Confidentiality | Partial | Argon2id protects stored password hashes. However, there is no TLS encryption for network traffic. |
| Integrity | Partial | The server checks protocol format and input fields. There is no separate message integrity protection such as a MAC. |
| Availability | Partial | Rate limiting, client limits, and idle timeout help control resource use. Full DoS protection is not available. |

**Overall:** The project has some basic CIA controls, but it does not fully protect all three areas.

---

## 4. AAA Security Model

| Part | Status | Notes |
|---|---|---|
| Authentication | Implemented | Users can register, log in, and log out. Passwords use Argon2id. |
| Authorization | Basic | Some commands require authentication. There are no detailed role-based permissions. |
| Accounting | Not implemented | There is no complete audit log for user actions. |

Authentication, authorization, and accounting are different controls. Having login does not mean that all three are implemented.

---

## 5. Security Principles

### 5.1 Least Privilege

**Status: Partially applied, not fully implemented.**

The server only allows authenticated clients to use some protected commands.

However, the project does not have detailed user permissions, role-based access, or a complete process privilege design.

### 5.2 Defense in Depth

**Status: Partially applied.**

The project uses several basic controls:

- Password hashing with Argon2id.
- Authentication checks.
- Authentication rate limiting.
- Input validation.
- Message size limits.
- Idle timeout.
- Socket and resource cleanup.

These controls protect different parts of the server. However, important layers such as TLS, security monitoring, and stronger access control are still missing.

### 5.3 Zero Trust

**Status: Not implemented.**

The project does not follow a complete Zero Trust architecture.

Requiring users to log in is not enough to claim Zero Trust. The server does not continuously verify every request with detailed identity, device, and resource policies.

### 5.4 RBAC

**Status: Not implemented.**

There are no user roles, role assignments, or permission rules based on roles.

The current project uses basic authentication checks only.

---

## 6. OWASP Top 10:2025 Assessment

This is a simple risk review based on the OWASP Top 10:2025.

The OWASP Top 10 is mainly for web application security. CTSMS is a TCP server, so some web-specific risks do not directly match this project.

The following score is my own rough estimate of security coverage. It is not an OWASP score, certification, or compliance result.

**Estimated coverage: 3/10 – Limited coverage.**

| OWASP Risk | Status | CTSMS Assessment |
|---|---|---|
| A01 – Broken Access Control | Partial | Authentication checks exist, but RBAC and detailed permissions are missing. |
| A02 – Security Misconfiguration | Not assessed | No complete security configuration review has been performed. |
| A03 – Software Supply Chain Failures | Not implemented | No documented dependency scanning, SBOM, or supply chain security process. |
| A04 – Cryptographic Failures | Partial | Argon2id is used for password hashing, but TLS is not available. |
| A05 – Injection | Partial | Protocol fields and commands are validated. This does not prove protection against all injection risks. |
| A06 – Insecure Design | Partial | Some security controls are included, but there is no complete threat model or security design review. |
| A07 – Authentication Failures | Partial | Password hashing, login checks, rate limiting, and session expiration exist. MFA is not implemented. |
| A08 – Software or Data Integrity Failures | Not implemented | No complete software or data integrity protection process is available. |
| A09 – Security Logging and Alerting Failures | Not implemented | Terminal messages exist, but there is no security audit system or alerting process. |
| A10 – Mishandling of Exceptional Conditions | Partial | The server handles several socket, protocol, and startup errors. More testing is still needed. |

**Note:** "Not implemented" means the project has no documented control for that risk. It does not automatically mean that a vulnerability has been found.

---

## 7. Security Testing

The project includes C++ unit tests and Python scripts for cases that are difficult to test manually.

Python test scripts:

- `scripts/test_oversized_register.py`
- `scripts/test_password_boundary.py`
- `scripts/test_rate_limit.py`

These scripts test selected input limits, password boundary cases, and authentication rate limiting.

Other tests cover protocol handling, client requests, password hashing, user management, session management, and rate limiting.

Passing these tests only shows that the tested cases work as expected. It does not prove that the server is secure against all attacks.

---

## 8. Known Limitations and Future Improvements

The following items are not implemented or are not complete:

1. Add TLS to protect network traffic.
2. Add RBAC if the project needs different user roles.
3. Add security audit logs and alerting.
4. Improve DoS protection and resource management.
5. Review dependency security and software supply chain risks.
6. Add a threat model and perform more security tests.
7. Review process permissions and deployment configuration.

These are possible future improvements, not current project features.

---

## 9. Final Assessment

CTSMS is a learning project focused on C++ networking and server programming.

It includes useful security basics, especially password hashing, authentication, rate limiting, input validation, and session expiration.

However, it does not implement a complete security architecture. RBAC, Zero Trust, TLS, security audit logging, and full DoS protection are missing.

The project helped me understand how basic security controls can be added to a concurrent TCP server, and also helped me identify the limits of those controls.

**The main goal is to understand the design, implementation, and limitations of these controls, not to claim that the project is fully secure.**

---

## References

- [OWASP Top 10:2025](https://owasp.org/Top10/2025/)
- [OWASP Developer Guide – Top Ten](https://devguide.owasp.org/en/02-foundations/05-top-ten/)
