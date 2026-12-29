// Trial 6. What stands behind `jumper/async/async.hpp`, `jumper/base/context.hpp` and `jumper/base/clock.hpp`, as small as
// the proof needs it. Not the library: nothing may build on it.
//
// How it works, in the words of trial 4, which this follows:
//   - A context is a value that never changes. A task holds one, and the event loop puts it in use on its thread before
//     every step of the task.
//   - A task runs every step on one event loop, its home. Whoever wakes it puts it in the queue of that loop.
//   - Cancellation is a `std::stop_source`. A scope, each of its tasks, a group and a time limit have one, and each hangs
//     on the one above. Every wait looks at it when it starts and when it ends.
//   - The waits go one way: plain threads wait for loops, loops wait for the pools, the pools wait for nothing.
#include "trial/app.hpp"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <thread>
#include <unordered_map>

namespace jumper {
namespace detail {

using on_line = std::chrono::nanoseconds; // A moment on the time line of one clock.
using stop_call = std::stop_callback<std::function<void()>>;

enum class thread_kind : unsigned char { foreign, loop, blocking, plain };
struct loop;
namespace {
thread_local thread_kind this_kind = thread_kind::foreign;
thread_local loop* this_loop = nullptr;
thread_local const Context* here = nullptr; // The context in use on this thread. Null: none.

std::string text_of(std::chrono::nanoseconds time) {
    using namespace std::chrono;
    if (time % seconds{1} == nanoseconds::zero()) return std::to_string(duration_cast<seconds>(time).count()) + "s";
    if (time % milliseconds{1} == nanoseconds::zero()) return std::to_string(duration_cast<milliseconds>(time).count()) + "ms";
    return std::to_string(duration_cast<microseconds>(time).count()) + "us";
}
Fault fault(Code code, std::string reason, std::vector<Fault::Detail> details) { return Fault{code, std::move(reason), {}, {}, std::move(details)}; }
Error error(Code code, const std::string& reason, std::vector<Fault::Detail> details) { return Error(code, reason, {fault(code, reason, std::move(details))}); }
bool is_cancelled(const std::exception_ptr& failure) {
    try {
        std::rethrow_exception(failure);
    } catch (const Cancelled&) { return true; } catch (...) {
        return false;
    }
}
std::string said(const std::exception_ptr& failure) {
    try {
        std::rethrow_exception(failure);
    } catch (const std::exception& known) { return known.what(); } catch (...) {
        return "something that is no std::exception";
    }
}
// Asks work to end. A std::stop_callback of the user runs inside this call, on this thread. It sees no request there,
// and so never the request of whoever ends the work (CTX-02).
void ask_to_stop(std::stop_source& source) {
    const Context* const before = std::exchange(here, nullptr);
    source.request_stop();
    here = before;
}
// A later moment. A time beyond the end of the clock gives the end of the clock, and nothing falls due there.
constexpr on_line no_end = on_line::max();
on_line later(on_line from, std::chrono::nanoseconds by) { return by > no_end - from ? no_end : from + by; }
} // namespace

void used_up() { throw error(codes::task_used_up, "a task was used a second time. A task runs once: call the awaiting function again for a new one.", {}); }

// ---- Time.

struct clock_state {
    clock_state(bool is_test, on_line start) : test(is_test), test_now(start) {
        if (!test) thread = std::thread([this] { run(); });
    }
    ~clock_state() {
        {
            const std::lock_guard lock(mutex);
            closing = true;
        }
        changed.notify_all();
        if (thread.joinable()) thread.join();
    }

    const bool test;
    std::mutex mutex;
    std::condition_variable changed;
    on_line test_now;
    std::multimap<on_line, std::pair<std::uint64_t, std::function<void()>>> timers;
    std::uint64_t next_id = 1;
    bool closing = false;
    std::thread thread; // The real clock fires its timers here. A test clock fires them inside `advance`.

    // What is in a queue or runs right now, on the loops and the pools of every application of this clock.
    std::atomic<long> busy{0};
    std::mutex quiet_mutex;
    std::condition_variable quiet;

