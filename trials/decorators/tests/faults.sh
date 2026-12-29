#!/usr/bin/env bash
# Proves that the tests can fail: plants one fault at a time in a copy, and expects a red test. Four parts, about a minute each, and one for Clang.
#   bash scripts/lane.sh gcc-14 bash trials/decorators/tests/faults.sh 1
#   bash scripts/lane.sh clang-21 bash trials/decorators/tests/faults.sh clang
set -uo pipefail
part="${1:?which part: 1 to 4, or clang}"
root="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d)"
cxx="${CXX:-g++}"

check() { # folder. Prints the tests that failed. "BUILD" when a file that must compile does not
    cd "$1" || return
    local f words
    for f in basics decorators; do $cxx -std=c++23 -O0 -Iinclude -c src/$f.cpp -o $f.o 2>>build.txt || { echo BUILD; return; }; done
    $cxx -std=c++20 -O0 -Iinclude tests/works.cpp basics.o decorators.o -o works 2>>build.txt || { echo BUILD; return; }
    timeout 20 ./works >works.txt 2>&1 || echo -n "works($(grep -oE '^line [0-9]+' works.txt | head -4 | cut -c6- | paste -sd,)) "
    [ "${2:-}" = all ] || return
    local files=(tests/wrong/*.cpp) flag=
    [ "$part" = clang ] && files=(tests/wrong/clang/*.cpp) flag=-Werror=return-stack-address
    for f in "${files[@]}"; do
        words="$(head -1 "$f" | sed 's|^// *||')"
        if $cxx -std=c++20 -fsyntax-only $flag -Iinclude "$f" >wrong.txt 2>&1; then echo -n "$(basename "$f" .cpp) "
        elif ! grep -qE "$words" wrong.txt; then echo -n "$(basename "$f" .cpp):words "; fi
    done
}
mkdir "$work/base" && cp -r "$root"/{include,src,tests} "$work/base/"
good="$(check "$work/base" all)"
[ -z "$good" ] || { echo "red without a fault: $good"; cat "$work/base/"*.txt; exit 1; }
echo "nothing: green"

plant() { # name, file, sed expression
    local d=$work/$1 red all=
    mkdir "$d" && cp -r "$root"/{include,src,tests} "$d/" && cd "$d" || return
    sed -i -E "$3" "$2"
    if cmp -s "$2" "$root/$2"; then echo "$1: NOT PLANTED"; return; fi
    case "$1" in type-*) all=all ;; esac
    red="$(check "$d" $all)"
    case "$red" in
        *BUILD*) echo "$1: DOES NOT BUILD: $(grep -m1 error: build.txt)" ;;
        "") echo "$1: NOT CAUGHT" ;;
        *) echo "$1: caught by $red" ;;
    esac
}
H=include/jumper/decorators.hpp B=include/jumper/basics.hpp C=src/decorators.cpp T=include/jumper/task.hpp
faults() {
    if [ "$part" = clang ]; then cat <<LIST
type-dead-argument	$T	s/JUMPER_KEEPS_ALIVE \[\[clang::lifetimebound\]\]/JUMPER_KEEPS_ALIVE/
type-dead-wrapper	$T	s/, clang::coro_lifetimebound//
LIST
    return; fi
    awk "NR % 4 == $part % 4" <<LIST
commits-a-returned-failure	$H	s/if \(detail::failure_of\(result\)\) tx\.undo\(\);/if (false) tx.undo();/
commits-a-returned-failure-later	$H	s/if \(error \|\| detail::failure_of\(\*result\)\)/if (error)/
join-forgets-the-throw	$H	/^    R join\(/,/^    template/s/tx\.part_(starts|ended)\(\);/;/
join-forgets-the-throw-later	$H	/static R join_later/,/^    Database/s/tx\.part_(starts|ended)\(\);/;/
join-forgets-the-result	$H	/^    R join\(/,/^    template/s/if \(!detail::failure_of\(result\)\) tx/tx/
join-forgets-the-result-later	$H	/static R join_later/,/^    Database/s/if \(!detail::failure_of\(result\)\) tx/tx/
swallowed-statement	$C	/^void Transaction::run\(/,/^}/s/only_undo_ = true;//
swallowed-statement-later	$C	/^Task<> Transaction::run_later\(/,/^}/s/only_undo_ = true;//
lost-commit-looks-lost	$C	s/Failure\(Kind::outcome_unknown/Failure(Kind::lost_connection/
keeps-a-lost-connection	$C	s/^    throw Failure\(Kind::outcome_unknown/    open_ = false; throw Failure(Kind::outcome_unknown/
keeps-a-stuck-connection	$C	s/if \(open_\) session_->broken\(\);.*//
undo-hides-the-failure	$C	s/catch \(\.\.\.\) \{ \/\/ the first failure.*/catch (...) { throw;/
refused-commit-twice	$C	/^void Transaction::commit_failed/,/^}/s/^        open_ = false;.*//
mark-missing	$H	s/^        detail::Inside mark.*//
mark-missing-later	$H	s/\.under\(request\)//
mark-stays	$T	s/^            enter\(done\.promise\(\)\.then_request\);//
mark-leaks-to-others	$T	s/it\.request = request \? request : it\.then_request;/it.request = request ? request : \&here();/;s/^    template <class P> void await_suspend\(std::coroutine_handle<P> self\) const .*/    template <class P> void await_suspend(std::coroutine_handle<P> self) const { Loop::later(self, nullptr, time); }/
retry-unchecked	$H	s/if \(here\(\)\.open\) refuse_retry\(\);//
second-transaction-unchecked	$H	s/if \(!Apart \&\& here\(\)\.open\)/if (false)/
requires-new-refused	$H	s/if \(!Apart \&\& here/if (here/
cache-hit-hides-it	$H	s/if \(refused_inside_transaction \&\& here\(\)\.open\)/if (false)/
cache-always-refused	$H	s/if \(refused_inside_transaction \&\& here/if (here/
cache-keeps-uncommitted	$H	s/ \|\| here\(\)\.open\) return;/) return;/
cache-keeps-failures	$H	s/if \(detail::failure_of\(result\) \|\| here/if (here/
one-attempt-too-many	$C	s/\+\+done_ >= policy/done_++ >= policy/
covers-everything	$C	s/c\.kind == failure->kind\(\)/true/
covers-nothing-of-the-user	$C	s/return c\.is \&\& c\.is\(error\)/return false/
user-type-covers-ours	$C	s/^        return after\(\&failure\);/        if (auto pause = after(\&failure)) return pause;/
jitter-below-the-delay	$C	s/std::max\(policy_\.delay\.value, delay_ - (.*)\);/delay_ - \1;/
jitter-above-the-limit	$C	s/std::min\(policy_\.max_delay, delay_ \+ (.*)\);/delay_ + \1;/
no-longest-delay	$C	s/std::min<Exact>\(policy_\.max_delay, (.*)\)\);/\1);/;s/std::min\(policy_\.max_delay, delay_ \+ (.*)\);/delay_ + \1;/
no-multiplier	$C	s/Exact\(delay_\) \* policy_\.multiplier/Exact(delay_)/
deadline-ignored	$C	s/^    if \(here\(\)\.deadline .*//
argument-moved-away	$H	s/else return std::as_const\(a\);/else return std::move(a);/
policy-unchecked-attempts	$C	s/if \(policy\.attempts\.value < 1\)/if (false)/
policy-unchecked-kind	$C	s/covered\.kind == Kind::cancelled \|\| //
layer-forgotten	$H	s/^        for \(auto\& layer : inner\.layers.*//
type-retry-inside	$H	s/static_assert\(!P::has_transaction, "jumper: a retry inside[^;]*;//;s/if constexpr \(P::has_transaction \|\| !P::can_repeat\)/if constexpr (!P::can_repeat)/
type-retry-around	$H	s/if constexpr \(is_retry<F>\)/if constexpr (false)/
type-pointer-to-handle	$B	s/std::remove_pointer_t<std::remove_cvref_t<A>>/std::remove_cvref_t<A>/
type-cache-inside	$H	s/constexpr bool outside = !P::has_transaction;/constexpr bool outside = true;/
type-moved	$B	s/ \&\& std::is_copy_constructible_v<A>//
type-any-key	$H	s/return std::is_same_v<std::remove_cvref_t<std::invoke_result_t.*/return true;/
type-default-errors	$H	s/requires\(sizeof\.\.\.\(C\) > 0\)//
commit-trusts-the-driver	$C	/^void Transaction::say\(/,/^}/{s/catch \(Failure const\& failure\)/catch (std::runtime_error const\&)/;s/!failure\.answered\(\)/false/}
begin-looks-healthy	$C	/^void Transaction::begin\(/,/^}/{s/^    open_ = true;//;s/(say\("BEGIN"\);)/\1 open_ = true;/}
begin-looks-healthy-later	$C	/^Task<> Transaction::begin_later/,/^}/{s/^    open_ = true;//;s/(co_await .*"BEGIN"\);)/\1 open_ = true;/}
commit-looks-healthy-later	$C	/^Task<> Transaction::commit_later/,/^}/s/^        co_await (.*"COMMIT"\);)/        open_ = false; co_await \1/
undo-looks-healthy-later	$C	/^Task<> Transaction::undo_later/,/^}/s/^        co_await (.*"ROLLBACK"\);)/        open_ = false; co_await \1/
cut-off-block-is-saved	$C	s/ \&\& unfinished_ == 0;/;/
cut-off-statement-is-saved	$C	s/ \&\& !waiting_//
other-database-unchecked	$H	s/^        same_database\(tx\);//
other-database-unchecked-later	$H	s/^        self\.same_database\(tx\);//
cache-hit-hides-it-later	$H	/^        return result;/,/^    Cache<K, V>/s/^        check\(\);//
cache-keeps-uncommitted-later	$H	s/^        self\.keep\(key, result\);/        if (!detail::failure_of(result)) self.cache_->put(key, detail::value_in(result));/
requires-new-refused-later	$H	1,/co_await tx\.begin_later/{/static R later/,/begin_later/s/^        check\(\);/        if (here().open) detail::refuse_transaction();/}
cache-failure-fails-the-call	$H	s/\} catch \(\.\.\.\) \{ \/\/ the work is done.*/} catch (int) {/
type-throwing-result	$H	s/else if constexpr \(!safe_result<signature_t<F>>\)/else if constexpr (false)/
type-failure-by-type	$H	s/^    static_assert\(!std::is_base_of_v<Failure, E>.*//
commit-trusts-every-failure	$C	/^void Transaction::commit_failed/,/^}/s/if \(!waiting_\)/if (true)/
commit-trusts-the-driver-later	$C	/^Task<> Transaction::say_later\(/,/^}/{s/catch \(Failure const\& failure\)/catch (std::runtime_error const\&)/;s/!failure\.answered\(\)/false/}
every-failure-is-no-answer	$C	/^void Transaction::say\(/,/^}/s/!failure\.answered\(\)/true/
every-failure-is-no-answer-later	$C	/^Task<> Transaction::say_later\(/,/^}/s/!failure\.answered\(\)/true/
busy-connection-used	$C	/^void Transaction::say\(/,/^}/s/^    if \(waiting_\) refuse_busy\(\);//
busy-connection-used-later	$C	/^Task<> Transaction::say_later\(/,/^}/s/^    if \(waiting_\) refuse_busy\(\);//
LIST
}
while IFS=$'\t' read -r name file edit; do
    while [ "$(jobs -rp | wc -l)" -ge 5 ]; do wait -n; done
    plant "$name" "$file" "$edit" &
done < <(faults) > >(tee "$work/all.txt")
wait
sleep 1
[ "$(grep -c ': caught by' "$work/all.txt")" = "$(faults | wc -l)" ]
