#!/usr/bin/env bash
# Prints the first error line that this compiler gives for each wrong file. Run it from the root, in a lane:
#   scripts/lane.sh gcc-15 bash trials/web-routes/message/first_lines.sh
cxx="${CXX:-c++}"
"$cxx" --version | head -1
cd trials/web-routes/message
for file in right a_missing b_missing c_missing a_extra b_extra; do
    echo "== $file"
    "$cxx" -std=c++20 -fsyntax-only "$file.cpp" 2>&1 | grep -E "error|note: .*the_|required from here" | head -3 | cut -c1-300
done
