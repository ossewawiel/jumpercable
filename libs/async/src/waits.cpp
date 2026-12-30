// The waits that the library itself writes: a time, a call on a pool, tasks that run together, and a completion.
#include "engine.hpp"

#include "base/src/text.hpp"

#include <algorithm>
#include <functional>
#include <utility>

namespace jumper {
namespace detail {
namespace {

using std::chrono::steady_clock;

// A later moment. Nothing when it is beyond the end of the clock: nothing falls due there.
std::optional<steady_clock::time_point> later(std::chrono::nanoseconds by) {
    const auto now = steady_clock::now();
    if (by >= steady_clock::time_point::max() - now) return std::nullopt;
    return now + std::chrono::ceil<steady_clock::duration>(by);
}

struct sleep_wait : own_wait {
    explicit sleep_wait(std::chrono::nanoseconds wanted) : time(wanted) {}
    std::chrono::nanoseconds time;
    std::stop_token stop;
    std::optional<asio::steady_timer> timer;
    std::optional<std::stop_callback<wake_call>> on_stop;

    bool await_ready() const noexcept { return false; }
    template <class P> bool await_suspend(std::coroutine_handle<P> waiting) {
        task_base& task = waiting.promise();
        stop = task.context.stop_token();
        if (stop.stop_requested()) return false;
        if (time <= std::chrono::nanoseconds::zero()) {
            home_of(task).post(task); // Lets the other tasks of the loop run.
            return true;
        }
        const auto wake = std::make_shared<wake_state>(task);
        if (const auto due = later(time)) {
            timer.emplace(home_of(task).io, *due);
            timer->async_wait([wake](const asio::error_code& ended) {
                if (!ended && !wake->claimed.exchange(true)) home_of(*wake->task).run(*wake->task);
            });
        }
        on_stop.emplace(stop, wake_call{wake});
        return true;
    }
    void await_resume() {
        on_stop.reset();
        timer.reset();
        if (stop.stop_requested()) throw Cancelled{};
    }
};

struct pool_wait : own_wait {
    pool_wait(pool_kind wanted, void (*function)(void*) noexcept, void* with) : kind(wanted), call(function), argument(with) {}
    struct cancel {
        std::shared_ptr<job> waits;
        pool* from;
        void operator()() const {
            int in_queue = 0;
            if (!waits->state.compare_exchange_strong(in_queue, 2)) return; // It runs, or it ran: nothing can interrupt it.
            from->take_back(waits);
            home_of(*waits->task).post(*waits->task);
        }
    };
    pool_kind kind;
    void (*call)(void*) noexcept;
    void* argument;
    pool* on = nullptr;
    std::shared_ptr<job> one;
    std::optional<std::stop_callback<cancel>> on_stop;
    bool full = false, refused = false;
    std::string work;

    bool await_ready() const noexcept { return false; }
    template <class P> bool await_suspend(std::coroutine_handle<P> waiting) {
        task_base& task = waiting.promise();
        const context_state* const state = task.context.state().get();
        if (state != nullptr && state->stop.stop_requested()) return false; // The call never starts.
        refused = kind == pool_kind::plain && state != nullptr && state->plain_waits;
        loops_state& engine = *home_of(task).engine;
        on = kind == pool_kind::blocking ? &engine.blocking : &engine.plain;
        if (!refused) {
            one = std::make_shared<job>(call, argument, &task, task.context);
            // The callback first: once the job is in the queue, this task may go on on another thread's word at any time,
            // and only `await_resume`, on this loop, looks at `on_stop` again.
            on_stop.emplace(task.context.stop_token(), cancel{one, on});
            if (one->state.load() == 2) return true; // The request came in between, and the callback has posted the task.
            full = !on->push(one, state != nullptr && state->never_queues);
            int in_queue = 0;
            if (full && !one->state.compare_exchange_strong(in_queue, 1)) return true; // Cancelled at the same moment, and posted.
        }
        if (refused || full) work = task.context.name();
        return !refused && !full;
    }
    void await_resume() {
        on_stop.reset();
        if (refused)
            throw failure_of(codes::pool_waits_for_itself, "jumper::plain_handler in work that a thread of the plain pool waits for could make that pool wait for itself.",
                             {{"call", "jumper::plain_handler", {}}, {"work", work, {}}});
        if (!one || one->state.load() == 2) throw Cancelled{};
        if (full) throw on->full(work);
    }
};

// Tasks that run together on one loop: for `all` and for `first`. Only that loop's thread touches a group. Its `stop` is
// another matter: anybody may ask.
struct group_state {
    explicit group_state(together_kind wanted) : kind(wanted) {}
    together_kind kind;
    std::size_t left = 0;
    task_base* parent = nullptr;
    std::stop_source stop;
    std::optional<std::stop_callback<stop_all>> link;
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
            if (!all.failure || (real && is_cancelled(all.failure))) all.failure = failed, thrown = true;
            ask_to_stop(all.stop);
        }
        if (real && !thrown) log_failure(home_of(child).engine->log, failed, child.context.name()); // Nobody else would see it.
        if (--all.left == 0) home_of(child).next = all.parent;
    }
};

struct group_wait : own_wait {
    group_wait(group_state& made, std::vector<Task<>>& from) : all(made), children(from) {}
    group_state& all;
    std::vector<Task<>>& children;

