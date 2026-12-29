// expect: For the same reason an awaiting member function is not const
#include <jumper/async/async.hpp>

jumper::Task<> ship(int order);

class Orders {
public:
    jumper::Task<> handle(int order) const { co_await ship(order + first_); } // wrong

private:
    int first_ = 1;
};
