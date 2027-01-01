#!/usr/bin/env bash
# Builds and runs the unit tests on the host, with ASan and UBSan.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${EPA_BUILD_DIR:-$REPO_ROOT/build}/unit-tests"
SAN="-fsanitize=address,undefined -fno-sanitize-recover=all -Werror"

cmake -S "$REPO_ROOT" -B "$OUT" -DEPA_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_C_FLAGS="$SAN" >/dev/null
cmake --build "$OUT" -j "$(nproc)" -- --no-print-directory
ctest --test-dir "$OUT" --output-on-failure -j "$(nproc)"
