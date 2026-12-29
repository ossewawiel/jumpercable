// expect: jumper: a stop function takes no parameter, or the time that it has, and returns nothing
#include <jumper/container/container.hpp>

class Poller {
public:
    void stop(bool at_once);
};

void polling(jumper::Registry& app) {
    app.add<Poller>().on_stop(&Poller::stop); // wrong
}
