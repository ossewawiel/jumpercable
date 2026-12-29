#!/usr/bin/env bash
# Builds and tests the trial with the compiler at hand: a debug and an optimised version, and on Linux also one for each sanitizer.
#   bash trials/decorators/run.sh                                   Visual Studio 2026
#   bash scripts/lane.sh gcc-14 bash trials/decorators/run.sh       or gcc-15, clang-21
# With words behind it, it does only those: debug release address,undefined thread, or measure
set -euo pipefail
cd "$(dirname "$0")/../.."
versions=(debug release address,undefined thread)
case "$(uname -s)" in MINGW* | MSYS*)
    versions=(debug release)
    if [ -z "${VSCMD_VER:-}" ]; then # start again inside the environment of the compiler, which looks for the Windows SDK with reg.exe
        export PATH="$PATH:/c/Windows/System32"
        studio="$("/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe" -version '[18,19)' -property installationPath)"
        MSYS_NO_PATHCONV=1 exec cmd.exe /c call "$studio\\VC\\Auxiliary\\Build\\vcvars64.bat" '>nul' '&&' "$(cygpath -w "$BASH")" "$(cygpath -m "$PWD/trials/decorators/run.sh")" "$@"
    fi
    ;;
esac
[ $# -eq 0 ] || versions=("$@")
one() {
    local at="build/decorators-${1%%,*}" with=(-DCMAKE_BUILD_TYPE=Debug) run=()
    case "$1" in release) with=(-DCMAKE_BUILD_TYPE=Release) ;; address* | thread) with+=("-DTRIAL_SANITIZE=$1") ;; esac
    # Some computers place programs where the thread sanitizer cannot start.
    if [ "$1" = thread ]; then run=(setarch "$(uname -m)" -R); fi
    cmake -S trials/decorators -B "$at" -G Ninja "${with[@]}" && cmake --build "$at" --parallel 3 &&
        "${run[@]}" ctest --test-dir "$at" --output-on-failure --parallel 4
}
mkdir -p build
if [ "${versions[0]}" = measure ]; then
    cmake -S trials/decorators -B build/decorators-release -G Ninja -DCMAKE_BUILD_TYPE=Release >build/decorators-measure.log &&
        cmake --build build/decorators-release --target measure >>build/decorators-measure.log || { cat build/decorators-measure.log; exit 1; }
    exec build/decorators-release/measure
fi
for v in "${versions[@]}"; do one "$v" >"build/decorators-${v%%,*}.log" 2>&1 & jobs[$!]=$v; done
bad=0
for pid in "${!jobs[@]}"; do
    if wait "$pid"; then echo "${jobs[$pid]}: $(grep 'tests passed' "build/decorators-${jobs[$pid]%%,*}.log")"
    else bad=1; echo "${jobs[$pid]}: FAILED"; grep -v '^\s*$' "build/decorators-${jobs[$pid]%%,*}.log" | tail -60; fi
done
exit $bad
