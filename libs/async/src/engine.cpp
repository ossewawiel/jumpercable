#include "engine.hpp"

#include "base/src/text.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <utility>

// A task may go on on another thread, so a compiler must not keep the address of a variable of the thread across a wait.
#if defined(_MSC_VER)
#define JUMPER_NEVER_INLINED __declspec(noinline)
#else
#define JUMPER_NEVER_INLINED __attribute__((noinline))
#endif

namespace jumper::detail {
namespace {
thread_local constinit thread_kind this_kind = thread_kind::foreign;
thread_local constinit loop* loop_here = nullptr;
} // namespace

JUMPER_NEVER_INLINED thread_kind kind_of_this_thread() noexcept { return this_kind; }
JUMPER_NEVER_INLINED void set_kind_of_this_thread(thread_kind kind) noexcept { this_kind = kind; }
JUMPER_NEVER_INLINED loop* this_loop() noexcept { return loop_here; }

Error failure_of(Code code, const std::string& reason, std::vector<Fault::Detail> details) { return Error(code, reason, {{code, reason, {}, {}, std::move(details)}}); }
bool is_cancelled(const std::exception_ptr& failure) noexcept {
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
void log_failure(Logger& log, const std::exception_ptr& failure, const std::string& work) {
    log.error("{code}: a task failed, and nobody receives its failure: {said} {work}", codes::task_failed.text(), said(failure), work);
}
void used_up() { throw failure_of(codes::task_used_up, "a task was used a second time. A task runs once: call the awaiting function again for a new one.", {}); }

void refuse_to_wait(const char* call) {
    const std::string work = Context::current().name();
    if (kind_of_this_thread() == thread_kind::loop)
        throw failure_of(codes::blocks_a_loop, std::string(call) + " would hold up an event loop. An awaiting function waits with co_await.", {{"call", call, {}}, {"work", work, {}}});
    if (kind_of_this_thread() == thread_kind::blocking)
        throw failure_of(codes::pool_waits_for_itself, std::string(call) + " inside jumper::blocking could make the blocking pool wait for itself.",
                         {{"call", call, {}}, {"work", work, {}}});
}

// ---- One event loop.

void loop::post(task_base& task) {
    asio::post(io, [this, one = &task] { run(*one); });
}

void loop::run(task_base& first) {
    // A task that ends wakes whoever awaits it through `next`, and not on the stack: a long chain cannot overflow it.
    task_base* task = &first;
    for (int chained = 0; task != nullptr; ++chained) {
        if (chained == 64) return post(*task); // Tasks that never wait take their turn like the others.
        next = nullptr;
        if (task->context.state() != running.state()) { // `running` is a copy: the task can be gone before its step returns.
            const std::lock_guard lock(watched);
            running = task->context;
        }
        step.fetch_add(1, std::memory_order_relaxed);
        use_context(&running);
        task->self.resume();
        use_context(nullptr);
        step.fetch_add(1, std::memory_order_relaxed);
        task = next;
    }
}

void loop::run_forever(std::size_t number) {
    this_kind = thread_kind::loop;
    loop_here = this;
    name_this_thread("loop-" + std::to_string(number));
    io.run(); // Nothing that a handler runs throws: a task keeps its failure.
}

void task_base::wait_begins() const {
    if (context.state() && context.state()->stop.stop_requested()) throw Cancelled{}; // Awaiting a task is a wait too.
}
void task_base::start_child(task_base& child, task_base& parent) noexcept {
    child.continuation = &parent;
    if (!child.own_context) child.context = parent.context;
    child.home = parent.home;
    home_of(parent).next = &child;
}
void task_base::finished(task_base& task) noexcept {
    if (task.continuation != nullptr) home_of(task).next = task.continuation;
    else if (task.ended != nullptr) task.ended(task, task.owner);
}

// ---- All loops, the pools and the watch.

int processors_within(int machine, std::istream& cpu_max) {
    double quota = 0, period = 0;
    if (!(cpu_max >> quota >> period) || !(quota > 0) || !(period > 0)) return machine; // `max`, or no such file.
    const double whole = std::ceil(quota / period);
    return whole < machine ? std::max(1, static_cast<int>(whole)) : machine;
}
int plain_threads_for(int processors) noexcept { return processors < 10 ? 20 * std::max(processors, 1) : 200; }
int processors_for_this_program([[maybe_unused]] const char* cpu_max) noexcept {
    int count = std::max(1, static_cast<int>(std::thread::hardware_concurrency())); // It knows the affinity.
#if defined(__linux__)
    try {
        std::ifstream limit(cpu_max);
        count = processors_within(count, limit);
    } catch (...) { static_cast<void>(0); } // No such file: no limit is known.
#endif
    return count;
}

loops_state::loops_state(const async_settings& wanted, Logs& logs)
    : settings(wanted), log(logs.logger("jumper.async")), blocking(thread_kind::blocking, "blocking", wanted.blocking.threads, wanted.blocking.queue),
      plain(thread_kind::plain, "plain", wanted.plain.threads > 0 ? wanted.plain.threads : plain_threads_for(processors_for_this_program()), wanted.plain.queue) {
    const int count = wanted.loops > 0 ? wanted.loops : processors_for_this_program();
    for (int at = 0; at < count; ++at) loops.push_back(std::make_unique<loop>(*this));
    try {
        for (std::size_t at = 0; at < loops.size(); ++at) loops[at]->thread = std::thread([one = loops[at].get(), at] { one->run_forever(at); });
        watch_ = std::thread([this] { watch_the_loops(); });
    } catch (...) { // No thread left: end those that run.
        for (const std::unique_ptr<loop>& one : loops) {
            one->guard.reset();
            if (one->thread.joinable()) one->thread.join();
        }
        throw;
    }
}

loops_state::~loops_state() {
    {
        const std::lock_guard lock(watch_mutex_);
        closing_ = true;
    }
    watch_wake_.notify_all();
    watch_.join();
    blocking.close(); // Every task has ended, because every owner of a task is gone. So the pools and the loops are empty.
    plain.close();
    for (const std::unique_ptr<loop>& one : loops) {
        one->guard.reset();
        one->thread.join();
    }
}

void loops_state::watch_the_loops() {
    using namespace std::chrono;
    name_this_thread("watch");
    struct seen {
        std::uint64_t step = 0, told = 0;
        steady_clock::time_point since;
    };
    std::vector<seen> samples(loops.size());
    const milliseconds every = std::max(milliseconds{1}, settings.blocked_after / 2);
    std::unique_lock lock(watch_mutex_);
    while (!watch_wake_.wait_for(lock, every, [this] { return closing_; })) {
        const auto now = steady_clock::now();
        for (std::size_t at = 0; at < loops.size(); ++at) {
            const std::uint64_t step = loops[at]->step.load(std::memory_order_relaxed);
            seen& before = samples[at];
            if (step != before.step) {
                before.step = step;
                before.since = now;
                continue;
            }
            // Seen first after it began, so the step lasts at least this long.
            if (step % 2 == 0 || before.told == step || now - before.since < settings.blocked_after) continue;
            before.told = step; // Once for each step.
            std::string work;
            {
                const std::lock_guard look(loops[at]->watched);
                work = loops[at]->running.name();
            }
            log.warn("{code}: one step of a task holds up event loop {loop} {work} {blocked_for}", codes::loop_blocked.text(), at, work,
                     duration_cast<milliseconds>(now - before.since));
        }
    }
}

void async_parts(StarterRegistry& starter) {
    // No stop function: the loops end when their state is destroyed, after every component that needs it. A stop function
    // would end them before the components are destroyed, and then the destructor of a jumper::TaskScope could end no task.
    starter.settings<async_settings>("jumper.async");
    starter.add<loops_state>(deps<async_settings, Logs>{}).phase(Phase::infrastructure);
    starter.add<EventLoops>(deps<loops_state>{}).phase(Phase::infrastructure);
}

} // namespace jumper::detail

namespace jumper {

void EventLoops::run_and_wait(detail::task_base& task) {
    detail::refuse_to_wait("EventLoops::wait");
    struct waiter {
        std::mutex mutex;
        std::condition_variable woken;
        bool done = false;
    } mine;
    Context context = Context::current(); // The work runs for whoever waits: the same identity, trace, time and cancellation.
    if (detail::kind_of_this_thread() == detail::thread_kind::plain) {
        auto made = detail::copy_of(context);
        made->plain_waits = true;
        context = Context(std::move(made));
    }
    task.context = std::move(context);
    task.own_context = true;
    task.owner = &mine;
    task.ended = [](detail::task_base&, void* owner) noexcept {
        waiter& waits = *static_cast<waiter*>(owner);
        const std::lock_guard lock(waits.mutex);
        waits.done = true;
        waits.woken.notify_all(); // Under the lock: the waiter is gone as soon as it sees `done`.
    };
    detail::loop& home = state_->pick();
    task.home = &home;
    home.post(task);
    std::unique_lock lock(mine.mutex);
    mine.woken.wait(lock, [&mine] { return mine.done; });
}

} // namespace jumper
