// Sketches for jumper-async, the request context and time (AG-01).
#include "shop/shop.hpp"

#include <jumper/app/app.hpp>
#include <jumper/async/async.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace async_sketches { // Each sketch has a namespace of its own, so that one file holds them all.

// What the sketches call. Each is an awaiting function of some client.
class Stock {
public:
    jumper::Task<int> count(std::string sku);
};
class Prices {
public:
    jumper::Task<long long> cents(std::string sku);
};
jumper::Task<> ship(shop::Order order);

// 1. A component with work of its own. The scope ends its tasks before the component goes (CTX-04).
namespace s01 {
class Poller {
public:
    Poller(shop::Store& store, jumper::EventLoops& loops) : store_(store), work_(loops) {}
    void start() { work_.start(poll()); }
    void stop() { work_.stop(); }

private:
    jumper::Task<> poll();
    shop::Store& store_;
    jumper::TaskScope work_;
};
void polling(jumper::Registry& app) {
    app.add<Poller>(jumper::deps<shop::Store, jumper::EventLoops>{}).on_start(&Poller::start).on_stop(&Poller::stop);
}
int main(int argc, char** argv) { return jumper::run(argc, argv, jumper::starters::async, polling); }
} // namespace s01

// 2. Wait, then go on. A stop, a client that went away and a time limit each end the wait with jumper::Cancelled.
namespace s02 {
jumper::Task<> remind(shop::Order order) {
    co_await jumper::sleep_for(std::chrono::hours{1});
    co_await ship(std::move(order));
}
} // namespace s02

// 3. Two calls together. Both have ended before the next line runs, so they may use what this function owns.
namespace s03 {
jumper::Task<long long> worth(Stock& stock, Prices& prices, std::string sku) {
    auto [count, cents] = co_await jumper::all(stock.count(sku), prices.cents(sku));
    co_return count * cents;
}
} // namespace s03

// 4. As many calls as there are lines, together. The results come in the order of the tasks.
namespace s04 {
jumper::Task<long long> total(Prices& prices, shop::Order order) {
    std::vector<jumper::Task<long long>> calls;
    for (const shop::Line& line : order.lines) calls.push_back(prices.cents(line.sku));
    long long sum = 0;
    for (const long long cents : co_await jumper::all(std::move(calls))) sum += cents;
    co_return sum;
}
} // namespace s04

// 5. The first answer wins. The other task is asked to end, and it has ended before `first` returns.
namespace s05 {
jumper::Task<long long> cents(Prices& near, Prices& far, std::string sku) {
    co_return co_await jumper::first(near.cents(sku), far.cents(sku));
}
} // namespace s05

// 6. A call that blocks, from an awaiting function: it runs on the blocking pool (CTX-06).
namespace s06 {
jumper::Task<std::optional<shop::Order>> find(shop::Store& store, long long id) {
    co_return co_await jumper::blocking([&store, id] { return store.find(id); });
}
} // namespace s06

// 7. Plain code calls an awaiting function. An event loop does the work, and this thread waits.
namespace s07 {
class Shelf {
public:
    Shelf(Stock& stock, jumper::EventLoops& loops) : stock_(stock), loops_(loops) {}
    bool has(const std::string& sku) { return loops_.wait(stock_.count(sku)) > 0; }

private:
    Stock& stock_;
    jumper::EventLoops& loops_;
};
} // namespace s07

// 8. A time limit for one call. Inside the limit the work is cancelled. Outside, the caller gets DeadlineExceeded.
namespace s08 {
jumper::Task<int> count_or_none(Stock& stock, std::string sku) {
    try {
        co_return co_await jumper::with_timeout(std::chrono::milliseconds{300}, stock.count(std::move(sku)));
    } catch (const jumper::DeadlineExceeded&) { co_return 0; }
}
// Two calls together, each with its own limit: an answer that came in time is kept when the other call is cut off.
// One limit around `jumper::all` would lose both.
jumper::Task<std::optional<long long>> in_time(jumper::Task<long long> cents) {
    try {
        co_return co_await jumper::with_timeout(std::chrono::milliseconds{800}, std::move(cents));
    } catch (const jumper::DeadlineExceeded&) { co_return std::nullopt; }
}
jumper::Task<long long> lowest(Prices& near, Prices& far, std::string sku) {
    auto [here, there] = co_await jumper::all(in_time(near.cents(sku)), in_time(far.cents(sku)));
    if (here && there) co_return std::min(*here, *there);
    co_return here ? *here : there.value_or(0);
}
} // namespace s08

