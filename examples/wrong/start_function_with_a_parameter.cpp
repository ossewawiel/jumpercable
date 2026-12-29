// expect: jumper: a start function takes no parameter and returns nothing
#include <jumper/container/container.hpp>

class Poller {
public:
    void start(int every_seconds);
};

void polling(jumper::Registry& app) {
    app.add<Poller>().on_start(&Poller::start); // wrong
}
