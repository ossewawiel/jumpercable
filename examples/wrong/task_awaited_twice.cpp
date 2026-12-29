// expect: jumper: a task is awaited once
#include <jumper/async/async.hpp>

jumper::Task<int> count();

jumper::Task<int> twice() {
    jumper::Task<int> counting = count();
    const int first = co_await counting; // wrong
    co_return first;
}
