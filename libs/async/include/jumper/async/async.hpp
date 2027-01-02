// jumper-async: awaiting functions, the owner of their tasks, timers and the pools. One include for the module (AG-05).
// Contracts: CTX-01 to CTX-06, TST-04, and the part of APP-03 that cancels work.
//
// Write plain code. Use `co_await` only for an endpoint that holds many connections open or waits on slow services (D-30).
//
//     class Restocker {
//     public:
//         Restocker(Store& store, jumper::EventLoops& loops, jumper::Logger& log) : store_(store), log_(log), work_(loops) {}
//         void start() { work_.start(run()); }                   // .on_start(&Restocker::start)
//         void stop() { work_.stop(); }                          // .on_stop(&Restocker::stop): returns when the task has ended
//     private:
//         jumper::Task<> run() {                                 // an awaiting function
//             for (;;) {
//                 co_await jumper::sleep_for(std::chrono::minutes{5});
//                 try {
//                     co_await jumper::blocking([this] { store_.save(order()); });
//                 } catch (const std::exception& failure) {      // without this, one failed save ends the task for good
//                     log_.error("restocking failed: {}", failure);
//                 }                                              // a stop is no std::exception: it passes, and ends the loop
//             }
//         }
//         Store& store_;
//         jumper::Logger& log_;
//         jumper::TaskScope work_;                               // the last member
//     };
//     int main(int argc, char** argv) { return jumper::run(argc, argv, jumper::starters::async, restocking); }
//
// In this file, in this order: `Task`, `EventLoops`, `TaskScope`, `sleep_for`, `blocking`, `plain_handler`, `all`,
// `first`, `with`, `with_timeout`, `Completion`, the starter, the codes.
//
// Rules:
//   - An awaiting function returns a `jumper::Task<T>` and has `co_await` or `co_return` in it. Calling it runs nothing.
//     It runs when it is awaited, or when a `jumper::TaskScope` starts it.
//   - Every task has an owner that outlives it: the function that awaits it, or a scope. There is no detached work
//     (P-07). A task that has started always runs to its end, and its owner waits for that end (CTX-04).
//   - An awaiting function takes its parameters by value: `Task<> ship(Order order)`. A `const Order&`, an `Order&&`, a
//     `std::string_view` and a list of views do not compile, because each can outlive what it points at while the task
//     waits. For the same reason an awaiting member function is not `const`, and an awaiting lambda captures nothing.
//   - An `Order&` and a pointer do compile, because a component arrives that way: `Store&`. No compiler can tell a
//     component from a local. Pass a local only to a task that this function awaits, alone or in `jumper::all` or
//     `jumper::first`.
//   - A plain function may pass a task on: `return find(id);`, and so may a `std::function` in a table of routes. Nothing
//     checks such a function. Its own parameters and locals are gone when the task runs, so the task must not use them.
//   - A task runs every step on one event loop, one step at a time. `jumper::Context::current()` is the same before
//     and after each wait (CTX-01).
//   - Every `co_await` is a wait, also of a task that never waits itself. A wait ends with `jumper::Cancelled` when the
//     work was asked to end. Let it pass. It is no `std::exception`, so a loop with `catch (const std::exception&)`
//     still ends. A loop with `catch (...)` and no `throw;` does not: every later wait throws again at once, the task
//     spins, and the stop gives up on it.
//   - C++ allows no `co_await` inside a `catch`. A retry keeps the failure and waits after the `catch`:
//     `try { ... } catch (const std::exception&) { failed = std::current_exception(); }`, then `co_await` the pause.
//   - Code that blocks its thread does not belong on an event loop: it stops every task of that loop. Wrap it in
//     `jumper::blocking`. A loop that is held up longer than `jumper.async.blocked-after` is logged with the name of
//     the work (CTX-06). A task that only awaits tasks that never wait holds up nothing: the loop runs the others in turn.
//   - Hold no `std::mutex` over a `co_await`. The task goes on later, and the next task of the same loop that wants the
//     lock holds up the loop for good. No compiler sees this. The log line above shows it when it happens, and the
//     clang-tidy check `cppcoreguidelines-no-suspend-with-lock` finds it before, when the lock names its type.
//   - The waits go one way: plain code waits for an event loop, and an event loop for a pool. The other way round is
//     refused with a code, because a pool could wait for itself.
//
// Settings of this module. Each is a proposal until it is measured, but those of the plain pool: D-85 has their
// measurement, which was made on one processor only.
//   - `jumper.async.loops`, 0: the event loops. 0 means one for each processor that the program may use.
//   - `jumper.async.blocking.threads`, 16, and `jumper.async.blocking.queue`, 1000: the pool of `jumper::blocking`.
//   - `jumper.async.plain.threads`, 0, and `jumper.async.plain.queue`, 1000: the pool of `jumper::plain_handler`. 0
//     means 20 threads for each processor that the program may use, and 200 at most. The 200 cap only that count: a
//     number that is set, from 1 to 10000, is taken as it is. A request that finds every thread at work waits in the
//     queue, inside the time limit of its request.
//   - `jumper.async.blocked-after`, 100ms: how long one step of a task may hold up its event loop before the log line.
#pragma once

