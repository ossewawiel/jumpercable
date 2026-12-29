// Task: start and stop in order (APP-01, APP-02, APP-03, CTR-06, CTR-07).
//
// A component with work of its own names a start function and a stop function. No base class is needed.
// The application is ready only after every start function has returned. A stop runs the phases backwards, so the
// poller stops before the store that it uses closes.
#include "shop/shop.hpp"

#include <jumper/jumper.hpp>

#include <chrono>
#include <iostream>

class Catalogue {
public:
    explicit Catalogue(shop::Store& store) : store_(store) {}
    void load() { static_cast<void>(store_.find(1)); } // A startup task. If it throws, the application does not start.

private:
    shop::Store& store_;
};

class Poller {
public:
    explicit Poller(shop::Store& store) : store_(store) {}
    void start(); // starts a thread
    void stop();  // stops the thread and waits for it

private:
    shop::Store& store_;
};

class Journal {
public:
    void readiness(const jumper::ReadinessChanged& change) {
        std::cout << (change.state == jumper::Readiness::accepting_traffic ? "ready" : "not ready") << std::endl;
    }
};

void shop_parts(jumper::Registry& app) {
    app.add<shop::MemoryStore>().as<shop::Store>();
    app.add<Catalogue>(jumper::deps<shop::Store>{}).on_start(&Catalogue::load);
    app.add<Poller>(jumper::deps<shop::Store>{}).phase(jumper::Phase::serving).on_start(&Poller::start).on_stop(&Poller::stop, std::chrono::seconds{2});
    app.add<Journal>().listens<jumper::ReadinessChanged>(&Journal::readiness);
}

// Start: the components are built in the order of their needs. Then Catalogue::load runs (phase application), then
// Poller::start (phase serving), then the journal prints "ready".
// Stop, on SIGTERM or Ctrl+C: the journal prints "not ready", Poller::stop runs, and the components are destroyed in
// reverse order. Poller::stop gets at most 2 seconds, and all stop functions together get jumper.stop.timeout (8s).
// A stop function that does not return in time is left behind, and the program reports it by name and ends with status 1.
int main(int argc, char** argv) { return jumper::run(argc, argv, shop_parts); }
