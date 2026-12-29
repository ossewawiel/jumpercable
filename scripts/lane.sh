#!/usr/bin/env bash
# Runs a script in a clean Linux container with one supported compiler. The same command runs here, in the cloud and
# on GitHub. Usage: scripts/lane.sh <gcc-14|gcc-15|clang-21> [command...]   Default command: scripts/check.sh full
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
lane="${1:?usage: scripts/lane.sh <gcc-14|gcc-15|clang-21> [command...]}"
shift
case "$lane" in
    gcc-14) base=gcc:14 cxx=g++ ;;
    gcc-15) base=gcc:15 cxx=g++ ;;
    clang-21) base=silkeh/clang:21 cxx=clang++ ;;
    *) echo "unknown lane: $lane" >&2; exit 2 ;;
esac
[ $# -gt 0 ] || set -- bash scripts/check.sh full
# A cloud machine has Docker, but nothing starts it.
if [ "${CLAUDE_CODE_REMOTE:-}" = true ] && ! docker info >/dev/null 2>&1; then
    log="$(mktemp)"
    setsid nohup dockerd >"$log" 2>&1 & # Its own session, so that it outlives whoever started this lane.
    for _ in $(seq 30); do docker info >/dev/null 2>&1 && break; sleep 1; done
    docker info >/dev/null 2>&1 || { echo "Docker did not start:" >&2; tail -20 "$log" >&2; exit 1; }
fi
docker build -q -t "jumper-lane:$lane" --build-arg "BASE=$base" --build-arg "CXX=$cxx" - \
    <"$root/tools/lanes/Dockerfile" >/dev/null
# The source goes in as a stream, so the container never writes to the working folder.
tar -C "$root" --exclude=./build --exclude=./.git --exclude=./docs -cf - . |
    MSYS_NO_PATHCONV=1 docker run --rm -i --security-opt seccomp=unconfined "jumper-lane:$lane" \
        bash -c 'tar -xf - && exec "$@"' lane "$@"
