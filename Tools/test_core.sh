#!/usr/bin/env bash
# Builds and runs the engine-free tests. Needs CMake and any C++17 compiler; no Unreal.
set -euo pipefail
cd "$(dirname "$0")/.."
cmake -S Tests -B Tests/build -DCMAKE_BUILD_TYPE=RelWithDebInfo >/dev/null
cmake --build Tests/build -j
ctest --test-dir Tests/build --output-on-failure -j4