    on_line now() {
        if (!test) return std::chrono::steady_clock::now().time_since_epoch();
        const std::lock_guard lock(mutex);
        return test_now;
    }
    std::uint64_t add(on_line due, std::function<void()> fire) {
        if (due == no_end) return 0; // Nothing falls due at the end of the clock.
        const std::lock_guard lock(mutex);
        const std::uint64_t id = next_id++;
        timers.emplace(due, std::pair{id, std::move(fire)});
        changed.notify_all();
        return id;
    }
    void remove(on_line due, std::uint64_t id) {
        const std::lock_guard lock(mutex);
        const auto [from, to] = timers.equal_range(due);
        for (auto at = from; at != to; ++at)
            if (at->second.first == id) {
                timers.erase(at);
                return;
            }
    }
    void began() { busy.fetch_add(1); }
    void ended() {
        if (busy.fetch_sub(1) == 1) {
            const std::lock_guard lock(quiet_mutex);
            quiet.notify_all();
        }
    }
    void wait_until_quiet() {
        std::unique_lock lock(quiet_mutex);
        quiet.wait(lock, [this] { return busy.load() == 0; });
    }
    void run() {
        std::unique_lock lock(mutex);
        while (!closing) {
            if (timers.empty()) {
                changed.wait(lock);
                continue;
            }
            const on_line due = timers.begin()->first, at = std::chrono::steady_clock::now().time_since_epoch();
            if (at < due) {
                changed.wait_for(lock, std::min(due - at, on_line(std::chrono::hours{1})));
                continue;
            }
            std::function<void()> fire = std::move(timers.begin()->second.second);
            timers.erase(timers.begin());
            lock.unlock();
            fire();
            fire = nullptr;
            lock.lock();
        }
    }
};

// ---- The context.

struct scope_state;
// What a task of a scope calls its work. The scope reads it for the report of a scope that was not stopped.
struct scope_work {
    std::mutex mutex;
    std::string name;
};

struct context_state {
    Identity identity;
    Trace trace;
    std::string name;
    std::stop_token stop;            // Asked to stop: the work is cancelled, or its time is over.
    std::optional<on_line> deadline; // On the time line of `clock`.
    clock_state* clock = nullptr;
    bool plain_waits = false;          // A thread of the plain pool waits for this work.
    const scope_state* scope = nullptr; // The scope whose task this work is, or is awaited by.
    std::shared_ptr<scope_work> work;
};

namespace {
std::shared_ptr<context_state> copy_of(const Context& context) {
    return context.state() ? std::make_shared<context_state>(*context.state()) : std::make_shared<context_state>();
}
} // namespace

context_in_use::context_in_use(const Context& wanted) : inner_(context_inside(wanted)), before_(here) { here = &inner_; }
context_in_use::~context_in_use() { here = before_; }

Context context_inside(const Context& wanted) {
    auto made = copy_of(Context::current());
    made->identity = wanted.identity();
    made->trace = wanted.trace();
    made->name = wanted.name();
    if (made->work && !made->name.empty()) {
        const std::lock_guard lock(made->work->mutex);
        made->work->name = made->name;
    }
    return Context(std::move(made));
}

// ---- The event loops and the pools.

struct loops_state;

struct loop {
    explicit loop(loops_state& owner) : engine(&owner) {}
    loops_state* engine;
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<task_base*> queue;
    bool closing = false;
    std::thread thread;
    task_base* next = nullptr; // Only its own thread: the task that runs next, without the queue.

    std::mutex watch_mutex; // What the watch reads.
    bool in_step = false;
    std::chrono::steady_clock::time_point step_began;
    std::uint64_t step = 0, told = 0;
    std::string work;

    void post(task_base& task);
    void run();
};

struct job {
    void (*call)(void*) noexcept;
    void* argument;
    task_base* task;
    Context context;
    std::atomic<int> state{0}; // 0: in the queue. 1: taken by a thread. 2: cancelled before it began.
    bool ran = false;
};

struct pool {
    pool(loops_state& owner, thread_kind threads_are, const char* called, std::size_t thread_count, std::size_t queue_limit);
    loops_state* engine;
    thread_kind kind;
    const char* name;
    std::size_t room; // Threads and places in the queue.
    std::size_t places;
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<std::shared_ptr<job>> queue;
    std::size_t active = 0;
    bool closing = false;
    std::vector<std::thread> threads;

    bool push(const std::shared_ptr<job>& one);
    bool take_back(const std::shared_ptr<job>& one);
    void run();
    void close();
};

struct loops_state {
    clock_state* clock = nullptr;
    trial::Options options;
    std::vector<std::unique_ptr<loop>> loops;
    std::atomic<std::size_t> next_loop{0};
    std::unique_ptr<pool> blocking, plain;
    std::thread watch;
    std::mutex watch_mutex;
    std::condition_variable watch_wake;
    bool closing = false;
    bool stopped = false;

