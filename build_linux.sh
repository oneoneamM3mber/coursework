#!/bin/bash
set -e

echo "============================================"
echo " StegoLab - Build Script for Linux"
echo "============================================"
echo

# Check dependencies
echo "[CHECK] Checking dependencies..."

check_cmd() {
    if ! command -v "$1" &>/dev/null; then
        echo "[ERROR] '$1' not found."
        echo "        Install: $2"
        exit 1
    fi
}

check_cmd cmake   "sudo apt install cmake"
check_cmd make    "sudo apt install build-essential"
check_cmd g++     "sudo apt install build-essential"

# Check Qt
if pkg-config --exists Qt6Widgets 2>/dev/null; then
    echo "[INFO] Found Qt6"
elif pkg-config --exists Qt5Widgets 2>/dev/null; then
    echo "[INFO] Found Qt5"
else
    echo "[ERROR] Qt5 or Qt6 not found."
    echo "        Install: sudo apt install qtbase5-dev qt5-qmake"
    echo "        or:      sudo apt install qt6-base-dev"
    exit 1
fi

# Check SQLite
if ! pkg-config --exists sqlite3 2>/dev/null; then
    echo "[WARNING] sqlite3 not found via pkg-config. Will use bundled version."
fi

# Build
echo
echo "[1/2] Configuring..."
mkdir -p build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release

echo
echo "[2/2] Building..."
cmake --build . --parallel $(nproc)

cd ..

echo
echo "============================================"
echo " BUILD SUCCESSFUL!"
echo " Executable: ./build/StegoLab"
echo "============================================"
echo
echo "Run with: ./build/StegoLab"
