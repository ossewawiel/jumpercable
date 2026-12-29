#!/usr/bin/env bash
# Runs the wrong uses of examples/wrong with this compiler, without a build. Run it from the root, in a lane.
cxx="${CXX:-c++}"
include="-Iexamples"
for module in base json http async container web config app log; do include="$include -Ilibs/$module/include"; done
python3 -B examples/wrong/check.py compile "$cxx" -std=c++20 -fsyntax-only -Wall -Wextra -Werror $include -- examples/wrong/*.cpp | grep -v "^refused" | cut -c1-260 | head -60
