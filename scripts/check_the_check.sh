#!/usr/bin/env bash
# A gate counts only after it has been seen to fail (BD-11). This plants one fault at a time in a copy of the
# project and expects scripts/check.sh to refuse each one, for the right reason.
set -uo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
header=libs/base/include/jumper/base/version.hpp
missed=0

plant() { # name, text the output must contain, command that plants the fault
    local dir="$work/$1"
    mkdir -p "$dir"
    (cd "$root" && tar --exclude=./build --exclude=./.git --exclude=./docs -cf - .) | tar -xf - -C "$dir"
    (cd "$dir" && eval "$3")
    if out="$(cd "$dir" && bash scripts/check.sh fast 2>&1)"; then
        echo "MISSED  $1: the check passed"; missed=1
    elif ! grep -qE "$2" <<<"$out"; then
        echo "WRONG   $1: the check failed, but not for this fault"; tail -15 <<<"$out"; missed=1
    else
        echo "caught  $1"
    fi
}

plant cpp23-in-public-header "expected" \
    "printf '#include <expected>\nnamespace jumper { std::expected<int, int> planted(); }\n' >> $header"
plant vendor-header-in-public-header "includes openssl/ssl.h" \
    "printf '#include <openssl/ssl.h>\n' >> $header"
plant compiler-warning "unused" \
    "printf 'static int planted(int unused_value) { return 1; }\nint planted_use() { return planted(2); }\n' >> libs/base/src/version.cpp"
plant wrong-answer "wrong text" \
    "sed -i 's/return \"0.0.1\"/return \"9.9.9\"/' libs/base/src/version.cpp"
plant no-tests "[Nn]o tests" \
    "sed -i '/jumper_add_test/d' libs/base/CMakeLists.txt"
plant judge-ignores-the-status "test_created_must_be_201" \
    "sed -i 's/if one\[\"status\"\] != two\[\"status\"\]:/if False:/' tests/acceptance/compare.py"
plant score-ignores-a-gap "test_a_gap_and_a_missing_test_stay_false" \
    "sed -i 's/ and contract not in gaps$//' scripts/contracts.py"
plant a-lost-judge-passes "test_one_of_two_judges_lost_fails" \
    "sed -i 's/for judge in sorted(set(before) - .*$/for judge in []]/' scripts/contracts.py"
plant a-deleted-judge-passes "test_a_deleted_judge_script_fails" \
    "sed -i 's/if not runs(read(script(judge)) or \"\"):$/if False:/' scripts/contracts.py"
plant an-emptied-judge-passes "test_an_emptied_judge_script_fails" \
    "sed -i 's/elif not runs(text):$/elif False:/' scripts/contracts.py"
plant a-wrong-list-name-passes "test_a_wrong_entry_for_a_judge_fails" \
    "sed -i 's/ and tests_of(read, where) is None:$/ and False:/' scripts/contracts.py"
plant a-second-list-hides-the-first "test_a_second_list_does_not_hide_an_emptied_one" \
    "sed -i 's/if key not in compared and/if key not in (where[\"tests\"], before[\"tests\"], \"not_judged\") and/' scripts/contracts.py"
plant an-entry-of-another-form-passes "test_an_entry_of_another_form_fails" \
    "sed -i 's/ for judge in wrong\]$/ for judge in []]/' scripts/contracts.py"
plant a-changed-test-is-not-shown "test_a_reviewer_sees_a_changed_test" \
    "sed -i 's/ and one\[name\] != two\[name\]\]$/ and False]/' scripts/contracts.py"
plant a-changed-judge-is-not-shown "test_a_reviewer_sees_a_changed_judge" \
    "sed -i 's/ if base(file) not in (None, now(file))\]$/ if False]/' scripts/contracts.py"
plant a-contract-leaves-in-silence "test_a_reviewer_sees_a_contract_that_left" \
    "sed -i 's/ if contract not in promised(now)\]$/ if False]/' scripts/contracts.py"
plant a-fault-ends-with-0 "test_a_fault_ends_with_1" \
    "sed -i 's/return 1 if found else 0$/return 0/' scripts/contracts.py"
plant a-score-without-a-judge "test_no_score_without_every_judge" \
    "sed -i 's/if broken(here):.*$/if False:/' scripts/contracts.py"
plant a-leak-in-a-header-passes "test_a_leak_in_a_header_of_an_error_is_reported" \
    "sed -i 's/leak = header_leak(.*$/leak = None/' tests/acceptance/compare.py"
plant an-example-that-does-not-compile "the listed dependencies do not match" \
    "printf 'void planted(jumper::Registry& app) { app.add<shop::Orders>(); }\n' >> examples/wire-a-service.cpp"
plant a-wrong-use-that-compiles "WRONG +lookup_by_type.cpp" \
    "sed -i 's/static_assert(detail::never<T>, \"jumper: components are not looked up by type/static_assert(true, \"jumper: components are not looked up by type/' libs/container/include/jumper/container/container.hpp"
plant the-domain-sees-the-framework "jumper/base/base.hpp" \
    "sed -i 's/#pragma once/#pragma once\n#include <jumper\/base\/base.hpp>/' examples/shop/shop.hpp"

exit $missed