// 9. Who asks, and for which trace. The same call in plain and in awaiting code (P-06). Outside a request it answers
// "nobody" and "no trace", and it never throws.
namespace s09 {
std::string buyer() {
    const jumper::Identity who = jumper::Context::current().identity();
    return who ? who.subject() : "a guest";
}
jumper::Task<std::string> buyer_later() {
    co_await jumper::sleep_for(std::chrono::seconds{1});
    co_return jumper::Context::current().identity().subject(); // the same after the wait, on any thread (CTX-01)
}
} // namespace s09

// 10. A client of your own passes on the time that is left (CTX-05). No limit: nothing. No time left: it throws.
namespace s10 {
void send(const std::string& text, std::optional<std::chrono::milliseconds> limit);
void send_in_time(const std::string& text) { send(text, jumper::Context::current().time_left()); }
} // namespace s10

// 11. A long computation asks now and then whether anybody still wants the answer.
namespace s11 {
long long sum(const std::vector<long long>& numbers) {
    long long all = 0;
    for (std::size_t at = 0; at < numbers.size(); ++at) {
        if (at % 4096 == 0) jumper::Context::current().check(); // throws jumper::Cancelled
        all += numbers[at];
    }
    return all;
}
} // namespace s11

// 12. Run the rest of a request as somebody, after a login. Plain, and awaiting.
namespace s12 {
void handle_as(const std::string& user, void (*rest)()) {
    jumper::with(jumper::Context::current().with_identity(jumper::Identity{user}), [rest] { rest(); });
}
jumper::Task<> handle_as_later(std::string user, shop::Order order) {
    co_await jumper::with(jumper::Context::current().with_identity(jumper::Identity{std::move(user)}), ship(std::move(order)));
}
} // namespace s12

// 13. A stop that lets the work finish. The stop function takes the time that it has, and keeps a part of it for the
// tasks that it must cut off (APP-03).
namespace s13 {
class Mailroom {
public:
    explicit Mailroom(jumper::EventLoops& loops) : letters_(loops) {}
    void send(shop::Order order) { letters_.start(ship(std::move(order))); }
    void stop(std::chrono::milliseconds limit) { letters_.stop(limit - std::chrono::milliseconds{500}); }

private:
    jumper::TaskScope letters_;
};
void mailing(jumper::Registry& app) { app.add<Mailroom>(jumper::deps<jumper::EventLoops>{}).on_stop(&Mailroom::stop, std::chrono::seconds{3}); }
} // namespace s13

// 14. A startup task that awaits. The start function is plain, and waits for it. The application is ready after it (APP-01).
namespace s14 {
class Catalogue {
public:
    Catalogue(Prices& prices, jumper::EventLoops& loops) : prices_(prices), loops_(loops) {}
    void load() { first_price_ = loops_.wait(prices_.cents("sku-1")); }

private:
    Prices& prices_;
    jumper::EventLoops& loops_;
    long long first_price_ = 0;
};
void catalogue(jumper::Registry& app) { app.add<Catalogue>(jumper::deps<Prices, jumper::EventLoops>{}).on_start(&Catalogue::load); }
} // namespace s14

// 15. The time of day comes from a component, so a test can set it (TST-04).
namespace s15 {
class Offers {
public:
    explicit Offers(jumper::Clock& clock) : clock_(clock) {}
    bool open() const { return clock_.now() < closes_; }

private:
    jumper::Clock& clock_;
    std::chrono::system_clock::time_point closes_;
};
bool offers_close(jumper::Application& app, jumper::TestClock& clock) {
    clock.advance(std::chrono::hours{24});
    return !app.component<Offers>().open();
}
} // namespace s15

// 16. Background work for a request that has ended. It keeps who asked and the trace, and nothing else: its
// cancellation is the scope's, and it has no time limit.
namespace s16 {
class Receipts {
public:
    explicit Receipts(jumper::EventLoops& loops) : work_(loops) {}
    void send_later(shop::Order order) { work_.start(jumper::with(jumper::Context::current(), ship(std::move(order)))); }
    void stop() { work_.stop(); }

private:
    jumper::TaskScope work_;
};
} // namespace s16