    bool await_ready() const noexcept { return children.empty(); }
    template <class P> void await_suspend(std::coroutine_handle<P> waiting) {
        task_base& parent = waiting.promise();
        all.parent = &parent;
        all.left = children.size();
        auto inner = copy_of(parent.context);
        inner->stop = all.stop.get_token();
        const Context context(std::move(inner));
        all.link.emplace(parent.context.stop_token(), stop_all{all.stop});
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
    std::stop_token outer;
    std::optional<std::stop_callback<stop_all>> link;
    std::optional<asio::steady_timer> timer;
    std::chrono::nanoseconds limit{};
    std::optional<std::chrono::steady_clock::time_point> own_end; // Empty: a nearer limit is around this one.
    std::string work;
    // Context::check can see that the time is over before the timer has run.
    bool is_over() const { return both->over || (own_end && std::chrono::steady_clock::now() >= *own_end); }
};

time_limit::time_limit(std::chrono::nanoseconds limit) : state_(new state) {
    state& mine = *state_;
    try {
        const Context outer = Context::current();
        mine.limit = limit;
        mine.work = outer.name();
        mine.outer = outer.stop_token();
        auto inner = copy_of(outer);
        inner->stop = mine.both->stop.get_token();
        const auto due = later(limit);
        if (due && (!inner->deadline || *due < *inner->deadline)) inner->deadline = mine.own_end = *due; // A limit only comes nearer.
        context_ = Context(std::move(inner));
        mine.link.emplace(mine.outer, stop_all{mine.both->stop});
        const auto over = [both = mine.both] {
            both->over = true;
            ask_to_stop(both->stop);
        };
        if (limit <= std::chrono::nanoseconds::zero()) over();
        else if (due) {
            mine.timer.emplace(this_loop()->io, *due);
            mine.timer->async_wait([over](const asio::error_code& ended) {
                if (!ended) over();
            });
        }
    } catch (...) {
        delete state_;
        throw;
    }
}
time_limit::~time_limit() {
    state_->link.reset();
    state_->timer.reset();
    ask_to_stop(state_->both->stop); // A context that somebody kept is over now.
    delete state_;
}
void time_limit::throw_if_over() const {
    if (!state_->is_over() || state_->outer.stop_requested()) return;
    const std::string limit = duration_text(state_->limit), reason = "the work ran out of time. Its limit was " + limit + ".";
    throw DeadlineExceeded(codes::deadline_exceeded, reason, {{codes::deadline_exceeded, reason, {}, {}, {{"limit", limit, {}}, {"work", state_->work, {}}}}});
}

// ---- A completion.

struct completion_state {
    std::mutex mutex;
    bool done = false;
    std::vector<std::shared_ptr<wake_state>> waiting;
};

namespace {
struct completion_wait : own_wait {
    explicit completion_wait(completion_state& of) : from(of) {}
    completion_state& from;
    std::shared_ptr<wake_state> wake;
    std::optional<std::stop_callback<wake_call>> on_stop;

    bool await_ready() const noexcept { return false; }
    template <class P> bool await_suspend(std::coroutine_handle<P> waiting) {
        task_base& task = waiting.promise();
        const std::stop_token stop = task.context.stop_token();
        if (stop.stop_requested()) return false;
        wake = std::make_shared<wake_state>(task);
        {
            const std::lock_guard lock(from.mutex);
            if (from.done) return false; // It was complete before the wait.
            from.waiting.push_back(wake);
        }
        on_stop.emplace(stop, wake_call{wake});
        return true;
    }
    void await_resume() {
        on_stop.reset();
        const std::lock_guard lock(from.mutex);
        if (wake) std::erase(from.waiting, wake); // A wait that has ended leaves nothing behind.
        if (!from.done) throw Cancelled{};        // A value that has come is handed over, also when the work was asked to end meanwhile.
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
    }
    for (const std::shared_ptr<wake_state>& one : waiting) one->wake(); // Each goes on on its own loop, never inside this call.
    return true;
}
Task<> completion_base::completed() { co_await completion_wait{*state_}; }

} // namespace detail

Task<> sleep_for(std::chrono::nanoseconds time) { co_await detail::sleep_wait{time}; }
Task<> all(std::vector<Task<>> tasks) { co_await detail::together(detail::together_kind::all, std::move(tasks)); }

} // namespace jumper