#include <jumper/async/detail/task.hpp>
#include <jumper/base/clock.hpp>
#include <jumper/base/context.hpp>
#include <jumper/base/error.hpp>
#include <jumper/container/container.hpp>

#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

// A name in this header may be the same as a global name in the user's file. That is no fault, so the compiler stays quiet about it here.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4456 4457 4458 4459)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#endif

namespace jumper {

/// What an awaiting function returns: work that gives a T later, or nothing for `Task<>`.
///
///     jumper::Task<int> count(std::string sku);
///     const int in_stock = co_await count("sku-1");            // in an awaiting function
///     const int in_stock = loops.wait(count("sku-1"));         // in plain code, with a jumper::EventLoops&
///
/// A task does nothing until it is awaited, and it is awaited once: after that it is used up, and a second wait throws
/// jumper::Error with JUMPER-ASYNC-0007. Call the awaiting function again for a new task. A task can be moved, so a
/// `std::vector` holds tasks for `jumper::all`. A task that nobody awaits never ran, and destroying it is safe.
/// The compiler only warns about a call without `co_await`. Build with warnings as errors, as jumper's own flags do.
template <class T> class [[nodiscard("jumper: a Task does nothing until it is awaited. Write co_await before it, or give it to a jumper::TaskScope")]] Task : public detail::task_mark {
    static_assert(!std::is_reference_v<T>, "jumper: a Task gives a value. Write jumper::Task<Order>, not jumper::Task<Order&>");

public:
    Task(Task&& other) noexcept : promise_(std::exchange(other.promise_, nullptr)) {}
    Task& operator=(Task&& other) noexcept {
        if (this != &other) {
            if (promise_) promise_->self.destroy();
            promise_ = std::exchange(other.promise_, nullptr);
        }
        return *this;
    }
    ~Task() {
        if (promise_) promise_->self.destroy();
    }

    // Not offered: a task inside the coroutine of another library. That coroutine could not carry the context.
    std::suspend_never operator co_await() const noexcept {
        static_assert(detail::never<T>, "jumper: a jumper::Task is awaited inside an awaiting function that itself returns a jumper::Task. "
                                        "From plain code, take a jumper::EventLoops& and call loops.wait(task)");
        return {};
    }
    // Not offered: a call for a pool as a task. A task can be returned, kept and handed to a scope, and by then the
    // locals that the lambda of the call uses are gone.
    template <class R> Task(detail::pool_call<R>&&) noexcept : promise_(nullptr) {
        static_assert(detail::never<R>, "jumper: jumper::blocking is awaited where it is written: co_await jumper::blocking(...). It is no task that can be "
                                        "returned, kept, or given to a scope, to jumper::all or to jumper::with_timeout, because its lambda may use locals. "
                                        "Write an awaiting function that awaits it, and use the task of that function");
    }

    explicit Task(detail::task_promise<T>& promise) noexcept : promise_(&promise) {} // For the library.
    detail::task_promise<T>& promise() {                                             // For the library.
        if (promise_ == nullptr) detail::used_up();
        return *promise_;
    }

private:
    detail::task_promise<T>* promise_;
};

/// A component of the async starter: the event loops and the pools of one application. Take a `jumper::EventLoops&` to
/// give a class a `jumper::TaskScope`, or to call an awaiting function from plain code.
class EventLoops final {
public:
    /// Plain code waits for an awaiting function: an event loop does the work, and this thread waits.
    ///
    ///     const int in_stock = loops.wait(stock.count("sku-1"));
    ///
    /// The task runs under the context of the caller: who asks, the trace, the time that is left and the cancellation.
    /// It returns what the task gives, and throws what the task throws: jumper::Cancelled when the caller's work was
    /// asked to end. Safe from any thread but two, where it throws jumper::Error:
    ///   - On an event loop, so inside an awaiting function, with JUMPER-ASYNC-0001. Write `co_await` there.
    ///   - Inside `jumper::blocking`, with JUMPER-ASYNC-0002.
    template <class T> T wait(Task<T> task) {
        run_and_wait(task.promise());
        return task.promise().take();
    }