    loop& pick() { return *loops[next_loop.fetch_add(1) % loops.size()]; }
    void watch_the_loops();
};

namespace {
loop& home_of(task_base& task) { return *static_cast<loop*>(task.home); }
} // namespace

void loop::post(task_base& task) {
    engine->clock->began();
    {
        const std::lock_guard lock(mutex);
        queue.push_back(&task);
    }
    wake.notify_one();
}

void loop::run() {
    this_kind = thread_kind::loop;
    this_loop = this;
    for (;;) {
        task_base* task = nullptr;
        {
            std::unique_lock lock(mutex);
            wake.wait(lock, [this] { return closing || !queue.empty(); });
            if (queue.empty()) return;
            task = queue.front();
            queue.pop_front();
        }
        // A task that ends wakes whoever awaits it through `next`, and not on the stack: a long chain cannot overflow it.
        std::size_t chained = 0;
        while (task != nullptr) {
            next = nullptr;
            const Context running = task->context; // A copy: the task can be gone before its step returns.
            {
                const std::lock_guard look(watch_mutex);
                in_step = true;
                step_began = std::chrono::steady_clock::now();
                ++step;
                work = running.name();
            }
            here = &running;
            task->self.resume();
            here = nullptr;
            {
                const std::lock_guard look(watch_mutex);
                in_step = false;
            }
            task = next;
            if (task != nullptr && ++chained == 64) post(*task), task = nullptr; // Tasks that never wait take their turn like the others.
        }
        engine->clock->ended();
    }
}

void task_base::wait_begins() const {
    if (context.stop_token().stop_requested()) throw Cancelled{}; // Awaiting a task is a wait too.
}

void task_base::start_child(task_base& child, task_base& parent) noexcept {
    child.continuation = &parent;
    if (!child.own_context) child.context = parent.context;
    child.home = parent.home;
    this_loop->next = &child;
}

void task_base::finished(task_base& task) noexcept {
    if (task.continuation != nullptr) this_loop->next = task.continuation;
    else if (task.ended != nullptr) task.ended(task, task.owner);
}

pool::pool(loops_state& owner, thread_kind threads_are, const char* called, std::size_t thread_count, std::size_t queue_limit)
    : engine(&owner), kind(threads_are), name(called), room(thread_count + queue_limit), places(queue_limit) {
    for (std::size_t at = 0; at < thread_count; ++at) threads.emplace_back([this] { run(); });
}
bool pool::push(const std::shared_ptr<job>& one) {
    {
        const std::lock_guard lock(mutex);
        if (queue.size() + active >= room) return false;
        engine->clock->began();
        queue.push_back(one);
    }
    wake.notify_one();
    return true;
}
bool pool::take_back(const std::shared_ptr<job>& one) {
    const std::lock_guard lock(mutex);
    const auto at = std::find(queue.begin(), queue.end(), one);
    if (at == queue.end()) return false;
    queue.erase(at);
    return true;
}
void pool::run() {
    this_kind = kind;
    for (;;) {
        std::shared_ptr<job> one;
        {
            std::unique_lock lock(mutex);
            wake.wait(lock, [this] { return closing || !queue.empty(); });
            if (queue.empty()) return;
            one = std::move(queue.front());
            queue.pop_front();
            ++active;
        }
        int in_queue = 0;
        if (one->state.compare_exchange_strong(in_queue, 1)) {
            here = &one->context;
            one->call(one->argument);
            here = nullptr;
            one->ran = true;
            home_of(*one->task).post(*one->task);
        }
        {
            const std::lock_guard lock(mutex);
            --active;
        }
        engine->clock->ended();
    }
}
void pool::close() {
    {
        const std::lock_guard lock(mutex);
        closing = true;
    }
    wake.notify_all();
    for (std::thread& thread : threads) thread.join();
    threads.clear();
}

void loops_state::watch_the_loops() {
    const auto every = std::max(std::chrono::milliseconds{1}, options.blocked_after / 4);
    std::unique_lock lock(watch_mutex);
    while (!closing) {
        watch_wake.wait_for(lock, every);
        if (closing) break;
        lock.unlock();
        for (const std::unique_ptr<loop>& one : loops) {
            std::string report;
            {
                const std::lock_guard look(one->watch_mutex);
                const auto so_far = std::chrono::steady_clock::now() - one->step_began;
                if (one->in_step && one->told != one->step && so_far > options.blocked_after) {
                    one->told = one->step; // Once for each step.
                    report = "JUMPER-ASYNC-0003 loop_blocked work=" + one->work + " blocked_for=" + text_of(std::chrono::duration_cast<std::chrono::milliseconds>(so_far));
                }
            }
            if (!report.empty()) trial::note(report);
        }
        lock.lock();
    }
}

namespace {

void refuse_to_wait(const char* call) {
    const std::string work = Context::current().name();
    if (this_kind == thread_kind::loop)
        throw error(codes::blocks_a_loop, std::string(call) + " would hold up an event loop. An awaiting function waits with co_await.", {{"call", call, {}}, {"work", work, {}}});
    if (this_kind == thread_kind::blocking)
        throw error(codes::pool_waits_for_itself, std::string(call) + " inside jumper::blocking could make the blocking pool wait for itself.",
                    {{"call", call, {}}, {"work", work, {}}});
}

// ---- The waits of the library.

struct wake_state {
    task_base* task;
    std::atomic<bool> claimed{false}; // Two things want to wake the task: what it waits for, and the cancellation. One of them does.
    void wake() {
        if (!claimed.exchange(true)) home_of(*task).post(*task);
    }
};

struct sleep_wait : own_wait {
    explicit sleep_wait(std::chrono::nanoseconds wanted) : time(wanted) {}
    std::chrono::nanoseconds time;
    std::stop_token stop;
    clock_state* clock = nullptr;
    on_line due{};
    std::uint64_t timer = 0;
    std::optional<stop_call> on_stop;

