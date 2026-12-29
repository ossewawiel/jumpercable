// jumper-async, a part that only the library needs: what stands behind `blocking`, `all`, `first`, `with` and
// `with_timeout`. <jumper/async/async.hpp> includes this header at its end. Nothing here is for a program to name.
#pragma once

#include <jumper/async/async.hpp>

#include <chrono>
#include <cstddef>
#include <exception>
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

namespace detail {

template <class F> Task<made_by<F>> run_on_pool(pool_kind pool, F function) {
    using R = made_by<F>;
    struct call {
        F* function;
        std::variant<std::monostate, kept<R>, std::exception_ptr> out;
    } one{&function, {}};
    co_await on_pool(
        pool,
        [](void* argument) noexcept {
            call& made = *static_cast<call*>(argument);
            try {
                if constexpr (std::is_void_v<R>) (*made.function)(), made.out.template emplace<1>();
                else made.out.template emplace<1>((*made.function)());
            } catch (...) { made.out.template emplace<2>(std::current_exception()); }
        },
        &one);
    if (one.out.index() == 2) std::rethrow_exception(std::get<2>(std::move(one.out)));
    if constexpr (!std::is_void_v<R>) co_return std::get<1>(std::move(one.out));
}
template <class F> pool_call<made_by<F>> call_on(pool_kind pool, F& function) {
    if constexpr (is_plain_code<F>) return pool_call<made_by<F>>(run_on_pool(pool, std::move(function)));
    else used_up(); // Never runs: the caller's sentence stopped the compiler.
}
// For the overloads that refuse a call for a pool where a task is wanted. The sentence is the one of Task's constructor.
template <class A> void refuse_pool_call(const A&) noexcept {}
template <class R> void refuse_pool_call(const pool_call<R>& call) { const Task<R> refused(std::move(const_cast<pool_call<R>&>(call))); }

// Awaits `task`, and hands what it gives to `keep`: std::monostate from a task that gives nothing.
template <class T, class F> Task<> then(Task<T> task, F keep) {
    if constexpr (std::is_void_v<T>) {
        co_await std::move(task);
        keep(std::monostate{});
    } else keep(co_await std::move(task));
}
template <class O> struct put { // Writes the result of one task of `all` into its place.
    O* into;
    template <class V> void operator()(V&& value) const { into->emplace(std::forward<V>(value)); }
};
template <class O> inline constexpr bool is_view<put<O>> = false; // It lives as long as `all` waits, and `all` joins.

template <int Kind, class Gives, std::size_t Place> struct winner { // Keeps what the first task to end gives.
    std::optional<Gives>* out;
    template <class V> void operator()([[maybe_unused]] V&& value) const {
        if (out->has_value()) return;
        if constexpr (Kind == 0) out->emplace(Place);
        else if constexpr (Kind == 1) out->emplace(std::forward<V>(value));
        else out->emplace(std::in_place_index<Place>, std::forward<V>(value));
    }
};
template <int Kind, class Gives, class... T, std::size_t... Place>
std::vector<Task<>> racers(std::optional<Gives>* out, std::index_sequence<Place...>, Task<T>&... tasks) {
    std::vector<Task<>> children;
    children.reserve(sizeof...(T));
    (children.push_back(then(std::move(tasks), winner<Kind, Gives, Place>{out})), ...);
    return children;
}

template <class... T> Task<std::tuple<kept<T>...>> all_values(Task<T>... tasks) {
    std::tuple<std::optional<kept<T>>...> out;
    std::vector<Task<>> children;
    children.reserve(sizeof...(T));
    std::apply([&](auto&... one) { (children.push_back(then(std::move(tasks), put<std::optional<kept<T>>>{&one})), ...); }, out);
    co_await together(together_kind::all, std::move(children));
    co_return std::apply([](auto&... one) { return std::tuple<kept<T>...>(std::move(*one)...); }, out);
}
template <class... T> Task<> all_nothing(Task<T>... tasks) {
    std::vector<Task<>> children;
    children.reserve(sizeof...(T));
    (children.push_back(std::move(tasks)), ...);
    co_await together(together_kind::all, std::move(children));
}
template <class T> Task<std::vector<T>> all_listed(std::vector<Task<T>> tasks) {
    std::vector<std::optional<T>> out(tasks.size());
    std::vector<Task<>> children;
    children.reserve(tasks.size());
    for (std::size_t at = 0; at < tasks.size(); ++at) children.push_back(then(std::move(tasks[at]), put<std::optional<T>>{&out[at]}));
    co_await together(together_kind::all, std::move(children));
    std::vector<T> values;
    values.reserve(out.size());
    for (std::optional<T>& one : out) values.push_back(std::move(*one));
    co_return values;
}
template <class... T> Task<first_gives<T...>> first_ended(Task<T>... tasks) {
    std::optional<first_gives<T...>> out;
    co_await together(together_kind::first, racers<first_kind<T...>>(&out, std::index_sequence_for<T...>{}, tasks...));
    co_return std::move(*out);
}
template <class T> Task<T> under(Context context, Task<T> task) {
    const Context inner = context_inside(context);
    run_under(task.promise(), inner);
    co_return co_await std::move(task);
}
template <class T> Task<T> within(std::chrono::nanoseconds limit, Task<T> task) {
    const time_limit within_it(limit);
    run_under(task.promise(), within_it.context());
    try {
        co_return co_await std::move(task);
    } catch (const Cancelled&) {
        within_it.throw_if_over();
        throw;
    }
}

} // namespace detail

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
