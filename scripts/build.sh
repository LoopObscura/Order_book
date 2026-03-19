#!/usr/bin/env bash
# scripts/build.sh
# Builds the project in Release mode and optionally runs tests.
# Usage: ./scripts/build.sh [--debug] [--tests] [--clean]

set -euo pipefail

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${PROJECT_ROOT}/build"
BUILD_TYPE="Release"
BUILD_TESTS="OFF"
CLEAN=0

# ---- Parse arguments ----
for arg in "$@"; do
    case $arg in
        --debug)  BUILD_TYPE="Debug"  ;;
        --tests)  BUILD_TESTS="ON"    ;;
        --clean)  CLEAN=1             ;;
    esac
done

if [[ $CLEAN -eq 1 && -d "$BUILD_DIR" ]]; then
    echo "[build] Removing existing build directory..."
    rm -rf "$BUILD_DIR"
fi

mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

echo "[build] Configuring (${BUILD_TYPE}, tests=${BUILD_TESTS})..."
cmake \
    -DCMAKE_BUILD_TYPE="${BUILD_TYPE}" \
    -DBUILD_TESTS="${BUILD_TESTS}" \
    "${PROJECT_ROOT}"

echo "[build] Compiling..."
cmake --build . --parallel "$(nproc 2>/dev/null || sysctl -n hw.logicalcpu)"

echo ""
echo "[build] Done. Binaries:"
echo "  Simulation  -> ${BUILD_DIR}/orderbook_sim"
[[ "$BUILD_TESTS" == "ON" ]] && echo "  Tests       -> ${BUILD_DIR}/run_tests"

if [[ "$BUILD_TESTS" == "ON" ]]; then
    echo ""
    echo "[build] Running tests..."
    ctest --output-on-failure
fi