    bool await_ready() const noexcept { return false; }
    template <class P> bool await_suspend(std::coroutine_handle<P> waiting) {
        task_base& task = waiting.promise();
        stop = task.context.stop_token();
        if (stop.stop_requested()) return false;
        if (time <= std::chrono::nanoseconds::zero()) {
            home_of(task).post(task); // Lets the other tasks of the loop run.
            return true;
        }
        clock = this_loop->engine->clock;
        due = later(clock->now(), time);
        const auto wake = std::make_shared<wake_state>(&task);
        const auto claim = [wake] { wake->wake(); };
        timer = clock->add(due, claim);
        on_stop.emplace(stop, claim);
        return true;
    }
    void await_resume() {
        on_stop.reset();
        if (timer != 0) clock->remove(due, timer);
        if (stop.stop_requested()) throw Cancelled{};
    }
};

struct pool_wait : own_wait {
    pool_wait(pool_kind wanted, void (*function)(void*) noexcept, void* with) : kind(wanted), call(function), argument(with) {}
    pool_kind kind;
    void (*call)(void*) noexcept;
    void* argument;
    pool* on = nullptr;
    std::shared_ptr<job> one;
    std::optional<stop_call> on_stop;
    bool full = false, refused = false;
    std::string work;

    bool await_ready() const noexcept { return false; }
    template <class P> bool await_suspend(std::coroutine_handle<P> waiting) {
        task_base& task = waiting.promise();
        const context_state* state = task.context.state().get();
        work = task.context.name();
        if (state != nullptr && state->stop.stop_requested()) return false; // The call never starts.
        refused = kind == pool_kind::plain && state != nullptr && state->plain_waits;
        if (refused) return false;
        on = kind == pool_kind::blocking ? this_loop->engine->blocking.get() : this_loop->engine->plain.get();
        one = std::make_shared<job>(call, argument, &task, task.context);
        full = !on->push(one);
        if (full) return false;
        on_stop.emplace(task.context.stop_token(), [waits = one, from = on] {
            int in_queue = 0;
            if (!waits->state.compare_exchange_strong(in_queue, 2)) return; // It runs, or it ran: nothing can interrupt it.
            const bool left_the_queue = from->take_back(waits);
            home_of(*waits->task).post(*waits->task);
            if (left_the_queue) from->engine->clock->ended();
        });
        return true;
    }
    void await_resume() {
        on_stop.reset();
        if (refused)
            throw error(codes::pool_waits_for_itself, "jumper::plain_handler in work that a thread of the plain pool waits for could make that pool wait for itself.",
                        {{"call", "jumper::plain_handler", {}}, {"work", work, {}}});
        if (full)
            throw error(codes::pool_full, std::string("the ") + on->name + " pool has no thread and no place in its queue left.",
                        {{"pool", on->name, {}}, {"threads", std::to_string(on->room - on->places), {}}, {"queue", std::to_string(on->places), {}}, {"work", work, {}}});
        if (!one || !one->ran) throw Cancelled{};
    }
};

} // namespace

// Tasks that run together on one loop: for `all` and for `first`. Only that loop's thread touches a group. Its `stop`
// is another matter: anybody may ask.
struct group_state {
    explicit group_state(together_kind wanted) : kind(wanted) {}
    together_kind kind;
    std::size_t left = 0;
    task_base* parent = nullptr;
    std::stop_source stop;
    std::stop_token outer;
    std::optional<stop_call> link;
    std::exception_ptr failure;
    bool decided = false;
    static void child_ended(task_base& child, void* owner) noexcept {
        group_state& all = *static_cast<group_state*>(owner);
        const std::exception_ptr failed = static_cast<task_promise<void>&>(child).failure;
        const bool real = failed && !is_cancelled(failed);
        bool thrown = false; // Whether this failure is the one that the owner gets.
        if (all.kind == together_kind::first) {
            if (!all.decided) all.failure = failed, thrown = true;
            all.decided = true;
            ask_to_stop(all.stop);
        } else if (failed) {
            // The first failure counts. A sibling that ends with Cancelled after it only did as it was asked.
            if (!all.failure || (is_cancelled(all.failure) && real)) all.failure = failed, thrown = true;
            ask_to_stop(all.stop);
        }
        if (real && !thrown) trial::note("JUMPER-ASYNC-0004 task_failed said=" + said(failed) + " work=" + child.context.name()); // Nobody else would see it.
        if (--all.left == 0) this_loop->next = all.parent;
    }
};

namespace {

struct group_wait : own_wait {
    group_wait(group_state& made, std::vector<Task<>>& from) : all(made), children(from) {}
    group_state& all;
    std::vector<Task<>>& children;

