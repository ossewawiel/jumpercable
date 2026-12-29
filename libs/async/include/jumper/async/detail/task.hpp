// jumper-async, a part that only the library needs: how a task is built, and what the declarations of
// <jumper/async/async.hpp> stand on. Include that header, and read it: nothing here is for a program to name.
#pragma once

#include <jumper/base/context.hpp>
#include <jumper/base/type.hpp>
#include <jumper/container/container.hpp>

#include <array>
#include <chrono>
#include <coroutine>
#include <cstddef>
#include <exception>
#include <functional>
#include <initializer_list>
#include <optional>
#include <span>
#include <string_view>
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

template <class T = void> class Task; // In <jumper/async/async.hpp>.

namespace detail {

struct loops_state; // The event loops and the pools. Only the library sees inside.
struct scope_state;
struct completion_state;
template <class R> class pool_call;
[[noreturn]] void used_up(); // Throws JUMPER-ASYNC-0007.

// ---- What the compiler shows of an awaiting function: its parameters, and before them the object of a member function
// or of a lambda. The checks below read those types.

// True for the class of a lambda: the last part of its name starts with `<lambda` or `(lambda`, as each compiler writes
// it. A class inside a lambda is no lambda, and neither is a class with a lambda among the arguments of its template.
constexpr bool names_a_lambda(std::string_view name) noexcept {
    std::size_t last = 0; // Where the last part begins: after the last `::` outside every bracket.
    int depth = 0;
    for (std::size_t at = 0; at < name.size(); ++at) {
        if (name[at] == '<' || name[at] == '(') ++depth;
        if (name[at] == '>' || name[at] == ')') --depth;
        if (depth == 0 && name.substr(at, 2) == "::") last = at + 2;
    }
    return name.substr(last, 7) == "<lambda" || name.substr(last, 7) == "(lambda";
}
template <class P> inline constexpr bool is_lambda_object = std::is_lvalue_reference_v<P> && names_a_lambda(type_name<std::remove_cvref_t<P>>());
// A view points into something that it does not own. A list of views is as bad: std::vector<std::string_view>.
// A task may give a view, so a Task of one is no view. A pointer is not seen.
template <class P> inline constexpr bool is_view = false;
template <template <class...> class C, class... A> inline constexpr bool is_view<C<A...>> = (is_view<A> || ...);
template <class C, class X> inline constexpr bool is_view<std::basic_string_view<C, X>> = true;
template <class E, std::size_t N> inline constexpr bool is_view<std::span<E, N>> = true;
template <class E> inline constexpr bool is_view<std::initializer_list<E>> = true;
template <class E, std::size_t N> inline constexpr bool is_view<std::array<E, N>> = is_view<E>;
template <class X> inline constexpr bool is_view<std::reference_wrapper<const X>> = true;
template <class T> inline constexpr bool is_view<Task<T>> = false;
// A const reference and an rvalue reference bind to a temporary, and a view points into one.
template <class P>
inline constexpr bool can_dangle = std::is_rvalue_reference_v<P> || (std::is_lvalue_reference_v<P> && std::is_const_v<std::remove_reference_t<P>>) ||
                                   is_view<std::remove_cvref_t<P>>;
// The object of a lambda arrives as a const reference, and that is no fault of the user.
template <class... P> inline constexpr bool any_can_dangle = false;
template <class First, class... Rest> inline constexpr bool any_can_dangle<First, Rest...> = (!is_lambda_object<First> && can_dangle<First>) || (can_dangle<Rest> || ...);
// A capture lives in the lambda, and the lambda can be gone while the task waits. Inside its own body a lambda is not a
// complete class yet, so this is asked later, from a function.
template <class... P> struct first_of {
    using type = void;
};
template <class First, class... Rest> struct first_of<First, Rest...> {
    using type = First;
};
template <class... P> constexpr bool object_has_captures() noexcept {
    using First = typename first_of<P...>::type;
    if constexpr (is_lambda_object<First>) return !std::is_empty_v<std::remove_cvref_t<First>>;
    else return false;
}

// ---- The part of a task that the library sees.

struct own_wait {}; // A base class of the waits that the library itself writes.

template <class T> struct task_promise;

struct task_base {
    std::coroutine_handle<> self;
    task_base* continuation = nullptr; // Who awaits this task. Debugger scripts look for this name.
    Context context;                   // Empty until the task starts: then it is the context of whoever awaits it.
    bool own_context = false;          // `with` or `with_timeout` gave it one, so it takes none from whoever awaits it.
    void* home = nullptr;              // The event loop that runs every step of this task.
    void (*ended)(task_base& task, void* owner) noexcept = nullptr; // For a task that no task awaits.
    void* owner = nullptr;

