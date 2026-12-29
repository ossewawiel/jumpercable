// Task: do work in the background, and end it before the component goes (CTX-04, CTX-06, APP-02, APP-03).
//
// A component with work of its own owns a jumper::TaskScope. Its start function hands a task to the scope, and its stop
// function ends the scope. No task outlives its scope, so the work has ended before the component is destroyed.
// There is no other way to start work: a task that nobody awaits and no scope owns never runs.
#include "shop/shop.hpp"

#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>

#include <chrono>
#include <exception>

class Restocker {
public:
    Restocker(shop::Store& store, jumper::EventLoops& loops, jumper::Logger& log) : store_(store), log_(log), work_(loops) {}

    void start() { work_.start(run()); }
    void stop() { work_.stop(); } // asks the task to end, and returns when it has ended

private:
    // An awaiting function: it returns a jumper::Task and has co_await in it. It takes its parameters by value.
    jumper::Task<> run() {
        for (;;) {
            co_await jumper::sleep_for(std::chrono::minutes{5}); // a stop ends this wait at once, with jumper::Cancelled
            try {
                // The store blocks its thread, so the call runs on the blocking pool, and the event loop stays free.
                co_await jumper::blocking([this] { store_.save(shop::Order{0, "the warehouse", {{"sku-1", 10}}}); });
            } catch (const std::exception& failure) {
                // jumper::Cancelled is no std::exception, so a stop passes through here and ends the loop.
                log_.error("restocking failed: {}", failure);
            }
        }
    }

    shop::Store& store_;
    jumper::Logger& log_;
    jumper::TaskScope work_; // the last member: its destructor also ends the tasks, before the other members go
};

void restocking(jumper::Registry& app) {
    app.add<shop::MemoryStore>().as<shop::Store>();
    app.add<Restocker>(jumper::deps<shop::Store, jumper::EventLoops, jumper::Logger>{}).on_start(&Restocker::start).on_stop(&Restocker::stop);
}

// Stop, on SIGTERM or Ctrl+C: Restocker::stop asks the task to end. The task is inside sleep_for, which ends with
// jumper::Cancelled, and the task is gone. Then stop() returns, and only then is the Restocker destroyed.
// Had the task been inside the blocking call, stop() would wait for that call: nothing can interrupt it.
// A task that never ends keeps stop() waiting. Then the application reports the Restocker by name with
// JUMPER-APP-0003, keeps it and the store alive, and ends with status 1.
int main(int argc, char** argv) { return jumper::run(argc, argv, jumper::starters::async, restocking); }