    bool await_ready() const noexcept { return children.empty(); }
    template <class P> void await_suspend(std::coroutine_handle<P> waiting) {
        task_base& parent = waiting.promise();
        all.parent = &parent;
        all.left = children.size();
        all.outer = parent.context.stop_token();
        auto inner = copy_of(parent.context);
        inner->stop = all.stop.get_token();
        const Context context(std::move(inner));
        all.link.emplace(all.outer, [source = all.stop]() mutable { ask_to_stop(source); });
        for (Task<>& child : children) { // In the order of the list: of tasks that end without waiting, the first one wins.
            task_base& task = child.promise();
            task.context = context;
            task.own_context = true;
            task.ended = &group_state::child_ended;
            task.owner = &all;
            task.home = parent.home;
            home_of(parent).post(task);
        }
    }
    void await_resume() {
        all.link.reset();
        ask_to_stop(all.stop); // A context that somebody kept is over now.
        // No failure: every task of `all` gave its result, or the winner of `first` did. That result counts, also when
        // the work was asked to end meanwhile.
        if (all.failure) std::rethrow_exception(all.failure);
    }
};

} // namespace

Task<> on_pool(pool_kind pool, void (*call)(void* argument) noexcept, void* argument) { co_await pool_wait{pool, call, argument}; }

Task<> together(together_kind kind, std::vector<Task<>> children) {
    group_state all(kind);
    co_await group_wait{all, children};
}

void run_under(task_base& task, const Context& context) noexcept {
    task.context = context;
    task.own_context = true;
}

struct time_limit::state {
    struct shared {
        std::stop_source stop;
        std::atomic<bool> over{false};
    };
    std::shared_ptr<shared> both = std::make_shared<shared>();
    std::optional<stop_call> link;
    std::stop_token outer;
    clock_state* clock = nullptr;
    on_line due{};
    std::uint64_t timer = 0;
    std::chrono::nanoseconds limit{};
    std::string work;
};

time_limit::time_limit(std::chrono::nanoseconds limit) : state_(new state) {
    const Context outer = Context::current();
    state& mine = *state_;
    mine.clock = this_loop->engine->clock;
    mine.limit = limit;
    mine.work = outer.name();
    mine.outer = outer.stop_token();
    mine.due = later(mine.clock->now(), limit);
    auto inner = copy_of(outer);
    inner->stop = mine.both->stop.get_token();
    if (mine.due != no_end) inner->deadline = inner->deadline ? std::min(*inner->deadline, mine.due) : mine.due; // A limit only comes nearer.
    inner->clock = mine.clock;
    context_ = Context(std::move(inner));
    mine.link.emplace(mine.outer, [both = mine.both] { ask_to_stop(both->stop); });
    const auto over = [both = mine.both] {
        both->over = true;
        ask_to_stop(both->stop);
    };
    if (limit <= std::chrono::nanoseconds::zero()) over();
    else mine.timer = mine.clock->add(mine.due, over);
}
time_limit::~time_limit() {
    state_->link.reset();
    if (state_->timer != 0) state_->clock->remove(state_->due, state_->timer);
    ask_to_stop(state_->both->stop); // A context that somebody kept is over now.
    delete state_;
}
void time_limit::throw_if_over() const {
    if (!state_->both->over || state_->outer.stop_requested()) return;
    const std::string reason = "the work ran out of time. Its limit was " + text_of(state_->limit) + ".";
    throw DeadlineExceeded(codes::deadline_exceeded, reason, {fault(codes::deadline_exceeded, reason, {{"limit", text_of(state_->limit), {}}, {"work", state_->work, {}}})});
}

// ---- A scope.

struct scope_state {
    loops_state* engine = nullptr;
    std::mutex mutex;
    std::condition_variable changed;
    std::stop_source stop;
    bool closed = false; // The tasks were asked to end. No new task starts.
    struct one {
        explicit one(Task<> made) : task(std::move(made)) {}
        Task<> task;
        std::stop_source stop; // Its own, below the scope's: a context that somebody kept is over when this task ends.
        std::optional<stop_call> link;
        std::shared_ptr<scope_work> work = std::make_shared<scope_work>();
    };
    std::unordered_map<task_base*, std::unique_ptr<one>> tasks;
    std::size_t running = 0;

