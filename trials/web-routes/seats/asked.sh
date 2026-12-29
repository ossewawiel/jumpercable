#!/usr/bin/env bash
# Builds asked.cpp against the real headers with an address sanitizer and runs it, and then with -DNOBODY_ASKS, which must fail.
# Run it from the root, in a lane:   scripts/lane.sh gcc-14 bash trials/web-routes/seats/asked.sh
cxx="${CXX:-c++}"
here=trials/web-routes/seats
"$cxx" --version | head -1
set -e
includes=()
for folder in libs/*/include; do includes+=("-I$folder"); done
flags=(-std=c++20 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -pthread)
"$cxx" "${flags[@]}" -fno-sanitize=vptr -fno-rtti -c -o /tmp/untyped.o "$here/untyped.cpp"
"$cxx" "${flags[@]}" "${includes[@]}" -o /tmp/asked "$here/asked.cpp" /tmp/untyped.o &
"$cxx" "${flags[@]}" "${includes[@]}" -DNOBODY_ASKS -o /tmp/nobody "$here/asked.cpp" /tmp/untyped.o &
wait -n && wait -n
set +e
/tmp/asked
ours=$?
missed=$(/tmp/nobody | grep -c "^FAIL")
echo "with nobody asking, $missed cases fail"
[ "$ours" = 0 ] && [ "$missed" = 14 ] && echo "RESULT: every forgotten middleware is found" && exit 0
echo "RESULT: not as expected"
exit 1
