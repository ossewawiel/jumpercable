#!/usr/bin/env bash
# The one check (BD-04). Usage: scripts/check.sh [fast|full]
#   fast  header rules, tests of the judge and of the score, debug build, tests
#   full  the same, then the release build, and the sanitizers on Linux
set -euo pipefail
cd "$(dirname "$0")/.."
tier="${1:-fast}"
python="$(command -v python3 || command -v python)"

run() {
    echo "== $1"
    cmake --preset "$1" >"build-$1.log" 2>&1 || { cat "build-$1.log"; exit 1; }
    cmake --build --preset "$1" --parallel >>"build-$1.log" 2>&1 || { cat "build-$1.log"; exit 1; }
    rm -f "build-$1.log"
    ctest --preset "$1"
}

"$python" scripts/check_headers.py
echo "== judge"
"$python" -B tests/acceptance/test_compare.py
"$python" -B scripts/test_contracts.py
case "$(uname -s)" in
    MINGW* | MSYS*) presets_fast=(windows) presets_full=(windows) ;;
    *) presets_fast=(dev) presets_full=(dev release asan tsan) ;;
esac
case "$tier" in
    fast) presets=("${presets_fast[@]}") ;;
    full) presets=("${presets_full[@]}") ;;
    *) echo "usage: scripts/check.sh [fast|full]" >&2; exit 2 ;;
esac
for preset in "${presets[@]}"; do run "$preset"; done
echo "check: $tier passed"