    static void child_ended(task_base& child, void* owner) noexcept {
        scope_state& scope = *static_cast<scope_state*>(owner);
        const std::exception_ptr failed = static_cast<task_promise<void>&>(child).failure;
        std::unique_ptr<one> gone;
        {
            const std::lock_guard lock(scope.mutex);
            gone = std::move(scope.tasks.find(&child)->second);
            scope.tasks.erase(&child);
        }
        if (failed && !is_cancelled(failed)) trial::note("JUMPER-ASYNC-0004 task_failed said=" + said(failed) + " work=" + gone->work->name);
        gone->link.reset();
        ask_to_stop(gone->stop); // A context that somebody kept is over now.
        gone.reset();            // The task is destroyed here, with what it held. Only then does the scope count it as ended.
        const std::lock_guard lock(scope.mutex);
        --scope.running;
        scope.changed.notify_all();
    }
};

// ---- A completion.

std::atomic<long> waits_held{0}; // By all completions together. Only the trial's test reads it.
struct completion_state {
    std::mutex mutex;
    bool done = false;
    std::vector<std::shared_ptr<wake_state>> waiting;
};

namespace {
struct completion_wait : own_wait {
    explicit completion_wait(completion_state& of) : from(of) {}
    completion_state& from;
    std::stop_token stop;
    std::shared_ptr<wake_state> wake;
    std::optional<stop_call> on_stop;

