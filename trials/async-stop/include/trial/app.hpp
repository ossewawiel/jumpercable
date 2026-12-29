// Trial 6. The smallest application that the tests need: it reads the rows of the real `jumper/container/container.hpp`,
// builds the components, and stops them as D-43 says. Not the library: nothing may build on it.
#pragma once

#include <jumper/async/async.hpp>

#include <chrono>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace trial {

// What `jumper.async.*` and `jumper.stop.timeout` would set.
struct Options {
    std::size_t loops = 2;
    std::size_t blocking_threads = 2;
    std::size_t blocking_queue = 4;
    std::size_t plain_threads = 2;
    std::size_t plain_queue = 2;
    std::chrono::milliseconds blocked_after{100};
    std::chrono::milliseconds stop_timeout{8000};
};

// Stands in for jumper::Events: delivers to the listeners of `.listens<E>(...)` until the stop functions have run.
class Events {
public:
    template <class E> void publish(const E& event) { deliver(&jumper::detail::identity<E>, &event); }
    void open(std::function<void(jumper::detail::type_id, const void*)> to);
    void close();

private:
    void deliver(jumper::detail::type_id type, const void* event);
    std::mutex mutex_;
    std::function<void(jumper::detail::type_id, const void*)> to_;
};

// The event loops and the pools of one application: what stands behind jumper::EventLoops.
class Engine {
public:
    Engine(jumper::Clock& clock, Options& options);
    ~Engine();
    void stop();
    jumper::detail::loops_state& state() noexcept { return *state_; }

private:
    std::unique_ptr<jumper::detail::loops_state> state_;
};

std::shared_ptr<jumper::Clock> real_clock(); // The clock that every application has, when no test replaced it.

// A component that the stop left alive, and why: `stuck`, `needed by <component>` or `not called`.
struct Kept {
    std::string component;
    std::string why;
};

class App {
public:
    App(std::initializer_list<jumper::detail::listed> parts, Options options = {});
    ~App(); // Stops, when nobody did.
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    template <class I, class T> void replace(T& object) { replace_with(&jumper::detail::identity<I>, static_cast<I*>(&object)); }
    void start();
    // The stop of D-43 in small: stop functions in reverse order on a thread of their own, each with its limit, and all
    // within `stop_timeout`. Then every component that may go is destroyed. Empty: all of them.
    std::vector<Kept> stop();
    template <class T> T& component() { return *static_cast<T*>(find(&jumper::detail::identity<T>)); }
    // Only for the tests: after the test has let the stuck work go, waits for the stop functions that were left behind,
    // and destroys what was kept. A real program ends here instead.
    void release_kept();

private:
    struct State;
    void replace_with(jumper::detail::type_id type, void* object);
    void* find(jumper::detail::type_id type);
    std::unique_ptr<State> state_;
};

// The log of the trial: one line for each report, with its code first.
void note(std::string line);
std::vector<std::string> notes();
bool noted(const std::string& words);
long waits_in_completions(); // How many waits all completions hold. For the test of "a wait that has ended leaves nothing behind".

} // namespace trial
