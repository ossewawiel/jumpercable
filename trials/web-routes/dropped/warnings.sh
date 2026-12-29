#!/usr/bin/env bash
# Says for each dropped result whether this compiler warns, and with which first line. Run it from the root, in a lane:
#   scripts/lane.sh gcc-15 bash trials/web-routes/dropped/warnings.sh
cxx="${CXX:-c++}"
"$cxx" --version | head -1
include=""
for module in base json http async container web config app log; do include="$include -Ilibs/$module/include"; done
for file in plain_call dropped_with bare_problem awaited_call awaited_get; do
    echo "== $file"
    "$cxx" -std=c++20 -fsyntax-only -Wall -Wextra $include "trials/web-routes/dropped/$file.cpp" 2>&1 | grep -E "warning|error" | head -1 | cut -c1-220
done