// 17. A retry. C++ allows no co_await inside a catch, so the failure is kept, and the pause comes after the catch.
// A stop is no std::exception: it passes through, and ends the retry.
namespace s17 {
inline jumper::Task<int> count_with_retries(Stock& stock, std::string sku) {
    for (int attempt = 1;; ++attempt) {
        std::exception_ptr failed;
        try {
            co_return co_await stock.count(sku); // a new task for each attempt: a task is awaited once
        } catch (const std::exception&) { failed = std::current_exception(); }
        if (attempt == 3) std::rethrow_exception(failed);
        co_await jumper::sleep_for(std::chrono::milliseconds{200} * attempt);
    }
}
} // namespace s17

// 18. For the author of a server starter (AG-08): accept, one task for each request, a client that goes away, a time
// limit, and a stop that lets requests finish. Everything here is a public name. `Listener`, `Connection` and `Routes`
// stand in for jumper-net and jumper-web.
namespace s18 {
struct Request {
    std::string route;
    jumper::Trace trace;
};
struct Reply {
    int status = 200;
};
class Connection {
public:
    jumper::Task<> readable(); // ends when `read` has something to give, also the end of the connection
    jumper::Task<std::optional<Request>> read(); // nothing: the client closed the connection
    jumper::Task<> write(Reply reply);
    jumper::Task<> closed(); // ends when the client goes away. It takes nothing either
};
class Listener {
public:
    jumper::Task<Connection*> accept(); // null after close()
    void close();
};
class Routes {
public:
    Reply handle(Request request);               // a plain handler: it may block
    jumper::Task<Reply> answer(Request request); // runs the plain handler on a thread of the plain pool
};

class Server {
public:
    Server(Listener& listener, Routes& routes, jumper::EventLoops& loops) : listener_(listener), routes_(routes), connections_(loops) {}
    void start() { connections_.start(accept()); }
    void stop(std::chrono::milliseconds limit) {
        listener_.close();                                         // stop accepting: the accept task ends (APP-02)
        stop_began_.complete();                                    // a connection that waits for its next request ends now
        connections_.stop(limit - std::chrono::milliseconds{500}); // requests in flight finish, then what still runs is cancelled
    }

private:
    jumper::Task<> accept() {
        while (Connection* connection = co_await listener_.accept()) connections_.start(serve(connection)); // one task for each connection (CTX-04)
    }
    jumper::Task<> serve(Connection* connection) {
        for (;;) {
            // Between two requests: the stop of the server, or the next request. The stop is first in the list, so it wins
            // when both are so. A request that arrived but was not read is then not answered: the client sees a close.
            if (co_await jumper::first(stop_began_.wait(), connection->readable()) == 0) co_return;
            std::optional<Request> request = co_await connection->read(); // outside the race
            if (!request) co_return;                                       // the client closed the connection
            const jumper::Context context = jumper::Context{}.with_trace(request->trace).with_name(request->route);
            // The first to end wins: the client that goes away, or the answer. The loser is cancelled (CTX-03).
            if (co_await jumper::first(connection->closed(), jumper::with(context, answer(connection, std::move(*request)))) == 0) co_return;
        }
    }
    jumper::Task<> answer(Connection* connection, Request request) {
        Reply reply;
        try {
            reply = co_await jumper::with_timeout(std::chrono::seconds{30}, routes_.answer(std::move(request)));
        } catch (const jumper::DeadlineExceeded&) { reply.status = 503; } catch (const jumper::Error& failure) {
            reply.status = failure.code() == jumper::codes::pool_full ? 503 : 500; // a full plain pool is no fault of the handler
        } catch (const std::exception&) {
            reply.status = 500; // a handler that fails ends its request, and not its connection
        }
        co_await connection->write(reply);
    }
    Listener& listener_;
    Routes& routes_;
    jumper::Completion<> stop_began_; // completed once, at the stop: every connection that waits for it ends its wait
    jumper::TaskScope connections_;
};
// What `Routes::answer` does for a plain handler:
jumper::Task<Reply> Routes::answer(Request request) {
    co_return co_await jumper::plain_handler([this, &request] { return handle(std::move(request)); });
}
void serving(jumper::Registry& app) {
    app.add<Server>(jumper::deps<Listener, Routes, jumper::EventLoops>{}).phase(jumper::Phase::serving).on_start(&Server::start).on_stop(&Server::stop, std::chrono::seconds{5});
}
} // namespace s18

