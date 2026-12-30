// A program that the framework runs. Its argument --test.mode=... says how it behaves.
#include <jumper/app/app.hpp>

#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <thread>

struct Mode {
    std::string mode = "good";
};
constexpr auto describe(jumper::type<Mode>) { return jumper::fields(jumper::field<&Mode::mode>()); }

struct Worker {
    Worker(const Mode& mode, jumper::Logger& log) : mode_(mode.mode), log_(log) {}
    void start() {
        if (mode_ == "slow-start") std::this_thread::sleep_for(std::chrono::seconds{1});
        if (mode_ == "bad-start") throw std::runtime_error("no luck");
        log_.info("ready for {mode}", mode_);
    }
    void stop() {
        log_.info("stopping");
        while (mode_ == "stuck") std::this_thread::sleep_for(std::chrono::milliseconds{10});
    }
    ~Worker() { log_.info("worker gone"); }
    std::string mode_;
    jumper::Logger& log_;
};

void work(jumper::Registry& app) {
    app.settings<Mode>("test");
    app.add<Worker>(jumper::deps<Mode, jumper::Logger>{}).on_start(&Worker::start).on_stop(&Worker::stop);
}

struct Static {
    ~Static() { std::puts("static objects destroyed"); }
} left;

int main(int argc, char** argv) { return jumper::run(argc, argv, work); }
