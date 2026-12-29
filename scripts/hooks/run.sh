#!/usr/bin/env bash
# Starts a hook with a Python that works. Windows has a "python3" that only opens the app store.
for candidate in python3 python; do
    if "$candidate" -c 'import sys; sys.exit(sys.version_info < (3, 9))' >/dev/null 2>&1; then
        exec "$candidate" "$(dirname "$0")/$1" "${@:2}"
    fi
done
echo "This hook needs Python 3.9 or newer, so the action is blocked." >&2
exit 2
