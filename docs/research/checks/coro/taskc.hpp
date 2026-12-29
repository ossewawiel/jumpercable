#pragma once
#include <coroutine>
#include <exception>
#include <optional>
#include <utility>
template<class T> struct [[nodiscard]] [[clang::coro_return_type]] [[clang::coro_lifetimebound]] task { struct promise_type { std::optional<T> v; std::exception_ptr e; std::coroutine_handle<> k{std::noop_coroutine()};
    task get_return_object(){ return task{std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() noexcept { return {}; }
    struct fin { bool await_ready() noexcept {return false;} std::coroutine_handle<> await_suspend(std::coroutine_handle<promise_type> h) noexcept { return h.promise().k; } void await_resume() noexcept {} };
    fin final_suspend() noexcept { return {}; }
    void return_value(T x){ v=std::move(x);} void unhandled_exception(){ e=std::current_exception(); } };
  std::coroutine_handle<promise_type> h; explicit task(std::coroutine_handle<promise_type> h):h(h){} task(task&& o) noexcept:h(std::exchange(o.h,{})){} ~task(){ if(h) h.destroy(); }
  bool await_ready() const noexcept {return false;} std::coroutine_handle<> await_suspend(std::coroutine_handle<> k) noexcept { h.promise().k=k; return h; }
  T await_resume(){ if(h.promise().e) std::rethrow_exception(h.promise().e); return std::move(*h.promise().v); }
  T sync(){ h.resume(); return await_resume(); } };
