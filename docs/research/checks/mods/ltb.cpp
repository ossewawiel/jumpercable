#include "../coro/task.hpp"
#include <string>
template<class T> struct [[clang::coro_return_type]] [[clang::coro_lifetimebound]] ctask : task<T> { struct promise_type : task<T>::promise_type { ctask get_return_object(){ return ctask{task<T>{std::coroutine_handle<typename task<T>::promise_type>::from_address(std::coroutine_handle<promise_type>::from_promise(*this).address())}}; } }; };
ctask<int> len(const std::string& s){ co_return (int)s.size(); }
ctask<int> make(){ return len(std::string(100,'x')); }
