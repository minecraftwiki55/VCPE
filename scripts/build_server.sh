#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT_DIR="${REPO_ROOT}/dist"
SRC="${REPO_ROOT}/server/src/main.cpp"

mkdir -p "${OUT_DIR}"

echo "[1/2] Building Linux x86_64 voice server..."
g++ -std=c++17 -O2 -Wall -Wextra "${SRC}" -o "${OUT_DIR}/vcpe-server-linux-x86_64"

echo "[2/2] Building Windows x86_64 voice server..."
x86_64-w64-mingw32-g++ -std=c++17 -O2 -Wall -Wextra \
    -static -static-libgcc -static-libstdc++ \
    "${SRC}" -lws2_32 -o "${OUT_DIR}/vcpe-server-windows-x86_64.exe"

ls -lh "${OUT_DIR}/vcpe-server-linux-x86_64" "${OUT_DIR}/vcpe-server-windows-x86_64.exe"
