#!/usr/bin/env bash
# Proves that the tests can fail. It plants one fault at a time in a copy, and runs the one test that must see it.
# A fault counts as caught only when that test goes red, hangs, or ends in a sanitizer report. Linux.
#   bash scripts/lane.sh gcc-14 bash trials/async-stop/tests/faults.sh 1        parts 1 to 9, or `all`
#   DRY=1 bash trials/async-stop/tests/faults.sh all                            only checks that each fault still finds its line
set -uo pipefail
trial="$(cd "$(dirname "$0")/.." && pwd)"
libs="$trial/../../libs"
work="$(mktemp -d)"
cxx=${CXX:-c++}
inc="-Iinclude -Ilibs/base/include -Ilibs/container/include -Ilibs/async/include"
sources="src/error src/engine src/app tests/works"
fixed() { setarch "$(uname -m)" -R "$@"; } # With fixed addresses, because the thread sanitizer of GCC 14 cannot always start without them.
# A tool that does not start proves nothing.
[ -n "${DRY:-}" ] || for tool in address thread; do
    echo 'int main() {}' | $cxx "-fsanitize=$tool" -x c++ - -o "$work/$tool" && fixed "$work/$tool" || { echo "THE $tool SANITIZER DOES NOT START"; exit 1; }
done
tests="stop_while_awaiting ignores_cancellation deadline children blocking test_clock context stop_with_limit server refusals scope_rules failures completion drain starve context_rules"
copy() { # directory
    mkdir -p "$1/libs" && cp -r "$trial/include" "$trial/src" "$trial/tests" "$1/" && cd "$1" || return 1
    local one
    for one in base container async; do mkdir -p "libs/$one" && cp -r "$libs/$one/include" "libs/$one/"; done
}
compile() { # sanitizer, sources
    local one
    for one in "${@:2}"; do
        $cxx -std=c++23 -O1 -g "-fsanitize=$1" $inc -c "$one.cpp" -o "${one//\//-}.o" 2>>b.txt || return 1
    done
}
# The objects without a fault, once for each sanitizer. A plant compiles only what its fault changes.
base() { # sanitizer
    [ -d "$work/base-$1" ] && return
    (copy "$work/base-$1" && compile "$1" $sources) || { echo "THE TRIAL DOES NOT BUILD WITH $1: $(grep -m1 error: "$work/base-$1/b.txt")"; exit 1; }
}
run() { # test: prints why it failed, or nothing
    timeout 40 setarch "$(uname -m)" -R ./works "$1" >"$1.txt" 2>&1 && return
    local code=$? why
    [ $code = 124 ] && { echo "hangs"; return; }
    grep -q "^FATAL: " "$1.txt" && { echo "THE SANITIZER DID NOT START"; return; }
    why="$(grep -hoE 'data race|heap-use-after-free|stack-use-after-[a-z]+|stack-overflow|SEGV' "$1.txt" | head -1)"
    [ -z "$why" ] && why="$(grep -m1 -hoE 'works.cpp:[0-9]+: .*' "$1.txt" | cut -c1-90)"
    echo "${why:-exit code $code}"
}
plant() { # name, sanitizer, the test that must see it, file, sed expression
    local d=$work/$1 why
    if [ -n "${DRY:-}" ]; then
        [[ "$1" = nothing* ]] && return
        mkdir -p "$d" && cd "$work/dry" && cp "$4" "$d/one" && sed -i -E "$5" "$d/one" || { echo "$1: NO COPY"; return; }
        cmp -s "$4" "$d/one" && echo "$1: NOT PLANTED" || echo "$1: would be planted for $3"
        return
    fi
    copy "$d" || { echo "$1: NO COPY"; return; }
    cp "$work/base-$2"/*.o .
    local before; before="$(cksum <"$4")"
    sed -i -E "$5" "$4"
    if [[ "$1" != nothing* ]] && [ "$before" = "$(cksum <"$4")" ]; then echo "$1: NOT PLANTED"; return; fi
    case "$4" in
    *.hpp) compile "$2" $sources ;;
    *) compile "$2" "${4%.cpp}" ;;
    esac || { echo "$1: DOES NOT BUILD: $(grep -m1 error: b.txt)"; return; }
    $cxx "-fsanitize=$2" ./*.o -o works -pthread 2>>b.txt || { echo "$1: DOES NOT LINK: $(tail -1 b.txt)"; return; }
    if [[ "$1" = nothing* ]]; then
        local one red=()
        for one in $tests; do why="$(run "$one")"; [ -n "$why" ] && red+=("$one ($why)"); done
        [ ${#red[@]} = 0 ] && echo "$1: stayed green" || echo "$1: RED WITHOUT A FAULT: ${red[*]}"
        return
    fi
    why="$(run "$3")"
    [ -n "$why" ] && echo "$1: caught by $3 ($why)" || echo "$1: NOT CAUGHT by $3"
}
E=src/engine.cpp A=src/app.cpp R=src/error.cpp C=libs/base/include/jumper/base/context.hpp H=libs/async/include/jumper/async/async.hpp F=libs/async/include/jumper/async/detail/functions.hpp
part() {
    case "$1" in
    1)  # The stop: a task that outlives the stop function, the scope or the component.
        plant nothing address - $E '' &
        plant nothing-thread thread - $E '' &
        plant stop-returns-early address stop_while_awaiting $E '/No limit of its own: see the header/d' & wait
        plant destructor-does-not-wait address children $E '/^        state_->changed\.wait\(lock, \[this\] \{ return state_->running == 0; \}\);$/d' &
        plant scope-never-cancels address stop_while_awaiting $E '/^    detail::ask_to_stop\(state_->stop\);$/d' &
        plant sleep-ignores-cancellation address stop_while_awaiting $E '/^        on_stop\.emplace\(stop, claim\);$/d' & wait
        plant kept-component-destroyed address ignores_cancellation $A '/^        if \(all\.kept\.contains\(\*at\)\) continue;$/d' &
        plant engine-stops-in-a-stop-function address children $E 's/^(    starter\.add<trial::Engine>.*)\.phase\(Phase::infrastructure\);$/\1.on_stop(\&trial::Engine::stop);/' &
        plant cancelled-is-an-exception address stop_while_awaiting $C 's/^class Cancelled \{\};$/class Cancelled : public std::exception {};/' & wait ;;
    2)  # Children, and the first failure.
        plant all-does-not-join address children $E 's/^        if \(--all\.left == 0\) this_loop->next = all\.parent;$/        if (--all.left == 0 || (all.failure \&\& all.kind == together_kind::all)) this_loop->next = all.parent;/' &
        plant first-does-not-cancel address children $E '/^            all\.decided = true;$/{n;d}' &
        plant failure-spares-the-others address children $E '/A sibling that ends with Cancelled after it only did as it was asked/{n;n;d}' & wait
        plant group-ignores-its-parent address deadline $E '/^        all\.link\.emplace\(all\.outer, /d' &
        plant scope-task-not-counted address stop_while_awaiting $E 's/^        \+\+state_->running;$//' &
        plant failed-task-is-silent address children $E 's/^        if \(failed && !is_cancelled\(failed\)\) trial::note.*$//' & wait
        plant first-starts-from-the-end address children $E 's/^        for \(Task<>& child : children\) \{ \/\/ In the order of the list.*$/        std::reverse(children.begin(), children.end());\n        for (Task<>\& child : children) {/' &
        plant loser-starts-after-the-winner address children $E '/Awaiting a task is a wait too/d' &
        plant late-value-wins address children $F '/^        if \(out->has_value\(\)\) return;$/d' & wait
        plant chain-loses-its-turn-early address children $E 's/\+\+chained == 64/++chained == 4/' & wait ;;
    3)  # Time limits.
        plant limit-is-a-cancellation address deadline $E 's/^    if \(!state_->both->over \|\| state_->outer\.stop_requested\(\)\) return;$/    return;/' &
        plant stop-is-a-limit address deadline $E 's/^    if \(!state_->both->over \|\| state_->outer\.stop_requested\(\)\) return;$/    if (!state_->both->stop.stop_requested()) return;/' &
        plant limit-grows address deadline $E 's/inner->deadline = inner->deadline \? std::min\(\*inner->deadline, mine\.due\) : mine\.due;/inner->deadline = mine.due;/' & wait
        plant rounds-down address deadline $E 's/std::chrono::ceil<std::chrono::milliseconds>\(left\)/std::chrono::floor<std::chrono::milliseconds>(left)/' &
        plant limit-never-ends address deadline $E 's/^    else mine\.timer = mine\.clock->add\(mine\.due, over\);$//' &
        plant limit-does-not-reach-the-work address deadline $E 's/^    inner->stop = mine\.both->stop\.get_token\(\);$//' & wait
        plant limit-beyond-the-clock-is-a-limit address deadline $E 's/^    if \(mine\.due != no_end\) inner->deadline = /    inner->deadline = /' & wait ;;
    4)  # The blocking pool, and the waits that go one way.
        plant blocking-runs-on-the-loop address blocking $E 's/^        full = !on->push\(one\);$/        call(argument); one->ran = true; return false;/' &
        plant pool-without-limit address blocking $E '/^        if \(queue\.size\(\) \+ active >= room\) return false;$/d' &
        plant queued-call-starts-after-cancel address blocking $E 's/^            if \(!waits->state\.compare_exchange_strong\(in_queue, 2\)\) return;.*$/            return;/' & wait
        plant wait-on-a-loop address blocking $E 's/^    if \(this_kind == thread_kind::loop\)$/    if (false)/' &
        plant wait-in-a-blocking-call address blocking $E 's/^    if \(this_kind == thread_kind::blocking\)$/    if (false)/' &
        plant plain-pool-waits-for-itself address server $E 's/^        refused = kind == pool_kind::plain .*$/        refused = false;/' & wait
        plant watch-is-silent address blocking $E 's/^                if \(one->in_step && one->told != one->step && so_far > options\.blocked_after\) \{$/                if (false) {/' &
        plant watch-without-lock thread blocking $E '/^                const std::lock_guard look\(watch_mutex\);$/d' &
        plant reported-again-and-again address blocking $E '/one->told = one->step; \/\/ Once for each step\./d' & wait
        plant result-is-lost address blocking $E 's/^            one->ran = true;$//' & wait ;;
    5)  # The context.
        plant context-not-in-use address context $E '/^            here = &running;$/d' &
        plant call-without-context address context $E '/^            here = &one->context;$/d' &
        plant wait-loses-the-caller address context $E 's/^    task\.context = std::move\(context\);$/    task.context = Context{};/' & wait
        plant scope-task-keeps-the-caller address context $E 's/^    auto made = std::make_shared<detail::context_state>\(\); \/\/ Nobody asks.*$/    auto made = detail::copy_of(Context::current());/' &
        plant with-escapes-its-limit address context $E 's/^    auto made = copy_of\(Context::current\(\)\);$/    auto made = copy_of(wanted);/' &
        plant child-without-context address stop_while_awaiting $E 's/^    if \(!child\.own_context\) child\.context = parent\.context;$//' & wait
        plant one-context-for-all thread context $E 's/^thread_local const Context\* here = nullptr;/const Context* here = nullptr;/' &
        plant with-does-not-put-back address context $E 's/^context_in_use::~context_in_use\(\) \{ here = before_; \}$/context_in_use::~context_in_use() {}/' & wait ;;
    6)  # The test clock, and the stop function that learns its time.
        plant advance-fires-nothing address test_clock $E 's/^            if \(clock\.timers\.empty\(\) \|\| clock\.timers\.begin\(\)->first > target\) \{$/            if (true) {/' &
        plant advance-does-not-wait address test_clock $E '/^ *clock\.wait_until_quiet\(\);/d' &
        plant timers-at-the-end address test_clock $E '/Each timer sees its own time/d' & wait
        plant advance-inside-the-work address test_clock $E 's/ \|\| detail::this_kind != detail::thread_kind::foreign\)$/)/' &
        plant sleep-on-the-real-clock address test_clock $E 's/^        due = later\(clock->now\(\), time\);$/        due = std::chrono::steady_clock::now().time_since_epoch() + time;/' &
        plant stop-function-gets-its-own-limit address stop_with_limit $A 's/\? std::min\(own_limit, left\) : left;/? own_limit : left;/' & wait
        plant grace-is-ignored address stop_with_limit $E 's/^        if \(grace > std::chrono::milliseconds::zero\(\) && !state_->closed\) state_->changed\.wait_for.*$//' &
        plant stuck-function-is-waited-for address ignores_cancellation $A 's/^            if \(waits\.wait_for\(limit\) == std::future_status::ready\) \{$/            if (waits.wait(), true) {/' & wait ;;
    7)  # What is refused, and the rules of a scope.
        plant scope-on-a-loop address refusals $E '/^    detail::refuse_to_wait\("the destructor of a jumper::TaskScope"\);/d' &
        plant stop-allowed-anywhere address refusals $E '/^    detail::refuse_to_wait\("TaskScope::stop"\);$/d' &
        plant stop-from-its-own-work address refusals $E 's/mine\.state\(\) && mine\.state\(\)->scope == state_\)$/false)/' & wait
        plant task-used-twice address refusals $H '/^        if \(promise_ == nullptr\) detail::used_up\(\);$/d' &
        plant start-after-the-stop address scope_rules $E '/^        if \(state_->closed\) return false;/d' &
        plant second-stop-returns-at-once address scope_rules $E 's/^    detail::refuse_to_wait\("TaskScope::stop"\);$/&\n    if (state_->closed) return;/' & wait
        plant grace-on-the-test-clock address scope_rules $E 's/^    detail::refuse_to_wait\("TaskScope::stop"\);$/&\n    if (state_->engine->clock->test \&\& grace > std::chrono::milliseconds::zero()) grace = std::chrono::hours{24};/' &
        plant unstopped-scope-names-nothing address scope_rules $E 's/ \+ " work=" \+ names\);$/);/' &
        plant chain-never-yields address starve $E '/Tasks that never wait take their turn like the others/d' & wait
        plant awaiting-a-task-is-no-wait address starve $E '/Awaiting a task is a wait too/d' &
        plant scope-keeps-an-ended-task address scope_rules $E 's/^        gone\.reset\(\);  .*$/        static_cast<void>(gone.release());/' &
        plant grace-step-starts-nothing address scope_rules $E 's/^        if \(grace > std::chrono::milliseconds::zero\(\) && !state_->closed\) (state_->changed\.wait_for.*)$/        const bool was_closed = std::exchange(state_->closed, true);\n        if (grace > std::chrono::milliseconds::zero() \&\& !was_closed) \1/' & wait
        plant grace-waits-only-for-the-first-tasks address scope_rules $E 's/^    std::size_t running = 0;$/&\n    std::size_t ended = 0;/;s/^        --scope\.running;$/&\n        ++scope.ended;/;s/(state_->changed\.wait_for\(lock, grace, )\[this\] \{ return state_->running == 0; \}/\1[this, enough = state_->ended + state_->running] { return state_->ended >= enough; }/' & wait ;;
    8)  # Failures that nobody would see, and completions.
        plant other-failure-is-silent address failures $E '/Nobody else would see it/d' &
        plant cancellation-hides-a-failure address failures $E 's/^        if \(all\.failure\) std::rethrow_exception\(all\.failure\);$/        if (all.outer.stop_requested()) throw Cancelled{};\n&/' &
        plant completion-is-forgotten address completion $E '/It was complete before the wait/d' & wait
        plant second-complete-counts address completion $E '/^        if \(state_->done\) return false;$/d' &
        plant cancel-does-not-end-the-wait address completion $E '/^        on_stop\.emplace\(stop, \[waits = wake\] \{ waits->wake\(\); \}\);$/d' &
        plant complete-wakes-one address drain $E 's/^    for \(const std::shared_ptr<wake_state>& one : waiting\) one->wake\(\);.*$/    if (!waiting.empty()) waiting.front()->wake();/' & wait
        plant complete-runs-the-waiter address completion $E 's/^    for \(const std::shared_ptr<wake_state>& one : waiting\) one->wake\(\);.*$/    for (const std::shared_ptr<wake_state>\& one : waiting) if (!one->claimed.exchange(true)) one->task->self.resume();/' &
        plant ended-wait-is-kept address completion $E '/A wait that has ended leaves nothing behind/d' &
        plant value-lost-to-a-cancellation address completion $E 's/^        if \(!from\.done\) throw Cancelled\{\};/        if (!from.done || stop.stop_requested()) throw Cancelled{};/' & wait
        plant complete-before-the-value-is-stored address completion $E 's/^        store\(\*this, value\); \/\/ When this throws.*$/        state_->done = true;\n        store(*this, value);/' &
        plant moved-handle-is-empty address completion $H 's/^    Completion\(const Completion&\) = default; \/\/ No move.*$/    Completion(Completion\&\&) = default;\n    Completion(const Completion\&) = default;/' & wait ;;
    9)  # More rules of the context and of time.
        plant callback-sees-the-stopper address context_rules $E 's/std::exchange\(here, nullptr\)/here/' &
        plant kept-context-lives-on address context_rules $E '/A context that somebody kept is over now/d' &
        plant empty-subject-is-somebody address context_rules $R 's/subject\.empty\(\) \? nullptr : //' & wait
        plant sleep-overflows address context_rules $E 's/return by > no_end - from \? no_end : from \+ by;/return from + by;/' &
        plant handler-that-waits-counts-as-busy address context_rules $E '/counts as waiting, so a test clock can move/d' & wait ;;
    *) echo "unknown part: $1" >&2; exit 2 ;;
    esac
}
if [ -n "${DRY:-}" ]; then (copy "$work/dry") || exit 1; else base address && base thread; fi
parts="${1:?which part: 1 to 9, or all}"
[ "$parts" = all ] && parts="1 2 3 4 5 6 7 8 9"
for one in $parts; do part "$one"; done | tee "$work/all.txt"
[ -s "$work/all.txt" ] && ! grep -vqE '^[a-z0-9-]+: (caught by|stayed green|would be planted)' "$work/all.txt"
