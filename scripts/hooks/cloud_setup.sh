#!/usr/bin/env bash
# Runs when a session starts. A cloud machine comes with GCC 13, and the floor is GCC 14 (D-11), so this installs it.
# It does nothing on any other machine.
[ "${CLAUDE_CODE_REMOTE:-}" = true ] || exit 0
major="$(c++ -dumpversion 2>/dev/null | cut -d. -f1)"
if [ "${major:-0}" -ge 14 ] && command -v ninja >/dev/null && command -v cmake >/dev/null; then exit 0; fi
log="$(mktemp)"
if (timeout 60 apt-get update -qq || true) >"$log" 2>&1 &&
    DEBIAN_FRONTEND=noninteractive timeout 200 apt-get install -y -qq --no-install-recommends g++-14 ninja-build cmake >>"$log" 2>&1 &&
    for name in g++ c++; do ln -sf /usr/bin/g++-14 "/usr/local/bin/$name"; done && # CMake asks for c++ and cc.
    for name in gcc cc; do ln -sf /usr/bin/gcc-14 "/usr/local/bin/$name"; done; then
    echo "Installed $(g++ --version | head -1). Run scripts/check.sh fast directly."
else
    # What a start hook prints reaches the agent, so it knows why a check fails later.
    echo "GCC 14 could not be installed, so scripts/check.sh cannot build here. Report this and use the lane in AGENTS.md:"
    tail -5 "$log"
fi