    std::suspend_always initial_suspend() const noexcept { return {}; }
    struct last_step {
        bool await_ready() const noexcept { return false; }
        template <class P> void await_suspend(std::coroutine_handle<P> ended) const noexcept { finished(ended.promise()); }
        void await_resume() const noexcept {}
    };
    last_step final_suspend() const noexcept { return {}; }

    template <class T> struct child_wait {
        Task<T> child; // Held until the wait is over. The task that the user named is empty from here on.
        bool await_ready() const noexcept { return false; }
        template <class P> void await_suspend(std::coroutine_handle<P> parent) noexcept { start_child(child.promise(), parent.promise()); }
        T await_resume() { return child.promise().take(); }
    };
    template <class T> child_wait<T> await_transform(Task<T>&& task) {
        static_cast<void>(task.promise()); // Throws when the task is used up.
        wait_begins();
        return child_wait<T>{std::move(task)};
    }
    template <class T> child_wait<T> await_transform(Task<T>& task) {
        static_assert(never<T>, "jumper: a task is awaited once, and then it is used up. Write co_await std::move(task), and call the awaiting function "
                                "again for a second try");
        return child_wait<T>{std::move(task)};
    }
    template <class R> child_wait<R> await_transform(pool_call<R>&& call) { return await_transform(std::move(call).task()); }
    template <class A> decltype(auto) await_transform(A&& other) noexcept {
        static_assert(std::is_base_of_v<own_wait, std::remove_cvref_t<A>>,
                      "jumper: an awaiting function awaits only what jumper gives: another jumper::Task, jumper::sleep_for, jumper::blocking, jumper::all and "
                      "the like. Wrap a call that blocks in jumper::blocking, and a callback of another library in a jumper::Completion");
        return std::forward<A>(other);
    }