    // Not offered: work that nobody owns. Spring's TaskExecutor has these names.
    template <class F> void execute(F&&) {
        static_assert(detail::never<F>, "jumper: work that nobody owns does not exist here. Give the class a jumper::TaskScope, and call scope.start(task)");
    }
    template <class F> void submit(F&&) {
        static_assert(detail::never<F>, "jumper: work that nobody owns does not exist here. Give the class a jumper::TaskScope, and call scope.start(task)");
    }

    explicit EventLoops(detail::loops_state& state) noexcept : state_(&state) {} // For the library.
    EventLoops(const EventLoops&) = delete;
    EventLoops& operator=(const EventLoops&) = delete;
    detail::loops_state& state() const noexcept { return *state_; } // For the library.

private:
    void run_and_wait(detail::task_base& task);
    detail::loops_state* state_;
};

/// Owns tasks that no function awaits: the work of a component. No task outlives its scope (CTX-04, P-07).
///
/// Make it a member of the class whose work it is, built from a `jumper::EventLoops&`, and declare it last. Name a stop
/// function that calls `stop()`: `.on_stop(&T::stop)`. Then the tasks have ended before any component is destroyed.
/// The limit of that stop function is the container's: all stop functions together have `jumper.stop.timeout`, and
/// `.on_stop(&T::stop, std::chrono::seconds{2})` gives this one a limit of its own (APP-03).
/// A test may hold a scope as a local: `jumper::TaskScope work(app.component<jumper::EventLoops>());`.
///
/// A task of a scope starts with no request: nobody asks, no trace, no name, no time limit. One thing is set: its
/// cancellation is the scope's. To keep who asked and the trace, write
/// `scope.start(jumper::with(jumper::Context::current(), task()))`.
/// A task that ends with an exception is logged as an error with JUMPER-ASYNC-0004. The other tasks go on.
/// A task that has ended is destroyed at once, with what it held, and the scope keeps nothing of it. So a scope may
/// start tasks for as long as the program runs.
class TaskScope final {
public:
    /// Throws jumper::Error with JUMPER-ASYNC-0001 on an event loop, so in an awaiting function, and with
    /// JUMPER-ASYNC-0002 inside `jumper::blocking`: the destructor would block there. An awaiting function owns its
    /// tasks with `jumper::all` and `jumper::first`. The object that holds a scope is never destroyed on an event loop
    /// either.
    explicit TaskScope(EventLoops& loops);
    /// Does what `stop()` does, without a time limit, and logs JUMPER-ASYNC-0005 when tasks still ran. It is the net
    /// under a forgotten stop function. It is why the scope is the last member: its tasks may use the members before it.
    ~TaskScope();
    TaskScope(const TaskScope&) = delete;
    TaskScope& operator=(const TaskScope&) = delete;