    bool await_ready() const noexcept { return false; }
    template <class P> bool await_suspend(std::coroutine_handle<P> waiting) {
        task_base& task = waiting.promise();
        stop = task.context.stop_token();
        if (stop.stop_requested()) return false;
        wake = std::make_shared<wake_state>(&task);
        {
            const std::lock_guard lock(from.mutex);
            if (from.done) return false; // It was complete before the wait.
            from.waiting.push_back(wake);
            ++waits_held;
        }
        on_stop.emplace(stop, [waits = wake] { waits->wake(); });
        return true;
    }
    void await_resume() {
        on_stop.reset();
        const std::lock_guard lock(from.mutex);
        if (wake) waits_held -= static_cast<long>(std::erase(from.waiting, wake)); // A wait that has ended leaves nothing behind.
        if (!from.done) throw Cancelled{}; // A value that has come is handed over, also when the work was asked to end at the same moment.
    }
};
} // namespace

completion_base::completion_base() : state_(new completion_state) {}
completion_base::~completion_base() { delete state_; }
bool completion_base::complete(void* value, void (*store)(completion_base& into, void* value)) {
    std::vector<std::shared_ptr<wake_state>> waiting;
    {
        const std::lock_guard lock(state_->mutex);
        if (state_->done) return false;
        store(*this, value); // When this throws, nothing is completed.
        state_->done = true;
        waiting.swap(state_->waiting);
        waits_held -= static_cast<long>(waiting.size());
    }
    for (const std::shared_ptr<wake_state>& one : waiting) one->wake(); // Each goes on on its own loop, never inside this call.
    return true;
}
Task<> completion_base::completed() { co_await completion_wait{*state_}; }

void async_parts(StarterRegistry& starter) {
    // No stop function: the loops end when the engine is destroyed, after every component that needs it. A stop function
    // would end them before the components are destroyed, and then the destructor of a jumper::TaskScope could end no task.
    starter.add<trial::Engine>(deps<Clock, trial::Options>{}).phase(Phase::infrastructure);
    starter.add<EventLoops>(deps<trial::Engine>{}, [](trial::Engine& engine) { return std::make_unique<EventLoops>(engine.state()); });
}

} // namespace detail

// ---- The public functions.

#if defined(_MSC_VER)
__declspec(noinline)
#else
__attribute__((noinline))
#endif
Context Context::current() noexcept {
    return detail::here != nullptr ? *detail::here : Context{}; // Never inlined: a thread can change between two reads (trial 4).
}
Identity Context::identity() const noexcept { return state_ ? state_->identity : Identity{}; }
Trace Context::trace() const noexcept { return state_ ? state_->trace : Trace{}; }
const std::string& Context::name() const& noexcept {
    static const std::string none;
    return state_ ? state_->name : none;
}
std::string Context::name() && { return state_ ? state_->name : std::string{}; }
std::optional<std::chrono::milliseconds> Context::time_left() const {
    if (!state_) return std::nullopt;
    if (state_->stop.stop_requested()) throw Cancelled{};
    if (!state_->deadline) return std::nullopt;
    const std::chrono::nanoseconds left = *state_->deadline - state_->clock->now();
    if (left <= std::chrono::nanoseconds::zero()) throw Cancelled{};
    return std::chrono::ceil<std::chrono::milliseconds>(left); // Never zero: zero means "no limit" to many clients.
}
std::stop_token Context::stop_token() const noexcept { return state_ ? state_->stop : std::stop_token{}; }
void Context::check() const {
    if (!state_) return;
    if (state_->stop.stop_requested()) throw Cancelled{};
    if (state_->deadline && state_->clock->now() >= *state_->deadline) throw Cancelled{};
}
Context Context::with_identity(Identity identity) const {
    auto made = detail::copy_of(*this);
    made->identity = std::move(identity);
    return Context(std::move(made));
}
Context Context::with_trace(Trace trace) const {
    auto made = detail::copy_of(*this);
    made->trace = trace;
    return Context(std::move(made));
}
Context Context::with_name(std::string name) const {
    auto made = detail::copy_of(*this);
    made->name = std::move(name);
    return Context(std::move(made));
}

std::chrono::system_clock::time_point Clock::now() const noexcept {
    if (!state_->test) return std::chrono::system_clock::now();
    const std::lock_guard lock(state_->mutex);
    return std::chrono::system_clock::time_point(std::chrono::duration_cast<std::chrono::system_clock::duration>(state_->test_now));
}
TestClock::TestClock() : TestClock(std::chrono::system_clock::time_point(std::chrono::seconds{946684800})) {}
TestClock::TestClock(std::chrono::system_clock::time_point start)
    : TestClock(std::make_unique<detail::clock_state>(true, std::chrono::duration_cast<std::chrono::nanoseconds>(start.time_since_epoch()))) {}
TestClock::TestClock(std::unique_ptr<detail::clock_state> state) : Clock(*state), owned_(std::move(state)) {}
TestClock::~TestClock() = default;

void TestClock::advance(std::chrono::nanoseconds by) {
    detail::clock_state& clock = state();
    if (by < std::chrono::nanoseconds::zero() || detail::this_kind != detail::thread_kind::foreign)
        throw detail::error(codes::test_clock_refused, "a test clock moves forward, and only the test moves it.", {{"by", detail::text_of(by), {}}});
    clock.wait_until_quiet(); // What was only just started has reached its first wait.
    detail::on_line target;
    {
        const std::lock_guard lock(clock.mutex);
        target = detail::later(clock.test_now, by);
    }
    for (;;) {
        std::function<void()> fire;
        {
            const std::lock_guard lock(clock.mutex);
            if (clock.timers.empty() || clock.timers.begin()->first > target) {
                clock.test_now = target;
                break;
            }
            clock.test_now = std::max(clock.test_now, clock.timers.begin()->first); // Each timer sees its own time.
            fire = std::move(clock.timers.begin()->second.second);
            clock.timers.erase(clock.timers.begin());
        }
        fire();
        clock.wait_until_quiet(); // The work that woke up has reached its next wait.
    }
    clock.wait_until_quiet();
}

Task<> sleep_for(std::chrono::nanoseconds time) { co_await detail::sleep_wait{time}; }
Task<> all(std::vector<Task<>> tasks) { co_await detail::together(detail::together_kind::all, std::move(tasks)); }

void EventLoops::run_and_wait(detail::task_base& task) {
    detail::refuse_to_wait("EventLoops::wait");
    struct waiter {
        std::mutex mutex;
        std::condition_variable woken;
        bool done = false;
        detail::clock_state* counted = nullptr; // Set for a thread that the clock counts as busy: a plain handler.
    } mine;
    Context context = Context::current(); // The work runs for whoever waits: the same identity, trace, time and cancellation.
    if (detail::this_kind == detail::thread_kind::plain) {
        auto made = detail::copy_of(context);
        made->plain_waits = true;
        context = Context(std::move(made));
        mine.counted = state_->clock;
    }
    task.context = std::move(context);
    task.own_context = true;
    task.owner = &mine;
    task.ended = [](detail::task_base&, void* owner) noexcept {
        waiter& waits = *static_cast<waiter*>(owner);
        if (waits.counted != nullptr) waits.counted->began(); // The handler goes on: it is busy again before its task stops counting.
        const std::lock_guard lock(waits.mutex);
        waits.done = true;
        waits.woken.notify_all();
    };
    detail::loop& home = state_->pick();
    task.home = &home;
    home.post(task);
    if (mine.counted != nullptr) mine.counted->ended(); // A plain handler that waits here counts as waiting, so a test clock can move.
    std::unique_lock lock(mine.mutex);
    mine.woken.wait(lock, [&mine] { return mine.done; });
}

TaskScope::TaskScope(EventLoops& loops) : state_(nullptr) {
    detail::refuse_to_wait("the destructor of a jumper::TaskScope"); // It waits for the tasks, so a scope does not live where waiting is refused.
    state_ = new detail::scope_state;
    state_->engine = &loops.state();
}

bool TaskScope::start(Task<> task) {
    detail::task_base& child = task.promise();
    auto mine = std::make_unique<detail::scope_state::one>(std::move(task));
    auto made = std::make_shared<detail::context_state>(); // Nobody asks, no trace, no time limit: the work is the scope's own.
    made->stop = mine->stop.get_token();
    made->scope = state_;
    made->work = mine->work;
    child.context = Context(std::move(made));
    child.own_context = true;
    child.ended = &detail::scope_state::child_ended;
    child.owner = state_;
    detail::loop& home = state_->engine->pick();
    child.home = &home;
    {
        const std::lock_guard lock(state_->mutex);
        if (state_->closed) return false; // The task is destroyed without a step: nothing runs after the stop.
        ++state_->running;
        mine->link.emplace(state_->stop.get_token(), [source = mine->stop]() mutable { detail::ask_to_stop(source); });
        state_->tasks.emplace(&child, std::move(mine));
    }
    home.post(child);
    return true;
}

void TaskScope::stop(std::chrono::milliseconds grace) {
    detail::refuse_to_wait("TaskScope::stop");
    if (const Context mine = Context::current(); mine.state() && mine.state()->scope == state_)
        throw detail::error(codes::pool_waits_for_itself, "TaskScope::stop in work of this scope would wait for its own caller.", {{"call", "TaskScope::stop", {}}, {"work", mine.name(), {}}});
    {
        std::unique_lock lock(state_->mutex);
        if (grace > std::chrono::milliseconds::zero() && !state_->closed) state_->changed.wait_for(lock, grace, [this] { return state_->running == 0; }); // Real time.
        state_->closed = true;
    }
    detail::ask_to_stop(state_->stop);
    std::unique_lock lock(state_->mutex);
    state_->changed.wait(lock, [this] { return state_->running == 0; }); // No limit of its own: see the header.
}

TaskScope::~TaskScope() {
    {
        std::unique_lock lock(state_->mutex);
        state_->closed = true;
        if (state_->running != 0) {
            std::string names;
            for (const auto& [task, one] : state_->tasks) {
                const std::lock_guard look(one->work->mutex);
                if (!one->work->name.empty()) names += (names.empty() ? "" : ",") + one->work->name;
            }
            trial::note("JUMPER-ASYNC-0005 scope_not_stopped tasks=" + std::to_string(state_->running) + " work=" + names);
        }
    }
    detail::ask_to_stop(state_->stop);
    {
        std::unique_lock lock(state_->mutex);
        state_->changed.wait(lock, [this] { return state_->running == 0; });
    }
    delete state_;
}

} // namespace jumper

