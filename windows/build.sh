#!/usr/bin/env bash
# Configures and builds with MSYS2's UCRT64 toolchain. Extra arguments go to cmake --build.
set -e
export PATH=/c/msys64/ucrt64/bin:$PATH
cd "$(dirname "$0")"
[ -f build/build.ninja ] || cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build "$@"
