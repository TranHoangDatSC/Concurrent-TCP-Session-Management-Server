# This script isn't include RATE-05/06/08

#!/usr/bin/env python3
"""End-to-end tests for CTSMS authentication rate limiting."""

import argparse
import socket
import sys

HOST = "127.0.0.1"
PORT = 8080

USERNAME = "rate_limit_test"
PASSWORD = "RateLimitTest123!"
WRONG_PASSWORD = "WrongPassword123!"

TIMEOUT = 5


def send_request(request):
    """Send one protocol request using a new TCP connection."""
    with socket.create_connection((HOST, PORT), timeout=TIMEOUT) as sock:
        sock.settimeout(TIMEOUT)
        sock.sendall((request + "\n").encode())
        response = sock.recv(2048)

    return response.decode(errors="replace").strip()


def check(condition, message):
    """Print a test result and return the condition."""
    if condition:
        print(f"[PASS] {message}")
    else:
        print(f"[FAIL] {message}")
    return condition


def register_test_user():
    response = send_request(f"REGISTER|{USERNAME}|{PASSWORD}")
    print("Register response:", response)

    if not response.startswith("OK|"):
        print("[FAIL] Could not register the test account.")
        print("Make sure the server is fresh and the username is unused.")
        sys.exit(1)

    print("[PASS] Test account registered.")


def failed_login():
    return send_request(f"LOGIN|{USERNAME}|{WRONG_PASSWORD}")


def successful_login():
    return send_request(f"LOGIN|{USERNAME}|{PASSWORD}")


def test_threshold():
    """RATE-01 and RATE-02: four failures, fifth failure, then block."""
    register_test_user()
    passed = True

    print("\nFirst four failed attempts:")
    for attempt in range(1, 5):
        response = failed_login()
        print(f"Attempt {attempt}: {response}")
        passed &= check(
            "INVALID_CREDENTIALS" in response,
            f"Attempt {attempt} is rejected without blocking the IP."
        )

    print("\nFifth failed attempt:")
    response = failed_login()
    print("Attempt 5:", response)
    passed &= check(
        "INVALID_CREDENTIALS" in response,
        "The fifth failed attempt is rejected."
    )

    print("\nSixth attempt:")
    response = failed_login()
    print("Attempt 6:", response)
    passed &= check(
        "RATE_LIMITED" in response,
        "The next attempt is blocked by the rate limiter."
    )

    return passed


def test_shared_connections():
    """RATE-03: failures from different connections share one IP counter."""
    register_test_user()
    passed = True

    print("\nClient A: three failed login attempts:")
    for attempt in range(1, 4):
        response = failed_login()
        print(f"Client A, attempt {attempt}: {response}")
        passed &= check(
            "INVALID_CREDENTIALS" in response,
            f"Client A attempt {attempt} is rejected normally."
        )

    print("\nClient B: two failed login attempts:")
    for attempt in range(1, 3):
        response = failed_login()
        print(f"Client B, attempt {attempt}: {response}")
        passed &= check(
            "INVALID_CREDENTIALS" in response,
            f"Client B attempt {attempt} is rejected normally."
        )

    print("\nClient C: another connection:")
    response = failed_login()
    print("Client C:", response)
    passed &= check(
        "RATE_LIMITED" in response,
        "Client C is blocked because A and B share the same IP counter."
    )

    return passed


def test_success_clears_failures():
    """RATE-04: a successful login clears failures before the threshold."""
    register_test_user()
    passed = True

    print("\nFirst four failed attempts:")
    for attempt in range(1, 5):
        response = failed_login()
        print(f"Attempt {attempt}: {response}")
        passed &= check(
            "INVALID_CREDENTIALS" in response,
            f"Attempt {attempt} is rejected normally."
        )

    print("\nSuccessful login:")
    response = successful_login()
    print("Login response:", response)
    passed &= check(
        response.startswith("OK|"),
        "A valid login succeeds before the IP is blocked."
    )

    print("\nFour new failed attempts after successful login:")
    for attempt in range(1, 5):
        response = failed_login()
        print(f"New attempt {attempt}: {response}")
        passed &= check(
            "INVALID_CREDENTIALS" in response,
            f"New attempt {attempt} is not blocked."
        )

    print("\nFifth new failed attempt:")
    response = failed_login()
    print("New attempt 5:", response)
    passed &= check(
        "INVALID_CREDENTIALS" in response,
        "The fifth new failure is rejected normally."
    )

    print("\nSixth new attempt:")
    response = failed_login()
    print("New attempt 6:", response)
    passed &= check(
        "RATE_LIMITED" in response,
        "The IP is blocked after five new failures."
    )

    return passed


def test_malformed_attempts():
    """RATE-07: malformed LOGIN requests must not count as failed passwords."""
    register_test_user()
    passed = True

    malformed_requests = [
        "LOGIN|only_username",
        "LOGIN||",
        "LOGIN|username|password|extra",
    ]

    print("\nSend malformed LOGIN requests:")
    for request in malformed_requests:
        response = send_request(request)
        print(f"{request!r} -> {response}")
        passed &= check(
            "INVALID_CREDENTIALS" not in response
            and "RATE_LIMITED" not in response,
            "Malformed request is rejected without counting as a bad password."
        )

    print("\nSend four valid-format requests with wrong passwords:")
    for attempt in range(1, 5):
        response = failed_login()
        print(f"Failed login {attempt}: {response}")
        passed &= check(
            "INVALID_CREDENTIALS" in response,
            f"Failed login {attempt} is not blocked."
        )

    print("\nFifth valid-format failed login:")
    response = failed_login()
    print("Failed login 5:", response)
    passed &= check(
        "INVALID_CREDENTIALS" in response,
        "The fifth real credential failure is rejected normally."
    )

    print("\nSixth valid-format login attempt:")
    response = failed_login()
    print("Failed login 6:", response)
    passed &= check(
        "RATE_LIMITED" in response,
        "The IP is blocked after five real credential failures."
    )

    return passed


def main():
    parser = argparse.ArgumentParser(
        description="Run CTSMS rate-limit integration tests."
    )
    parser.add_argument(
        "scenario",
        choices=["threshold", "shared", "reset", "malformed"],
        help="Rate-limit scenario to run."
    )
    args = parser.parse_args()

    print(f"Target: {HOST}:{PORT}")
    print(f"Scenario: {args.scenario}")
    print("Make sure this is a fresh server process.\n")

    try:
        if args.scenario == "threshold":
            passed = test_threshold()
        elif args.scenario == "shared":
            passed = test_shared_connections()
        elif args.scenario == "reset":
            passed = test_success_clears_failures()
        else:
            passed = test_malformed_attempts()

    except (OSError, socket.timeout) as error:
        print(f"\n[ERROR] Could not complete the test: {error}")
        sys.exit(1)

    print("\n" + "=" * 50)
    if passed:
        print("[PASS] Rate-limit scenario completed successfully.")
        sys.exit(0)

    print("[FAIL] One or more checks failed.")
    sys.exit(1)


if __name__ == "__main__":
    main()

# chmod +x scripts/test_rate_limit.py
# python3 scripts/test_rate_limit.py threshold