// 19. A C library that takes a `void*`, and that may call back twice or never. It gets a number and no pointer. The
// completions wait in a table under their numbers, and whoever comes first takes one out: the callback, or the task
// that gives up. A second call finds nothing, and a call that never comes leaves nothing behind.
namespace s19 {
// Not ours. It copies `text` before it returns. For a library that keeps the pointer, the text may not live in the task.
void c_send(const char* text, void (*done)(void* user, int status), void* user);

class Calls {
public:
    static Calls& all() {
        static Calls* const kept = new Calls; // never destroyed: the library may call for as long as the program runs
        return *kept;
    }
    std::uintptr_t add(jumper::Completion<int> one) {
        const std::lock_guard lock(mutex_);
        open_.emplace(++last_, std::move(one));
        return last_;
    }
    std::optional<jumper::Completion<int>> take(std::uintptr_t number) {
        const std::lock_guard lock(mutex_);
        const auto at = open_.find(number);
        if (at == open_.end()) return std::nullopt;
        std::optional<jumper::Completion<int>> one(at->second);
        open_.erase(at);
        return one;
    }

private:
    std::mutex mutex_;
    std::map<std::uintptr_t, jumper::Completion<int>> open_;
    std::uintptr_t last_ = 0;
};
inline void done(void* user, int status) { // the library calls this on a thread of its own
    if (const auto one = Calls::all().take(reinterpret_cast<std::uintptr_t>(user))) one->complete(status);
}
inline jumper::Task<int> send(std::string text) {
    const jumper::Completion<int> status;
    const std::uintptr_t number = Calls::all().add(status);
    c_send(text.c_str(), &done, reinterpret_cast<void*>(number));
    try {
        co_return co_await status.wait();
    } catch (const jumper::Cancelled&) {
        Calls::all().take(number); // plain cleanup, which does not wait
        throw;
    }
}
} // namespace s19

// 20. A library with callbacks. The callback holds a copy of the completion, so it may come late, and from any thread.
namespace s20 {
struct Reply {
    int status = 0;
};
class Client { // not ours
public:
    int get(std::string url, std::function<void(Reply)> done); // returns the number of the call
    void give_up(int call);
};
inline jumper::Task<Reply> fetch(Client* client, std::string url) {
    const jumper::Completion<Reply> reply;
    const int call = client->get(std::move(url), [reply](Reply got) { reply.complete(got); });
    try {
        co_return co_await reply.wait();
    } catch (const jumper::Cancelled&) {
        client->give_up(call); // plain cleanup, which does not wait
        throw;
    }
}
} // namespace s20

// 21. A table of awaiting handlers. A std::function may hand out a task, and a plain lambda with captures may pass one on.
namespace s21 {
using Handler = std::function<jumper::Task<std::string>(std::string)>;
class Greeter {
public:
    jumper::Task<std::string> greet(std::string name);
};
inline std::map<std::string, Handler> routes(Greeter& greeter) {
    std::map<std::string, Handler> table;
    table["echo"] = [](std::string body) -> jumper::Task<std::string> { co_return body; };      // an awaiting lambda captures nothing
    table["greet"] = [&greeter](std::string name) { return greeter.greet(std::move(name)); }; // plain: it passes the task on. `greeter` is a component
    return table;
}
inline jumper::Task<std::string> handle(std::map<std::string, Handler>* table, std::string route, std::string body) {
    co_return co_await table->at(route)(std::move(body));
}
} // namespace s21

// 22. A class inside a lambda, as the body of a test often has one, may have awaiting member functions.
namespace s22 {
inline void in_a_test(jumper::TaskScope& work) {
    const auto body = [&work] {
        struct Local {
            jumper::Task<> run() { co_return; }
        };
        static Local local;
        work.start(local.run());
    };
    body();
}
} // namespace s22

// 23. A value and nothing, together. The place of the task that gives nothing holds a std::monostate.
namespace s23 {
inline jumper::Task<int> count_and_warm(Stock& stock) {
    auto [in_stock, nothing] = co_await jumper::all(stock.count("sku-1"), jumper::sleep_for(std::chrono::milliseconds{5}));
    static_cast<void>(nothing);
    co_return in_stock;
}
} // namespace s23

} // namespace async_sketches
