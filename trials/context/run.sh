#!/usr/bin/env bash
# Builds and tests the trial with the compiler at hand: debug and optimised, and on Linux also under the thread and address sanitizers.
#   bash scripts/lane.sh gcc-14 bash trials/context/run.sh
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p build
run() { # name, configuration, CMake options
    local dir="build/context-$1" config="$2"
    echo "== $1"
    cmake -S trials/context -B "$dir" "${@:3}" >"$dir.log" 2>&1 || { cat "$dir.log"; exit 1; }
    cmake --build "$dir" --config "$config" --parallel 4 >"$dir.log" 2>&1 || { cat "$dir.log"; exit 1; }
    local start=()
    # The thread sanitizer of GCC 14 cannot start when Linux spreads the addresses widely, as Docker on Windows does.
    [ "$1" = tsan ] && start=(setarch "$(uname -m)" -R)
    "${start[@]}" ctest --test-dir "$dir" -C "$config" --output-on-failure --parallel 4
}
case "$(uname -s)" in
MINGW* | MSYS*)
    run windows Debug -G "Visual Studio 18 2026" -A x64
    run windows Release -G "Visual Studio 18 2026" -A x64 ;;
*)
    run debug Debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
    run release Release -G Ninja -DCMAKE_BUILD_TYPE=Release
    run tsan Debug -G Ninja -DCMAKE_BUILD_TYPE=Debug "-DCMAKE_CXX_FLAGS=-fsanitize=thread -O1"
    run asan Debug -G Ninja -DCMAKE_BUILD_TYPE=Debug "-DCMAKE_CXX_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all" ;;
esac
