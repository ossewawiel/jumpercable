// expect: An awaiting function is not stopped here: a stop function ends its jumper::TaskScope
#include <jumper/async/async.hpp>

class Poller {
public:
    jumper::Task<> stop();
};

void polling(jumper::Registry& app) {
    app.add<Poller>().on_stop(&Poller::stop); // wrong
}
