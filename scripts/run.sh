#!/usr/bin/env bash

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

cd "$ROOT_DIR"

# Build C simulation
cmake -S simulation -B build
cmake --build build

# Start Python server
python3 -u backend/server.py &
SERVER_PID=$!

# Stop server when the script exits
cleanup() {
    kill "$SERVER_PID" 2>/dev/null || true
    wait "$SERVER_PID" 2>/dev/null || true
}

trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

# Wait for the server to become available
python3 - <<'PY'
import socket
import time

for _ in range(50):
    try:
        with socket.create_connection(
            ("127.0.0.1", 5000), timeout=0.2
        ):
            break
    except OSError:
        time.sleep(0.1)
else:
    raise SystemExit("Server did not start.")
PY

# Check that our server is still running
kill -0 "$SERVER_PID"

# Run simulation
./build/Naredbe_motora