#!/usr/bin/env python3
"""Test password boundary: a 1,000-character password within the protocol limit."""

import socket

HOST = "127.0.0.1"
PORT = 8080
USERNAME = "pw_boundary"
PASSWORD = "A" * 1000

request = f"REGISTER|{USERNAME}|{PASSWORD}\n".encode()

print(f"Request size: {len(request) - 1} bytes (excluding LF)")

with socket.create_connection((HOST, PORT), timeout=5) as sock:
    sock.settimeout(10)
    sock.sendall(request)
    print("Server:", sock.recv(2048).decode(errors="replace"))

# python3 scripts/test_password_boundary.py
