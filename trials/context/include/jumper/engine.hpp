// Trial 4. The loops, the two pools and the watch on blocked loops. Stands in for the server. C++20.
#pragma once
#include <jumper/task.hpp>

#include <string_view>

namespace jumper {
struct Options {
    unsigned loops = 2;
    unsigned handlers = 8; // Threads for plain requests and parallel(). They may wait for a loop or a blocker.
    unsigned blockers = 4; // Threads for blocking(). They wait for nothing of ours.
    std::size_t queue = 10'000; // In front of each pool.
    std::chrono::milliseconds stall{100};
    std::function<void(std::string_view route, std::chrono::milliseconds)> stalled = {}; // Called on the watch thread.
};
struct Arrival {
    std::string route;
    std::optional<Identity> identity = {};
    Trace trace = {};
    Clock::time_point deadline = Clock::time_point::max();
};
enum class Outcome { done, cancelled, late, failed };

namespace detail { struct Running; }

// Keeps an awaiting handler and everything it captured. std::function cannot: Clang refuses it for a task that has the lifetime
// attributes, because its call is neither a coroutine nor marked as a wrapper.
class Handler {
public:
    Handler() = default;
    template <class F>
        requires std::is_same_v<std::invoke_result_t<F&>, Task<>>
    Handler(F f) : held_(std::make_unique<Holds<F>>(std::move(f))) {}
    JUMPER_TASK_WRAPPER Task<> operator()() const { return held_->call(); }

private:
    struct Base {
        virtual ~Base() = default;
        JUMPER_TASK_WRAPPER virtual Task<> call() = 0;
    };
    template <class F> struct Holds final : Base {
        explicit Holds(F&& g) : f(std::move(g)) {}
        JUMPER_TASK_WRAPPER Task<> call() override { return f(); }
        F f;
    };
    std::unique_ptr<Base> held_;
};

class Request { // The server's side of one request.
public:
    void disconnect() const; // The client went away.
    Outcome wait() const;    // Returns after the handler, its children and its state are gone.

private:
    friend class Engine;
    explicit Request(std::shared_ptr<detail::Running> r) : running_(std::move(r)) {}
    std::shared_ptr<detail::Running> running_;
};

class Engine {
public:
    explicit Engine(Options = {});
    ~Engine(); // Cancels what still runs, and waits for it.
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // The engine keeps the handler until the request has ended, so a handler may be a lambda with captures.
    Request awaiting(Arrival, Handler handler);
    Request plain(Arrival, std::function<void()> handler); // Throws Overloaded.
    Loop& loop(unsigned n);

    struct Parts;

private:
    std::unique_ptr<Parts> parts_;
};
} // namespace jumper
