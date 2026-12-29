#!/usr/bin/env bash
# Builds and tests the trial with the compiler at hand: debug and optimised, and on Linux also under the thread and address sanitizers.
#   bash scripts/lane.sh gcc-14 bash trials/async-stop/run.sh [debug|release|tsan|asan ...]
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p build
run() { # name, configuration, CMake options
    local dir="build/async-stop-$1" config="$2"
    echo "== $1"
    cmake -S trials/async-stop -B "$dir" "${@:3}" >"$dir.log" 2>&1 || { cat "$dir.log"; exit 1; }
    cmake --build "$dir" --config "$config" --parallel 4 >"$dir.log" 2>&1 || { cat "$dir.log"; exit 1; }
    local start=()
    # The thread sanitizer of GCC 14 cannot start when Linux spreads the addresses widely, as Docker on Windows does.
    [ "$1" = tsan ] && start=(setarch "$(uname -m)" -R)
    "${start[@]}" ctest --test-dir "$dir" -C "$config" --output-on-failure --parallel 3
}
case "$(uname -s)" in
MINGW* | MSYS*) all=(windows-debug windows-release windows-asan) ;;
*) all=(debug release tsan asan) ;;
esac
[ $# -gt 0 ] && all=("$@")
for one in "${all[@]}"; do
    case "$one" in
    windows-debug) run windows Debug -G "Visual Studio 18 2026" -A x64 ;;
    windows-release) run windows Release -G "Visual Studio 18 2026" -A x64 ;;
    # Not Debug: its run-time checks do not go together with the address sanitizer. A dash, because Git Bash reads a slash as a path.
    windows-asan)
        # The program needs the sanitizer's library beside the compiler. Without it Windows shows a box, and the test hangs.
        PATH="$(ls -d "/c/Program Files/Microsoft Visual Studio/18/Community/VC/Tools/MSVC/"*/bin/Hostx64/x64 | tail -1):$PATH"
        run windows-asan RelWithDebInfo -G "Visual Studio 18 2026" -A x64 "-DCMAKE_CXX_FLAGS=-fsanitize=address -EHsc" ;;
    debug) run debug Debug -G Ninja -DCMAKE_BUILD_TYPE=Debug ;;
    release) run release Release -G Ninja -DCMAKE_BUILD_TYPE=Release ;;
    tsan) run tsan Debug -G Ninja -DCMAKE_BUILD_TYPE=Debug "-DCMAKE_CXX_FLAGS=-fsanitize=thread -O1" ;;
    asan) run asan Debug -G Ninja -DCMAKE_BUILD_TYPE=Debug "-DCMAKE_CXX_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all" ;;
    *) echo "unknown: $one" >&2; exit 2 ;;
    esac
done
