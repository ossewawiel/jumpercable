#!/usr/bin/env bash
# Proves that the tests can fail: plants one fault at a time in a copy, and expects a red test or a sanitizer report. Linux.
#   bash scripts/lane.sh gcc-14 bash trials/context/tests/faults.sh 1        parts 1 to 5, about a minute each
set -uo pipefail
trial="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d)"
fixed() { setarch "$(uname -m)" -R "$@"; } # With fixed addresses, because the thread sanitizer of GCC 14 cannot always start without them.
# A tool that does not start proves nothing.
for tool in address thread; do
    echo 'int main() {}' | ${CXX:-c++} "-fsanitize=$tool" -x c++ - -o "$work/$tool" && fixed "$work/$tool" || { echo "THE $tool SANITIZER DOES NOT START"; exit 1; }
done
plant() { # name, sanitizer, file, sed expression
    local d=$work/$1 cxx=${CXX:-c++} t found=()
    mkdir -p "$d" && cp -r "$trial/include" "$trial/src" "$trial/tests" "$d/" && cd "$d" || { echo "$1: NO COPY"; return; }
    sed -i -E "$4" "$3"
    if [[ "$1" != nothing* ]] && cmp -s "$3" "$trial/$3"; then echo "$1: NOT PLANTED"; return; fi
    for t in src/context src/engine tests/works; do
        $cxx -std=c++23 -O1 -g "-fsanitize=$2" -Iinclude -c $t.cpp -o "${t//\//-}.o" 2>>b.txt || { echo "$1: DOES NOT BUILD: $(grep -m1 error: b.txt)"; return; }
    done
    $cxx "-fsanitize=$2" ./*.o -o works -pthread 2>>b.txt || { echo "$1: DOES NOT LINK: $(tail -1 b.txt)"; return; }
    for t in ctx01 ctx02 ctx03 ctx03_queue ctx03_close ctx04 ctx05 ctx06 limits; do
        timeout 10 setarch "$(uname -m)" -R ./works $t >$t.txt 2>&1 && continue
        local code=$? why
        [ $code = 124 ] && { found+=("$t(hangs)"); break; }
        grep -q "^FATAL: " $t.txt && { echo "$1: THE SANITIZER DID NOT START"; return; }
        why="$(grep -hoE 'data race|heap-use-after-free|stack-use-after-[a-z]+|stack-overflow|works.cpp:[0-9]+: ' $t.txt | sort | uniq -c | sort -rn | head -1 | awk '{$1=""; print substr($0, 2)}')"
        found+=("$t(${why:-exit code $code})")
    done
    if [[ "$1" = nothing* ]]; then [ ${#found[@]} = 0 ] && echo "$1: stayed green" || echo "$1: RED WITHOUT A FAULT: ${found[*]}"
    elif [ ${#found[@]} = 0 ]; then echo "$1: NOT CAUGHT"; else echo "$1: caught by ${found[*]}"; fi
}
C=src/context.cpp E=src/engine.cpp T=include/jumper/task.hpp
case "${1:?which part: 1 to 5}" in
1)  # The context follows the thread, as a plain thread_local would, or is shared by all.
    plant thread-keeps-context thread $E 's/^            detail::Installed context\(\*task\.context\);/            static thread_local std::optional<detail::Installed> context; if (!context) context.emplace(*task.context);/' &
    plant one-context-for-all thread $C 's/^thread_local const Context\* here/const Context* here/' &
    plant pool-without-context thread $T 's/^( +)detail::Installed here\(\*task->context\);/\1/' & wait
    plant not-put-back address $C 's/\{ here = before_; \}/{}/' &
    plant foreign-stays-there thread $T 's/post\(\*h\.promise\(\)\.parent\);/h.promise().parent->self.resume();/' &
    plant parent-moves-along thread $E 's/^    if \(p\.continuation\) resume_next/    if (p.continuation) p.continuation->home = Loop::here();\n    if (p.continuation) resume_next/' & wait ;;
2)  # Cancellation, and children that outlive their parent.
    plant sleep-ignores-stop address $E 's/^    on_stop_\.emplace.*$//' &
    plant scope-ignores-parent address $T 's/\{ to->request_stop\(\); \}/{}/' &
    plant wakes-twice address $E 's/^        if \(sleeping_\.erase.*$//' & wait
    plant no-join address $T 's/return scope->running_ == 0; \}/return true; }/' &
    plant failure-spares-others address $E 's/^    stop_\.request_stop\(\);$//' &
    plant own-cancel-is-failure address $E 's/asked_for = stop_.*;/asked_for = false;/; s/catch \(const Cancelled&\) \{ asked/catch (const Cancelled\&) { asked/' & wait
    plant engine-leaves-early address $E 's/^    for \(auto& r : left\) r->stop.request_stop\(\);$//' &
    plant timer-without-lock thread $E '/void wake\(Sleep& s\)/{n;d}' &
    plant parallel-no-join address $E 's/return group->finished == group->jobs\.size\(\);/return true;/' & wait ;;
3)  # Deadlines, and a blocking wait on a loop.
    plant rounds-down address $C 's/std::chrono::ceil</std::chrono::floor</' &
    plant deadline-grows address $C 's/std::min\(s\.deadline, deadline\)/deadline/' &
    plant old-deadline address $C '/std::min\(s\.deadline, outer/d' &
    plant expired-is-zero address $C 's/if \(left <= Clock::duration::zero\(\)\) throw DeadlineExceeded\(\);//' & wait
    plant sleep-ignores-deadline address $E 's/^    until_ = std::min.*$//' &
    plant starts-expired address $E 's/r->context->check\(\);//' &
    plant scope-forgets-carried address $T 's/~Scope\(\) \{ stop_\.request_stop\(\); \}/~Scope() {}/' &
    plant parallel-forgets-carried address $E '/For work that a job carried away/d' &
    plant wait-on-loop address $E 's/^    if \(Loop::here\(\)\)$/    if (false)/' & wait ;;
4)  # The watch, and the pools.
    plant watch-tells-again address $E 's/seen\[i\]\.told = true;//' &
    plant watch-counts-idle address $E 's/step % 2 == 0 \|\| //' &
    plant chain-on-the-stack address $E 's/^    if \(p\.home == Loop::here\(\)\) p\.home->next\(p\);/    if (p.home == Loop::here()) { detail::Installed c(*p.context); p.self.resume(); }/' & wait
    plant caller-does-not-help address $E 's/^    group->work\(\);$/    if (group->jobs.size() == 1) group->work();/' &
    plant no-queue-limit address $E 's/if \(jobs_\.size\(\) >= limit_\) return false;//' &
    plant helpers-stay address $E '/handlers\.withdraw\(/d' &
    plant blocks-the-loop address $T 's/detail::to_pool\(h\.promise\(\), (\[this, task.*)$/detail::to_loop(\1/; s/^void to_pool\(/inline void to_loop(const std::function<void()>\& f) { f(); }\n&/' & wait ;;
5)  # What the reviewer found. The first two plant nothing, and must stay green.
    plant nothing address $E '' &
    plant nothing-thread thread $E '' &
    plant helpers-on-blockers address $E 's/loop->handlers\./loop->blockers./' &
    plant with-escapes address $C '/s\.stop = outer\.stop\(\);/d' & wait
    plant cancelled-call-starts address $T 's/^( +)task->context->check\(\);/\1/' &
    plant foreign-result address $T 's/^( +)Installed here\(context\);/\1/' &
    plant late-arrival address $E '/if \(closing\) r->stop/d' & wait
    plant carried-stays address $E '/For work that was carried away and/d' &
    plant blocker-waits address $E 's/if \(Pool::may_not_wait\)/if (false)/' &
    plant one-deadline address $E 's/^    s\.deadline = a\.deadline;/    static const auto first = a.deadline; s.deadline = first;/' & wait ;;
esac | tee "$work/all.txt"
[ -s "$work/all.txt" ] && ! grep -vqE '^[a-z-]+: (caught by|stayed green)' "$work/all.txt"
