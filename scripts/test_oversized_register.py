#!/usr/bin/env python3
"""Test protocol frame-size rejection with an oversized REGISTER request."""

import socket

HOST = "127.0.0.1"
PORT = 8080
USERNAME = "pw_too_long"
PASSWORD = "A" * 1010

request = f"REGISTER|{USERNAME}|{PASSWORD}\n".encode()

print(f"Request size: {len(request) - 1} bytes (excluding LF)")

with socket.create_connection((HOST, PORT), timeout=5) as sock:
    sock.settimeout(5)
    sock.sendall(request)
    try:
        print("Server:", sock.recv(2048).decode(errors="replace"))
    except socket.timeout:
        print("No response before timeout")

# python3 scripts/test_oversized_register.py
