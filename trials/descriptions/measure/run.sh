#!/usr/bin/env bash
# Linux only: scripts/lane.sh gcc-14 bash trials/descriptions/measure/run.sh
set -euo pipefail
cd "$(dirname "$0")/.."
cmake -S . -B /tmp/measure -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null
glaze=/tmp/measure/_deps/glaze-src
if [ "${1:-build}" = speed ]; then
    cmake --build /tmp/measure --target descriptions >/dev/null
    "$CXX" -std=c++23 -O3 -DNDEBUG -Iinclude -isystem "$glaze/include" measure/speed.cpp /tmp/measure/libdescriptions.a -o /tmp/speed
    /tmp/speed
else
    python3 measure/build_time.py "$glaze"
fi