    /// Starts the task on an event loop, and returns at once: the first step of the task runs later, never inside this
    /// call. Safe from any thread, also from a task of this scope. False: `stop` has asked the tasks to end, in its
    /// step 2, or the scope is being destroyed. The task was then destroyed without a step, so nothing runs after
    /// `stop` has returned.
    ///
    /// The task runs after this call has returned, and maybe long after. Give it values, or what the component owns:
    /// no reference and no pointer to a local, and no member function of a temporary object.
    bool start(Task<> task);
    template <class T> bool start(Task<T>) {
        static_assert(detail::never<T>, "jumper: a scope starts tasks that give nothing: jumper::Task<>. Nobody would receive the value");
        return false;
    }
    template <class F>
        requires std::is_invocable_v<F&>
    bool start(F&&) {
        static_assert(detail::never<F>, "jumper: a scope starts a task, not a function that makes one. Call the awaiting function: scope.start(run())");
        return false;
    }

    /// Ends the scope, and returns only when no task of it runs any more.
    ///   1. It waits for the tasks to end by themselves, for at most `grace`. Zero or less does not wait. In this step
    ///      the scope still starts tasks, and waits for them too.
    ///      A task ends by itself when its function returns: a request that is answered. A loop that runs for the
    ///      life of the component never does, so its scope needs no `grace`: `work_.stop()`.
    ///   2. It asks the tasks that still run to end: each of their waits ends with jumper::Cancelled. From here on
    ///      `start` returns false.
    ///   3. It waits until every task has ended. This wait has no limit of its own. A call inside `jumper::blocking`
    ///      that has begun runs to its end, with or without `grace`, and step 3 waits for it. A task that swallows
    ///      jumper::Cancelled and never waits again does not end.
    /// So a stop function that calls `stop()` returns late, or not at all, when a task does not end. The application
    /// then reports the component by name, and keeps it and what it needs alive (JUMPER-APP-0003). Nothing that a
    /// running task may use is destroyed.
    ///
    /// `grace` is real time, also under a `jumper::TestClock`. A stop function that lets its work finish takes the time
    /// that it has, and keeps a part for step 3:
    ///
    ///     void stop(std::chrono::milliseconds limit) { requests_.stop(limit - std::chrono::milliseconds{500}); }
    ///
    /// A task that only waits for more work would use up the whole `grace`. Tell it first, with a
    /// `jumper::Completion<>` that it awaits beside that wait: see there.
    ///
    /// Call it from plain code that is no work of this scope. It throws jumper::Error with JUMPER-ASYNC-0001 on an
    /// event loop, and with JUMPER-ASYNC-0002 inside `jumper::blocking` and in a plain handler that a task of this
    /// scope awaits: the stop would wait for its caller. A second call, from any thread, waits like the first.
    void stop(std::chrono::milliseconds grace = std::chrono::milliseconds::zero());