    void wait_begins() const;                                               // Throws jumper::Cancelled when the work was asked to end.
    static void start_child(task_base& child, task_base& parent) noexcept; // The child takes the parent's context and loop, and runs next.
    static void finished(task_base& task) noexcept;                        // Wakes whoever waits. The task may be gone when this returns.
};

template <class T> struct task_promise : task_base {
    std::variant<std::monostate, T, std::exception_ptr> result;
    template <class U = T> void return_value(U&& value) { result.template emplace<1>(std::forward<U>(value)); }
    void unhandled_exception() noexcept { result.template emplace<2>(std::current_exception()); }
    T take() {
        if (result.index() == 2) std::rethrow_exception(std::get<2>(std::move(result)));
        return std::get<1>(std::move(result));
    }
};
template <> struct task_promise<void> : task_base {
    std::exception_ptr failure;
    void return_void() const noexcept {}
    void unhandled_exception() noexcept { failure = std::current_exception(); }
    void take() {
        if (failure) std::rethrow_exception(std::exchange(failure, nullptr));
    }
};

// One for each awaiting function. P is what the function takes, so the checks fail in the line of that function.
template <class T, class... P> struct checked_promise final : task_promise<T> {
    static_assert(!any_can_dangle<P...>,
                  "jumper: an awaiting function takes its parameters by value, because a const reference, an rvalue reference, a view, a std::initializer_list "
                  "or a list of views can outlive what it points at while the task waits. Write Order order, not const Order& order, and std::vector<std::string>, "
                  "not std::vector<std::string_view>. For the same reason an awaiting member function is not const");
    Task<T> get_return_object() noexcept {
        static_assert(!object_has_captures<P...>(), "jumper: an awaiting lambda captures nothing, because its captures die with the lambda while the task still "
                                                    "waits. Pass what it needs as parameters, or write a member function");
        this->self = std::coroutine_handle<checked_promise>::from_promise(*this);
        return Task<T>(*this);
    }
};


Context context_inside(const Context& wanted);                    // The identity, the trace and the name of `wanted`, with the time limit and the cancellation of here.
void run_under(task_base& task, const Context& context) noexcept; // The task runs under `context`, which outlives it.

// A time limit that starts now, on the clock of the application. `context()` is the context of here with that limit.
class time_limit {
public:
    explicit time_limit(std::chrono::nanoseconds limit);
    ~time_limit();
    time_limit(const time_limit&) = delete;
    time_limit& operator=(const time_limit&) = delete;
    const Context& context() const noexcept { return context_; }
    void throw_if_over() const; // jumper::DeadlineExceeded, when this limit ended the work and nothing outside it did.

private:
    struct state;
    state* state_;
    Context context_;
};

enum class pool_kind : unsigned char { blocking, plain };
// Runs `call(argument)` on a thread of the pool, under the context of the task that awaits. `call` throws nothing.
Task<> on_pool(pool_kind pool, void (*call)(void* argument) noexcept, void* argument);

enum class together_kind : unsigned char { all, first };
// Runs the children at the same time, on the event loop of the task that awaits, and ends after all of them have ended.
// all: the first failure asks the others to end, and is thrown. first: the first end asks the others to end.
// A failure that is not thrown is logged with JUMPER-ASYNC-0004.
Task<> together(together_kind kind, std::vector<Task<>> children);

template <class T> using kept = std::conditional_t<std::is_void_v<T>, std::monostate, T>; // What stands for the result of a task that gives nothing.
template <class F, class = void> struct made {
    using type = void;
};
template <class F> struct made<F, std::void_t<std::invoke_result_t<F&>>> {
    using type = std::decay_t<std::invoke_result_t<F&>>;
};
template <class F> using made_by = typename made<F>::type;
template <class F> inline constexpr bool is_plain_code = std::is_invocable_v<F&> && !std::is_base_of_v<task_mark, made_by<F>>;

// What `jumper::blocking` gives: a wait, and no task.
template <class R> class [[nodiscard("jumper: a call for a pool does nothing until it is awaited. Write co_await before it")]] pool_call {
public:
    explicit pool_call(Task<R> task) noexcept : task_(std::move(task)) {}
    pool_call(const pool_call&) = delete;
    pool_call& operator=(const pool_call&) = delete;
    Task<R> task() && noexcept { return std::move(task_); }

private:
    Task<R> task_;
};
template <class A> inline constexpr bool is_pool_call = false;
template <class R> inline constexpr bool is_pool_call<pool_call<R>> = true;

// What `first` gives. 0: every task gives nothing, so the place of the winner. 1: every task gives the same, so that
// value. 2: a variant, whose index is the place of the winner.
template <class... T>
inline constexpr int first_kind = (std::is_void_v<T> && ...) ? 0 : (std::is_same_v<T, typename first_of<T...>::type> && ...) ? 1 : 2;
template <class... T>
using first_gives =
    std::conditional_t<first_kind<T...> == 0, std::size_t, std::conditional_t<first_kind<T...> == 1, typename first_of<T...>::type, std::variant<kept<T>...>>>;

// Defined in <jumper/async/detail/functions.hpp>, after jumper::Task.
template <class F> pool_call<made_by<F>> call_on(pool_kind pool, F& function);
template <class A> void refuse_pool_call(const A&) noexcept;
template <class R> void refuse_pool_call(const pool_call<R>& call);
template <class... T> Task<std::tuple<kept<T>...>> all_values(Task<T>... tasks);
template <class... T> Task<> all_nothing(Task<T>... tasks);
template <class T> Task<std::vector<T>> all_listed(std::vector<Task<T>> tasks);
template <class... T> Task<first_gives<T...>> first_ended(Task<T>... tasks);
template <class T> Task<T> under(Context context, Task<T> task);
template <class T> Task<T> within(std::chrono::nanoseconds limit, Task<T> task);

// What every jumper::Completion has, whatever it carries.
class completion_base {
public:
    completion_base();
    ~completion_base();
    completion_base(const completion_base&) = delete;
    completion_base& operator=(const completion_base&) = delete;
    // The first call runs `store(*this, value)`, and then wakes every wait. A later call does nothing, and returns false.
    // When `store` throws, nothing is completed.
    bool complete(void* value, void (*store)(completion_base& into, void* value));
    Task<> completed(); // Ends when it is complete, also when that was before. A wait that ends leaves nothing behind.

private:
    completion_state* state_;
};

void async_parts(StarterRegistry& starter);

} // namespace detail

} // namespace jumper

template <class T, class... P> struct std::coroutine_traits<jumper::Task<T>, P...> {
    using promise_type = jumper::detail::checked_promise<T, P...>;
};

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
