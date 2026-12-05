#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd -- "$SCRIPT_DIR/.." && pwd)"
BUILD_DIR="${AMP_BUILD_DIR:-$PROJECT_DIR/build-macos}"

if [[ "$(uname -s)" != Darwin ]]; then
    echo "This script builds macOS AU and VST3 bundles and must run on a Mac." >&2
    exit 1
fi
if ! command -v cmake >/dev/null 2>&1; then
    echo "Install CMake 3.22 or newer, then run this script again." >&2
    exit 1
fi
if ! xcrun --find clang++ >/dev/null 2>&1; then
    echo "Install Xcode or its Command Line Tools before building." >&2
    exit 1
fi

cmake -S "$PROJECT_DIR" -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE=Release \
    '-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64' \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
    -DAMP_BUILD_TESTS=ON "$@"
cmake --build "$BUILD_DIR" --config Release --parallel "${AMP_BUILD_JOBS:-4}"
ctest --test-dir "$BUILD_DIR" -C Release --output-on-failure -LE installed-au

echo "Built Live and Studio AU/VST3 bundles in $BUILD_DIR."
echo "Install with: bash \"$SCRIPT_DIR/install-macos.sh\" \"$BUILD_DIR\""
