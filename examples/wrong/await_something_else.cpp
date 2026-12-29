// expect: jumper: an awaiting function awaits only what jumper gives
#include <jumper/async/async.hpp>

#include <coroutine>

jumper::Task<> handle() {
    co_await std::suspend_always{}; // wrong
}
