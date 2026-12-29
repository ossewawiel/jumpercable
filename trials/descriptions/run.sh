#!/usr/bin/env bash
# Builds and tests the trial with the compiler at hand. In a lane: scripts/lane.sh gcc-14 bash trials/descriptions/run.sh
set -euo pipefail
cd "$(dirname "$0")/../.."
generator=(-G Ninja -DCMAKE_BUILD_TYPE=Debug)
case "$(uname -s)" in MINGW* | MSYS*) generator=(-G "Visual Studio 18 2026" -A x64) ;; esac
mkdir -p build
cmake -S trials/descriptions -B build/descriptions "${generator[@]}" "$@" >build/descriptions.log || { cat build/descriptions.log; exit 1; }
cmake --build build/descriptions --config Debug --parallel 4
ctest --test-dir build/descriptions -C Debug --output-on-failure --parallel 4
