#!/usr/bin/env bash
# usage: bash marks.sh clang++        Prints one line for each case, with the marks and without.
cd "$(dirname "$0")" || exit 1
for mark in with without; do
    for case in 1 2 3 4 5 6 7 8 9 10 11; do
        flags="-std=c++20 -fsyntax-only -Wall -Wextra -DCASE=$case"
        [ $mark = with ] && flags="$flags -DMARK"
        if out=$("$@" $flags marks.cpp 2>&1); then result=compiles; else result=REFUSED; fi
        echo "$mark marks, case $case: $result $(echo "$out" | grep -m1 -oE '(error|warning): .{0,120}')"
    done
done
