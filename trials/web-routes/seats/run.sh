#!/usr/bin/env bash
# Builds the stand-in with a thread sanitizer and runs it, and then the same with -DWALK, which must be reported.
# Run it from the root, in a lane:   scripts/lane.sh clang-21 bash trials/web-routes/seats/run.sh
cxx="${CXX:-c++}"
"$cxx" --version | head -1
set -e
"$cxx" -std=c++20 -Wall -Wextra -Werror -O1 -g -fsanitize=thread -pthread -o /tmp/seats trials/web-routes/seats/seats.cpp
"$cxx" -std=c++20 -Wall -Wextra -Werror -O1 -g -fsanitize=thread -pthread -DWALK -o /tmp/seats-walk trials/web-routes/seats/seats.cpp
set +e
echo "== the check, with a thread sanitizer"
TSAN_OPTIONS="halt_on_error=1 exitcode=66" /tmp/seats
ours=$?
echo "exit code $ours"
echo "== the walk over every living middleware, with a thread sanitizer"
TSAN_OPTIONS="halt_on_error=1 exitcode=66" /tmp/seats-walk 2>&1 | grep -E "WARNING: ThreadSanitizer|^ok|^FAIL|failed" | head -4
walk=${PIPESTATUS[0]}
echo "exit code $walk"
[ "$ours" = 0 ] && [ "$walk" = 66 ] && echo "RESULT: the check is quiet, and the walk is reported" && exit 0
echo "RESULT: not as expected"
exit 1
