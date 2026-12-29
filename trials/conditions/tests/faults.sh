#!/usr/bin/env bash
# Proves that the tests can fail: plants one fault at a time in a copy, and expects a red test. The tests compile once, and a fault in src/
# compiles one file again. Three parts, about a minute each.
#   bash scripts/lane.sh gcc-14 bash trials/conditions/tests/faults.sh 1
set -uo pipefail
part="${1:?which part: 1, 2 or 3}"
root="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d)"
cxx="${CXX:-g++}"
tests="works search $(cd "$root/tests" && ls starter_*.cpp module_*.cpp | sed 's/\.cpp//')"

compile_tests() { # folder
    cd "$1" && mkdir -p o && for t in $tests; do echo "tests/$t.cpp o/$t.o"; done >jobs
    for n in 1 2 3 4; do echo "-DORDER=$n tests/program.cpp o/program-$n.o"; done >>jobs
    xargs -P "$2" -I{} sh -c 'std=20; case "{}" in *search*) std=23 ;; esac; set -- {}; for last; do :; done; '"$cxx"' -std=c++$std -O0 -Iinclude -Itests -c $(echo "{}" | sed "s/ [^ ]*$//") -o $last' <jobs
}
check() { # folder. Prints the tests that failed
    cd "$1" || return
    local lib="o/decide.o o/report.o o/application.o" parts="$(ls o/starter_*.o o/module_*.o)" n
    for f in decide report application; do [ -f "o/$f.o" ] || $cxx -std=c++23 -O0 -Iinclude -c "src/$f.cpp" -o "o/$f.o" || return 9; done
    for t in works search; do $cxx "o/$t.o" $lib -o $t; timeout 60 ./$t 3000 >$t.txt 2>&1 || echo -n "$t "; done
    for n in 1 2 3 4; do $cxx "o/program-$n.o" $parts $lib -o "p$n"; done
    timeout 60 python3 tests/program.py ./p1 ./p2 ./p3 ./p4 >program.txt 2>&1 || echo -n "program "
}
mkdir "$work/base" && cp -r "$root"/{include,src,tests} "$work/base/" && compile_tests "$work/base" 4
good="$(check "$work/base")"
[ -z "$good" ] || { echo "red without a fault: $good"; cat "$work/base/"*.txt; exit 1; }
cat "$work/base/search.txt"

plant() { # name, file, sed expression
    local d=$work/$1 red
    cp -r "$work/base" "$d" && cd "$d" || return
    sed -i -E "$3" "$2"
    if cmp -s "$2" "$root/$2"; then echo "$1: NOT PLANTED"; return; fi
    rm -f "o/$(basename "$2" .cpp).o"
    case "$2" in include/*) rm -f o/*.o; compile_tests "$d" 3 2>b.txt ;; esac
    red="$(check "$d" 2>>b.txt)"
    if grep -q 'error:' b.txt; then echo "$1: DOES NOT BUILD: $(grep -m1 error: b.txt)"; elif [ -z "$red" ]; then echo "$1: NOT CAUGHT"; else echo "$1: caught by $red"; fi
}
D=src/decide.cpp J=src/report.cpp A=src/application.cpp H=include/jumper/starter.hpp
faults() {
    awk "NR % 3 == $part % 3" <<LIST
list-order	$D	s/std::ranges::stable_sort\(sorted.*/;/
equal-rows-gives	$D	/for \(auto t : u\.gives\) key/d
equal-rows-needs	$D	/for \(auto t : u\.needs\) key/d
orders-unsorted	$D	/ranges::sort\(it\.d\.orders/d
answers-too-early	$D	/if \(d\.answers\[w\] == Answer::open\) any/d
one-pass	$D	s/moved = false;/break;/
counts-itself	$D	s/return g != u \&\& /return /
counts-own-parts	$D	s/ \&\& !\(d\.units\[u\]\.is_starter \&\& .* == u\)//
starter-ignored	$D	s/unit\.starter == nobody \? Answer::yes : d\.answers\[unit\.starter\]/Answer::yes/
never-yields	$D	s/if \(!last_look \&\& need_not_wait.*/;/
yields-to-all	$D	s/ \&\& steps_aside\(g, a\.type\)//
yields-asking-only	$D	s/steps_aside\(u, a\.type\) \&\& //
yields-one-step	$D	s/more \|= yields\.insert.*/break;/
ring-silent	$D	s/if \(!yields\.contains\(\{u, u\}\)/if (true/
rivals-by-class-first	$D	s/std::ranges::stable_sort\(quarrels.*/;/
rivals-settled-pairs	$D	s/if \(other <= r \|\| .*continue;/if (other <= r) continue;/
rivals-told-too-early	$D	s/told\.insert\(at\.begin.*/told.insert(rivals.begin(), rivals.end());/;s/^( *)if \(at\.empty\(\)\) continue;.*/\1if (at.empty()) { told.insert(rivals.begin(), rivals.end()); continue; }/
rivals-silent	$D	s/^    it\.rival_defaults\(told\);|^        it\.rival_defaults\(told\);//
circles-silent	$D	s/^        it\.circles\(told\);//
twice-silent	$D	s/^    it\.same_name_twice\(\);//
false-counts	$D	s/a\.any_value \? !same_text\(it->second, "false"\)/a.any_value ? true/
case-counts	$D	s/std::tolower\(c\)/c/g
unset-ignored	$D	s/a\.unset_too \? Answer::yes : Answer::no/Answer::no/
no-reason-in-fault	$D	s/^                    f\.what \+= "\. " .*//
needs-unchecked	$D	s/^    it\.missing_needs\(\);//
shows-the-value	$D	s/" is set" : /" is set to " + it->second : /
stale-reason	$D	s/ask\(u, a, true\)/ask(u, a)/
not-replaced	$H	s/\.when\(missing<I>\(\)\)//
own-class-kept	$H	s/return part\.when\(missing<C>\(\)\);/return part;/
active-always	$J	s/quoted\(d\.units\[s\]\.name\), word\(d\.answers\[s\]\)/quoted(d.units[s].name), "true"/
exit-code	$A	s/return app\.faults\(\)\.empty\(\) \? 0 : 1;/return 0;/
LIST
}
while IFS=$'\t' read -r name file edit; do
    while [ "$(jobs -rp | wc -l)" -ge 4 ]; do wait -n; done
    plant "$name" "$file" "$edit" &
done < <(faults) > >(tee "$work/all.txt")
wait
sleep 1
[ "$(grep -c ': caught by' "$work/all.txt")" = "$(faults | wc -l)" ]
