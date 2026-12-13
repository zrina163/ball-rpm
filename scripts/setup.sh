#!/usr/bin/env bash

set -euo pipefail

sudo apt update

sudo apt install -y \
    build-essential \
    cmake \
    libcjson-dev \
    python3

echo "Simulation dependencies installed."