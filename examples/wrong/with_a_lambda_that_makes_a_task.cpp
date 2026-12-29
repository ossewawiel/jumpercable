// expect: jumper: this lambda only makes the task under the new context
#include <jumper/async/async.hpp>

jumper::Task<> ship(int order);

jumper::Task<> handle(int order) {
    const jumper::Context ann = jumper::Context::current().with_identity(jumper::Identity{"ann"});
    co_await jumper::with(ann, [order] { return ship(order); }); // wrong
}
