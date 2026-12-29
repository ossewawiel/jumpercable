#!/usr/bin/env bash
# Proves that the tests can fail: plants one fault at a time in a copy, and expects a red test. Four parts, under a minute each.
#   bash scripts/lane.sh gcc-14 bash trials/container/tests/faults.sh 1
set -uo pipefail
root="$(cd "$(dirname "$0")/../../.." && pwd)"
work="$(mktemp -d)"
plant() { # name, file, sed expression
    local d=$work/$1
    mkdir -p "$d/trials" && cp -r "$root/trials/container" "$d/trials/" && cp -r "$root/cmake" "$d/" && cd "$d/trials/container" || return
    sed -i -E "$3" "$2"
    if cmp -s "$2" "$root/trials/container/$2"; then echo "$1: NOT PLANTED"; return; fi
    cmake -S . -B b -G Ninja -DCMAKE_BUILD_TYPE=Debug >/dev/null 2>&1
    cmake --build b --parallel 2 >b.txt 2>&1 || { echo "$1: DOES NOT BUILD: $(grep -m1 error: b.txt)"; return; }
    if ctest --test-dir b --output-on-failure >t.txt 2>&1; then echo "$1: NOT CAUGHT"; return; fi
    echo "$1: caught by $(grep -hoE '[0-9]+ - [a-z_-]+ ' t.txt | sort -u | cut -d' ' -f3 | tr '\n' ' ')"
}
G=src/graph.cpp A=src/application.cpp J=src/report.cpp R=include/jumper/registry.hpp
case "${1:?which part: 1, 2, 3 or 4}" in
1)  plant order $G 's/std::ranges::stable_sort\(f\.g\.nodes, \{\}, /static_cast<void>(/' &
    plant order-by-name-only $G 's/^(        auto& key = rank\[&n\] = n\.name).*$/\1;/' &
    plant order-without-needs $G "/for \(const auto& need : n\.needs\) key/d" & wait
    plant starter $G 's/!starter\.empty\(\) \?/false ?/' &
    plant second-line $G 's/^            show\(by\);//' &
    plant takes-first $G 's/found\.size\(\) == 1 \?/!found.empty() ?/; s/found\.size\(\) < 2/true/' & wait ;;
2)  plant cycle $G '/f\.what \+= named\(i\)/,/push_back/ s/g\.faults\.push_back\(std::move\(f\)\);//' &
    plant only-first $G 's/if \(found\.empty\(\)\) missing/if (found.empty() \&\& g.faults.empty()) missing/' &
    plant destroy-order $A 's/built\.pop_back\(\)/built.erase(built.begin())/; s/built\.back\(\)/built.front()/g' & wait
    plant no-cleanup $A 's/^        stop\(\);$//' &
    plant exit-code $A 's/^    return 1;$/    return 0;/' &
    plant default-stays $G 's/if \(!g\.nodes\[s\.node\]->made\.default_for\)/if (false)/' & wait ;;
3)  plant graph-builds $A 's/^(        parts_->graph = analyse.*)$/\1 if (parts_->graph.faults.empty()) start();/' &
    plant check-builds $A 's/if \(command == "check"\) \{/if (command == "check") { app.start();/' &
    plant list-unchecked $R 's/!names \|\| !real \|\| fits/true/' & wait
    plant cast $R 's/return static_cast<I\*>\(static_cast<C\*>\(p\)\);/return p;/' &
    plant tag-ignored $G 's/\(!need\.tag \|\|/(true ||/' &
    plant json-tag $J 's/n\.tag \? quoted\(name_of\(n\.tag\)\) : "null"/std::string("null")/' & wait ;;
4)  plant order-without-default $G '/default_for\) key \+=/d' &
    plant json-escape $J "s/if \(c == '\"' .*\\+= c;/if (false) {}/" &
    plant runs-twice $A '/already running/d' & wait
    plant any-type-replaces $G 's/for \(auto id : \{.*default_for\}\)/for (const Provided\& p : g.nodes[i]->as)/; s/by_type\[id\]/by_type[p.what.id]/' &
    plant as-twice $A 's/if \(std::ranges::none_of\(as.*\}\)\) as/as/' &
    plant identity-by-name $G 's/^std::string name_of\(const detail::type_ref& t\)/detail::type_id by_name(detail::type_id t) { static std::unordered_map<std::string, detail::type_id> all; return all.try_emplace((*t)->name(), t).first->second; }\n&/; s/by_type\[(.*\.id)\]/by_type[by_name(\1)]/; s/by_type\.find\(need\.id\)/by_type.find(by_name(need.id))/' & wait ;;
esac | tee "$work/all.txt"
! grep -vq ': caught by' "$work/all.txt"
