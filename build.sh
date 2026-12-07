#!/usr/bin/env bash
# build.sh — macOS / Linux build & test script for KODEX
set -euo pipefail

CXX="${CXX:-clang++}"
ARCH="$(uname -m)"
mkdir -p build

if [[ "$ARCH" == "arm64" || "$ARCH" == "aarch64" ]]; then
    SIMD_FLAGS="-mcpu=native"
else
    SIMD_FLAGS="-march=native"
fi

echo "Building kodexc ($ARCH, $CXX)..."
"$CXX" -O3 -std=c++20 src/kodexc.cpp -o build/kodexc

echo "Compiling examples/ultra_archive.kdx -> build/generated_codec.hpp..."
./build/kodexc examples/ultra_archive.kdx build/generated_codec.hpp

echo "Building kodex_tests..."
"$CXX" -O3 -std=c++20 $SIMD_FLAGS -Ibuild tests/test_kodex.cpp -o build/kodex_tests

echo "Running kodex_tests..."
./build/kodex_tests
