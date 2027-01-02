// The event loops and the pools. For the library's own sources only.
//
// How it works:
//   - Each event loop is one thread with one asio::io_context. A task runs every step on one loop, its home. Whoever
//     wakes it posts it to that loop.
//   - The loop puts the context of the task in use on its thread before each step.
//   - Cancellation is a std::stop_source. A scope, each of its tasks, a group and a time limit have one, and each hangs
//     on the one above. Every wait looks at it when it begins and when it ends.
//   - The waits go one way: plain threads wait for loops, loops wait for the pools, the pools wait for nothing.
#pragma once

#include "base/src/context_state.hpp"

#include <jumper/async/async.hpp>
#include <jumper/base/describe.hpp>
#include <jumper/log/log.hpp>

#include <asio/executor_work_guard.hpp>
#include <asio/io_context.hpp>
#include <asio/post.hpp>
#include <asio/steady_timer.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <iosfwd>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

namespace jumper::detail {

struct blocking_settings {
    int threads = 16;
    int queue = 1000;
};
struct plain_settings {
    int threads = 0; // 0: see `plain_threads_for`.
    int queue = 1000;
};
struct async_settings {
    int loops = 0;
    blocking_settings blocking;
    plain_settings plain;
    std::chrono::milliseconds blocked_after{100};
};
constexpr auto describe(type<blocking_settings>) {
    return fields(field<&blocking_settings::threads>(at_least(1), at_most(10000)), field<&blocking_settings::queue>(at_least(0), at_most(1000000)));
}
constexpr auto describe(type<plain_settings>) {
    return fields(field<&plain_settings::threads>("The most plain handlers that run at one time. 0: 20 for each processor that the program may use, and 200 at most.", at_least(0), at_most(10000)),
                  field<&plain_settings::queue>("How many requests wait for a thread.", at_least(0), at_most(1000000)));
}
constexpr auto describe(type<async_settings>) {
    return fields(field<&async_settings::loops>("The event loops. 0: one for each processor that the program may use.", at_least(0), at_most(1024)),
                  field<&async_settings::blocking>("The pool of jumper::blocking."), field<&async_settings::plain>("The pool of plain handlers."),
                  field<&async_settings::blocked_after>("How long one step of a task may hold up its event loop before the log line.",
                                                        at_least(std::chrono::milliseconds{1})));
}

enum class thread_kind : unsigned char { foreign, loop, blocking, plain };
thread_kind kind_of_this_thread() noexcept;
void set_kind_of_this_thread(thread_kind kind) noexcept;

struct loop {
    explicit loop(loops_state& owner) : engine(&owner) {}
    loops_state* engine;
    asio::io_context io{1}; // Its own thread runs it. Other threads only post to it.
    asio::executor_work_guard<asio::io_context::executor_type> guard = asio::make_work_guard(io);
    std::thread thread;
    task_base* next = nullptr; // Only its own thread: the task that runs next, without the queue.

    std::atomic<std::uint64_t> step{0}; // Odd inside a step. The watch reads it.
    std::mutex watched;                 // Guards `running` for the watch. Only its own thread changes it.
    Context running;                    // Of the last step.

    void post(task_base& task); // From any thread.
    void run(task_base& task);  // From a handler of `io`, on the thread of this loop, and from nowhere else.
    void run_forever(std::size_t number);
};
loop* this_loop() noexcept; // Null: not on an event loop.
inline loop& home_of(const task_base& task) noexcept { return *static_cast<loop*>(task.home); }

struct job {
    void (*call)(void*) noexcept;
    void* argument;
    task_base* task;
    Context context;
    std::atomic<int> state{0}; // 0: in the queue. 1: taken by a thread. 2: cancelled before it began.
};

// Threads are made when work comes and no thread is free, up to the limit.
class pool {
public:
    pool(thread_kind kind, const char* name, int threads, int queue) : kind_(kind), name_(name), most_threads_(static_cast<std::size_t>(threads)), places_(static_cast<std::size_t>(queue)) {}
    ~pool() { close(); }
    pool(const pool&) = delete;
    pool& operator=(const pool&) = delete;

    // False: no thread and no place left. With `at_once`, a place in the queue does not count.
    bool push(const std::shared_ptr<job>& one, bool at_once = false);
    void take_back(const std::shared_ptr<job>& one);
    void close(); // After the last task has ended.
    Error full(const std::string& work) const;

private:
    void run();
    const thread_kind kind_;
    const char* const name_;
    const std::size_t most_threads_, places_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::shared_ptr<job>> queue_;
    std::size_t active_ = 0;
    bool closing_ = false;
    std::vector<std::thread> threads_;
};

struct loops_state {
    loops_state(const async_settings& settings, Logs& logs);
    ~loops_state();
    loops_state(const loops_state&) = delete;
    loops_state& operator=(const loops_state&) = delete;

    const async_settings settings;
    Logger& log;
    std::vector<std::unique_ptr<loop>> loops;
    std::atomic<std::size_t> next_loop{0};
    pool blocking, plain;

    loop& pick() noexcept { return *loops[next_loop.fetch_add(1, std::memory_order_relaxed) % loops.size()]; }

private:
    void watch_the_loops();
    std::mutex watch_mutex_;
    std::condition_variable watch_wake_;
    bool closing_ = false;
    std::thread watch_;
};

// Two things want to wake a task: what it waits for, and the cancellation. One of them does.
struct wake_state {
    explicit wake_state(task_base& waiting) : task(&waiting) {}
    task_base* task;
    std::atomic<bool> claimed{false};
    void wake() {
        if (!claimed.exchange(true)) home_of(*task).post(*task);
    }
};
struct wake_call {
    std::shared_ptr<wake_state> waits;
    void operator()() const { waits->wake(); }
};
struct stop_all { // Hands a request to stop on.
    std::stop_source source;
    void operator()() { ask_to_stop(source); }
};

// Throws JUMPER-ASYNC-0001 or -0002 where a plain wait is refused.
void refuse_to_wait(const char* call);
Error failure_of(Code code, const std::string& reason, std::vector<Fault::Detail> details);
bool is_cancelled(const std::exception_ptr& failure) noexcept;
std::string said(const std::exception_ptr& failure);
void log_failure(Logger& log, const std::exception_ptr& failure, const std::string& work);

// As TaskScope::start, on the loop that the caller names: a connection lives on the loop of its socket.
bool start_in(TaskScope& scope, Task<> task, loop& home);

int processors_for_this_program(const char* cpu_max = "/sys/fs/cgroup/cpu.max") noexcept; // By the affinity of the process, and by the limit of its container.
// The same, for a machine with so many, and with what the system says in `cpu.max`: `150000 100000`, or `max 100000`.
int processors_within(int machine, std::istream& cpu_max);
int plain_threads_for(int processors) noexcept; // What `jumper.async.plain.threads=0` means (D-85).

} // namespace jumper::detail