    detail::scope_state& state() const noexcept { return *state_; } // For the library.

private:
    detail::scope_state* state_;
};

/// Waits. A stop, a client that went away and a time limit end the wait at once, with jumper::Cancelled.
/// A `jumper::TestClock` moves this time. Plain code that must wait writes `loops.wait(jumper::sleep_for(time))`.
/// A time beyond the end of the clock, such as `std::chrono::nanoseconds::max()`, waits until the work is asked to end.
/// Zero or less lets the other tasks of the event loop run, and goes on.
Task<> sleep_for(std::chrono::nanoseconds time);

/// Runs a call that blocks its thread on the blocking pool, and gives its result (CTX-06): an old driver, a file.
///
///     const auto order = co_await jumper::blocking([this, id] { return store_.find(id); });
///
/// Await it where it is written. Then the lambda may capture locals by reference: the awaiting function waits here
/// until the call has returned. What `blocking` gives is no task, so it cannot be given to a scope, to `jumper::all`
/// or to a function that returns a Task. Do not return it with `auto` either: its lambda may use locals that are gone.
/// The call runs under the context of the task, so `jumper::Context::current()` is the same in it.
/// Nothing can interrupt the call. Once it runs, it runs to its end, and the task waits for it also after a stop or a
/// time limit. The `co_await` then gives the result of the call, and the next wait of the task throws jumper::Cancelled.
/// A call that still waits in the queue when the work is asked to end never starts: its `co_await` throws jumper::Cancelled.
/// When the pool has no thread and no place in its queue left, the wait throws jumper::Error with JUMPER-ASYNC-0006.
/// The call may not use `EventLoops::wait`: that throws JUMPER-ASYNC-0002.
template <class F> detail::pool_call<detail::made_by<F>> blocking(F function) {
    static_assert(detail::is_plain_code<F>, "jumper: jumper::blocking takes plain code: a lambda without parameters that does not return a task. Await a task itself: co_await task()");
    return detail::call_on(detail::pool_kind::blocking, function);
}

/// For the author of a server: runs one call of a plain handler, for the request of this task, on a thread of the plain
/// pool. That is the thread of its own that a plain request gets (D-30). It registers nothing: it is `jumper::blocking`
/// for a whole handler, which may block, and which alone may wait for awaiting functions with `EventLoops::wait`.
/// Everything else is as in `jumper::blocking`. A full pool throws JUMPER-ASYNC-0006, which a server answers with 503.
/// In work that a thread of the plain pool already waits for, it throws JUMPER-ASYNC-0002.
template <class F> detail::pool_call<detail::made_by<F>> plain_handler(F function) {
    static_assert(detail::is_plain_code<F>, "jumper: jumper::plain_handler takes plain code: a lambda without parameters that does not return a task. Await a task itself: co_await task()");
    return detail::call_on(detail::pool_kind::plain, function);
}

/// Runs the tasks at the same time, and gives all their results.
///
///     auto [in_stock, cents] = co_await jumper::all(stock.count(sku), prices.cents(sku));
///
/// Every task has ended before `all` returns, so the tasks may use what the awaiting function owns (CTX-04).
/// When one task fails, the others are asked to end, `all` waits for them, and then it throws that first failure.
/// Every other failure is logged with JUMPER-ASYNC-0004. When every task gave its result, `all` gives the results,
/// also when the work was asked to end meanwhile: the next wait throws jumper::Cancelled then.
/// The tasks run on the event loop of the awaiting function, under its context.
/// A task that gives nothing has a `std::monostate` in its place. When no task gives anything, `all` gives nothing.
/// Under a time limit that cuts off one task, the answers of the others are lost too: see `jumper::with_timeout`.
template <class... T>
    requires(sizeof...(T) > 0 && !(std::is_void_v<T> && ...))
Task<std::tuple<detail::kept<T>...>> all(Task<T>... tasks) {
    return detail::all_values(std::move(tasks)...);
}
template <class... T>
    requires(sizeof...(T) > 0 && (std::is_void_v<T> && ...))
Task<> all(Task<T>... tasks) {
    return detail::all_nothing(std::move(tasks)...);
}
/// For a number of tasks that is known only when the program runs. The results come in the order of the tasks.
template <class T> Task<std::vector<T>> all(std::vector<Task<T>> tasks) { return detail::all_listed(std::move(tasks)); }
Task<> all(std::vector<Task<>> tasks);

/// Runs the tasks at the same time, until the first of them ends, with a result or with a failure. That one wins: the
/// others are asked to end, and `first` waits until they have ended.
///
///     if (co_await jumper::first(connection->closed(), answer(request)) == 0) co_return;    // the client went away (CTX-03)
///
/// What it gives says who won:
///   - Tasks that give nothing: the place of the winner, from 0.
///   - Tasks that all give the same type: the value of the winner. `co_await jumper::first(near.price(sku), far.price(sku))`.
///   - Other tasks: a `std::variant` with one place for each task, and `std::monostate` for a task that gives nothing.
///     Its `index()` is the place of the winner.
/// When the winner failed, `first` throws its failure. A failure of another task is logged with JUMPER-ASYNC-0004.
///
/// When several could win: the tasks start in the order of the list, one after the other. A task that awaits nothing,
/// or only a `jumper::Completion` that is complete, ends before the next one starts. So of such tasks the first in the
/// list wins, and the tasks after it never start. Put first what should win a tie. In every other case the task that
/// ends first wins. A task that awaits many others in a row takes turns with the rest of the list, also when none of
/// them waits.
/// A loser usually ends with jumper::Cancelled. A loser that had its result already ends with it, and that value is
/// destroyed without a log line. So let no task lose that takes something away: a read that takes bytes off a
/// connection, an accept, a pop from a queue. Race a task that only says that something is there, and take it after
/// the race:
///
///     if (co_await jumper::first(stop_began_.wait(), connection->readable()) == 0) co_return;   // the stop wins a tie
///     Request request = co_await connection->read();                                            // no race can lose this request
template <class... T>
    requires(sizeof...(T) > 1)
Task<detail::first_gives<T...>> first(Task<T>... tasks) {
    return detail::first_ended(std::move(tasks)...);
}

/// Runs a task under another context: with the identity, the trace and the name of `context`, and with the time limit
/// and the cancellation of the place where it runs. `jumper::with(context, lambda)` in `<jumper/base/context.hpp>`
/// does the same for plain code.
///
///     co_await jumper::with(jumper::Context::current().with_identity(jumper::Identity{"ann"}), next(request));
///
/// A `catch` around it runs under the context outside. To log a failure with the trace of `context`, catch in the task.
template <class T> Task<T> with(Context context, Task<T> task) { return detail::under(std::move(context), std::move(task)); }

/// Gives a task a time limit, on the clock of the application. The limit can only come nearer: inside another limit, the
/// nearer one holds. `jumper::Context::current().time_left()` reads it inside the task (CTX-05).
///
///     const int in_stock = co_await jumper::with_timeout(std::chrono::seconds{2}, stock.count(sku));
///
/// When the time is over, the task is asked to end: each of its waits ends with jumper::Cancelled. After the task has
/// ended, `with_timeout` throws jumper::DeadlineExceeded to its caller, with JUMPER-BASE-0004. So the limit looks
/// different from its two sides: jumper::Cancelled inside, and jumper::DeadlineExceeded, a jumper::Error, outside.
///   - The limit ends waits, and nothing else. A call inside `jumper::blocking` that has begun runs to its end, and the
///     caller gets its answer after that. So around code that blocks, the limit is no promise about time.
///   - A task that gives its result in spite of the limit gives it to the caller, and a task that fails in spite of it
///     throws its own failure. A limit beyond the end of the clock is no limit.
///   - Only its own limit makes it throw jumper::DeadlineExceeded. When something outside ends the work first, it
///     throws jumper::Cancelled: a stop, a client that went away, or a nearer limit around it. So `catch (const
///     jumper::DeadlineExceeded&)` never hides a stop. A limit that the task sets inside itself is another matter: its
///     jumper::DeadlineExceeded passes through here like any error of the task.
///   - Around `jumper::all`, a limit that cuts off one task loses the answers of the others too. To keep those that
///     came in time, give each task its own limit:
///
///     jumper::Task<std::optional<Quote>> in_time(jumper::Task<Quote> quote) {
///         try {
///             co_return co_await jumper::with_timeout(std::chrono::milliseconds{800}, std::move(quote));
///         } catch (const jumper::DeadlineExceeded&) { co_return std::nullopt; }
///     }
///     auto [here, there] = co_await jumper::all(in_time(near.quote(sku)), in_time(far.quote(sku)));
template <class T> Task<T> with_timeout(std::chrono::nanoseconds limit, Task<T> task) { return detail::within(limit, std::move(task)); }

// Not offered: a call for a pool where a task is wanted. Each of these fails with the sentence of `jumper::blocking`.
template <class... A>
    requires(detail::is_pool_call<std::remove_cvref_t<A>> || ...)
Task<> all(A&&... tasks) {
    (detail::refuse_pool_call(tasks), ...);
    detail::used_up();
}
template <class... A>
    requires(detail::is_pool_call<std::remove_cvref_t<A>> || ...)
Task<> first(A&&... tasks) {
    (detail::refuse_pool_call(tasks), ...);
    detail::used_up();
}
template <class R> Task<R> with(Context, detail::pool_call<R>&& call) { return Task<R>(std::move(call)); }
template <class R> Task<R> with_timeout(std::chrono::nanoseconds, detail::pool_call<R>&& call) { return Task<R>(std::move(call)); }

/// One value that comes from outside a task, once: from the callback of another library, from a thread of your own, or
/// from another task. `complete` hands it over, and `wait` awaits it. A `Completion<>` carries no value: it is a signal.
///
///     jumper::Task<Reply> fetch(Client* client, std::string url) {
///         jumper::Completion<Reply> reply;
///         client->get(url, [reply](Reply got) { reply.complete(std::move(got)); });     // the callback holds a copy
///         co_return co_await reply.wait();
///     }
///
/// A Completion is a handle. Its copies share one value, which lives as long as any copy and any wait. A move is a
/// copy, so a handle that was moved from still works. A callback that comes late does no harm: it completes what nobody
/// awaits, and the value goes with the last copy. `complete` is safe from any thread, also after the application is gone.
/// It is not safe in a signal handler. Many threads may call `complete` and `wait` on one handle at the same time.
/// Assigning to a handle or destroying it is for one thread, like a `std::shared_ptr`.
///   - Before the wait: a completion stays complete, and a wait that begins later ends at once.
///   - Once: it cannot be reset. For the next event, make a new Completion. A loop that waits again for one that is
///     complete never waits, and spins.
///   - Many waits: each gets the value, as a copy. So one signal ends the wait of many tasks.
///   - Twice: the first `complete` counts. A later one changes nothing, and returns false.
///   - After a cancellation: the wait ended with jumper::Cancelled, and a later `complete` only keeps the value. To
///     make the other library give up, catch jumper::Cancelled around the wait, tell the library, and end with `throw;`.
///   - Never: the wait ends when its work is asked to end, and not before. `jumper::with_timeout` gives it a limit.
///   - No failure: it carries a value. Give a `jumper::Result<T>`, or a value that says what went wrong.
///   - Memory: a wait that has ended leaves nothing behind. So every request of a server may await one long-lived signal.
/// The task that waits goes on on its own event loop and under its own context, never inside `complete`.
///
/// A C library that takes a `void*` and calls back exactly once gets `new jumper::Completion<T>(completion)`, and its
/// callback deletes that copy. When it may call twice, or never, that is a double delete or a leak. Then give it a
/// number, and keep the completions under their numbers in a table that lives as long as the library can call: the
/// callback completes and erases what it finds, and so does the code that gives up.
/// The number protects only the completion. A text or a buffer that the library uses after the call has returned may
/// not live in the task, which can end first. Keep it alive until the library is done with it, also after giving up.
///
/// A signal for many tasks ends their waits for more work at a stop, while work in flight finishes:
///
///     if (co_await jumper::first(stop_began_.wait(), connection->readable()) == 0) co_return;    // a connection between two requests
///     void stop(std::chrono::milliseconds limit) { stop_began_.complete(); connections_.stop(limit - reserve); }
template <class T = void> class Completion {
    static_assert(std::is_void_v<T> || std::is_copy_constructible_v<T>,
                  "jumper: every wait of a jumper::Completion gets the value, so the value is copied. Hold a std::shared_ptr for a value that cannot be copied");

public:
    Completion() = default;
    Completion(const Completion&) = default; // No move is declared, so a move is this copy.
    Completion& operator=(const Completion&) = default;

    /// True: this call completed it, and every wait ends. It throws only what moving the value throws, and then nothing
    /// is completed.
    bool complete() const
        requires std::is_void_v<T>
    {
        return put(std::monostate{});
    }
    template <class V = T>
        requires(!std::is_void_v<T>)
    bool complete(std::type_identity_t<V> value) const {
        return put(std::move(value));
    }
    /// Ends with the value, or with jumper::Cancelled when the work was asked to end first.
    Task<T> wait() const { return wait_for(state_); }

private:
    struct state final : detail::completion_base {
        std::optional<detail::kept<T>> value;
    };
    bool put(detail::kept<T> value) const {
        return state_->complete(&value, [](detail::completion_base& into, void* from) { static_cast<state&>(into).value.emplace(std::move(*static_cast<detail::kept<T>*>(from))); });
    }
    static Task<T> wait_for(std::shared_ptr<state> from) {
        co_await from->completed();
        if constexpr (!std::is_void_v<T>) co_return *from->value;
    }
    std::shared_ptr<state> state_ = std::make_shared<state>();
};

namespace starters {
/// The async starter: `jumper::EventLoops`, with its event loops and pools. List it in `main`. The loops start when
/// `jumper::EventLoops` is built, and they end when it is destroyed: after every component that needs it is gone. So a
/// `jumper::TaskScope` can end its tasks in a stop function and in its destructor alike.
inline constexpr Starter async{"async", detail::async_parts};
} // namespace starters

namespace codes {
/// A plain wait on an event loop: `EventLoops::wait`, `TaskScope::stop` or a new `jumper::TaskScope` inside an awaiting
/// function, where it would hold up every task of that loop. Details: `call`, and `work` (the name of the work).
inline constexpr Code blocks_a_loop{"JUMPER-ASYNC-0001"};
/// Something would wait for itself: `EventLoops::wait`, `TaskScope::stop` or a new `jumper::TaskScope` inside
/// `jumper::blocking`, `TaskScope::stop` in work of that scope, or `jumper::plain_handler` in work that a thread of the
/// plain pool waits for. Details: `call`, and `work`.
inline constexpr Code pool_waits_for_itself{"JUMPER-ASYNC-0002"};
/// One step of a task held up its event loop (CTX-06). Logged as a warning, once for each step.
/// Details: `work`, and `blocked_for`.
inline constexpr Code loop_blocked{"JUMPER-ASYNC-0003"};
/// A task ended with an exception that nobody receives: a task of a jumper::TaskScope, or a task in `jumper::all` or
/// `jumper::first` whose failure is not the one that is thrown. Logged as an error.
/// Details: `said` (the text of the exception), and `work`.
inline constexpr Code task_failed{"JUMPER-ASYNC-0004"};
/// A jumper::TaskScope was destroyed while its tasks still ran, and it ended them without a time limit. Logged as a
/// warning, before it waits. The fix: name a stop function that calls `TaskScope::stop`. After a failed start this is
/// expected. Details: `tasks` (how many), and `work` (the names that the tasks gave their work with `jumper::with`).
inline constexpr Code scope_not_stopped{"JUMPER-ASYNC-0005"};
/// A pool has no thread and no place in its queue left. Details: `pool` (`blocking` or `plain`), `threads`, `queue`,
/// and `work`.
inline constexpr Code pool_full{"JUMPER-ASYNC-0006"};
/// A task was awaited, waited for or started a second time, or after it was moved from. A task runs once: call the
/// awaiting function again for a new one.
inline constexpr Code task_used_up{"JUMPER-ASYNC-0007"};
} // namespace codes

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <jumper/async/detail/functions.hpp> // The bodies behind the functions above. At the end, because they need jumper::Task.