// ---- The component behind jumper::EventLoops.

namespace trial {

Engine::Engine(jumper::Clock& clock, Options& options) : state_(std::make_unique<jumper::detail::loops_state>()) {
    using namespace jumper::detail;
    loops_state& all = *state_;
    all.clock = &clock.state();
    all.options = options;
    for (std::size_t at = 0; at < options.loops; ++at) all.loops.push_back(std::make_unique<loop>(all));
    for (const std::unique_ptr<loop>& one : all.loops) one->thread = std::thread([made = one.get()] { made->run(); });
    all.blocking = std::make_unique<pool>(all, thread_kind::blocking, "blocking", options.blocking_threads, options.blocking_queue);
    all.plain = std::make_unique<pool>(all, thread_kind::plain, "plain", options.plain_threads, options.plain_queue);
    all.watch = std::thread([&all] { all.watch_the_loops(); });
}

void Engine::stop() {
    jumper::detail::loops_state& all = *state_;
    if (all.stopped) return;
    all.stopped = true;
    {
        const std::lock_guard lock(all.watch_mutex);
        all.closing = true;
    }
    all.watch_wake.notify_all();
    all.watch.join();
    for (const std::unique_ptr<jumper::detail::loop>& one : all.loops) {
        {
            const std::lock_guard lock(one->mutex);
            one->closing = true;
        }
        one->wake.notify_all();
        one->thread.join();
    }
    all.blocking->close();
    all.plain->close();
}

Engine::~Engine() { stop(); }

long waits_in_completions() { return jumper::detail::waits_held.load(); }

std::shared_ptr<jumper::Clock> real_clock() {
    struct both {
        both() : state(false, std::chrono::nanoseconds::zero()), clock(state) {}
        jumper::detail::clock_state state;
        jumper::Clock clock;
    };
    const auto made = std::make_shared<both>();
    return std::shared_ptr<jumper::Clock>(made, &made->clock);
}

} // namespace trial
