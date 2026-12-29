// Task: run code around every request: a header on every answer, a login, a transaction (CTX-02, D-30).
//
// A middleware is a component that derives from jumper::Middleware. It is an awaiting function, because it stands
// around handlers of both kinds, and it runs on the event loop of the request. Security is not in 0.1: the login here
// shows where a token is checked, and it is no security module.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/web/web.hpp>

#include <atomic>
#include <optional>
#include <string>
#include <utility>

#include "shop/shop_fields.hpp"

// 1. A header on every answer, also on a 404 and on a 500. It has the lowest number, so it is the outermost.
class RequestId final : public jumper::Middleware {
public:
    int order() const noexcept override { return -100; }
    jumper::Task<jumper::Response> handle(jumper::Request request, jumper::Next next) override {
        const std::string id = request.header("x-request-id").value_or(std::to_string(++last_));
        const jumper::Response answer = co_await next(std::move(request));
        co_return answer.with_header("x-request-id", id);
    }

private:
    std::atomic<long long> last_{0}; // Requests of several event loops come here at the same time.
};

// 2. A login. Who the token belongs to is the affair of the application.
class Tokens {
public:
    std::optional<std::string> subject_of(const std::string& token); // Blocks: it asks a database.
};

class Login final : public jumper::Middleware {
public:
    explicit Login(Tokens& tokens) : tokens_(tokens) {}
    int order() const noexcept override { return -50; }
    jumper::Task<jumper::Response> handle(jumper::Request request, jumper::Next next) override {
        // Some routes are open. The name is the whole route, with its method, and never the path alone. With
        // `jumper::starters::ops` in the list the three probes are open too. Without them the platform restarts the
        // pod again and again.
        const std::string& route = jumper::Context::current().name();
        if (route == "GET /health" || route == "GET /actuator/health" || route == "GET /actuator/health/liveness" || route == "GET /actuator/health/readiness")
            co_return co_await next(std::move(request));
        const std::string token = request.header("authorization").value_or("");
        // The lookup blocks, so it runs on the blocking pool, and the event loop serves other requests meanwhile.
        // `this` and `token` live until the co_await has ended.
        const std::optional<std::string> subject = co_await jumper::blocking([this, &token] { return tokens_.subject_of(token); });
        // To refuse: answer, and do not call next. No handler runs.
        if (!subject) co_return jumper::Problem{401}.response().with_header("www-authenticate", "Bearer");
        // The rest of the request runs for this identity: every handler, and everything that it calls and awaits, reads
        // it with jumper::Context::current().identity(). No other request sees it (CTX-02).
        co_return co_await jumper::with(jumper::Context::current().with_identity(jumper::Identity{*subject}), next(std::move(request)));
    }

private:
    Tokens& tokens_;
};

// 3. A transaction around the handler. `next` gives an answer for a failure too, so the middleware decides after it:
// commit when the handler gave its answer. Everything else leaves through the destructor of the transaction, which
// rolls back without waiting: a handler that threw, and a client that went away, which ends `next` with
// jumper::Cancelled. So no path out of this function leaves a transaction open.
class Transaction {
public:
    Transaction(Transaction&&) noexcept;
    ~Transaction(); // Rolls back what was not committed. It does not wait.
    jumper::Task<> commit();
};
class Database {
public:
    jumper::Task<Transaction> begin();
};

class InTransaction final : public jumper::Middleware {
public:
    explicit InTransaction(Database& database) : database_(database) {}
    int order() const noexcept override { return 10; } // After the login: nobody without a token opens a transaction.
    jumper::Task<jumper::Response> handle(jumper::Request request, jumper::Next next) override {
        if (request.method() == "GET") co_return co_await next(std::move(request));
        Transaction transaction = co_await database_.begin();
        const jumper::Response answer = co_await next(std::move(request));
        // A handler that threw, or that returned a failed jumper::Result or a jumper::Problem, has a failure.
        // A handler that returned jumper::Response{409} gave its answer: that commits.
        if (!answer.failure()) co_await transaction.commit();
        co_return answer;
    }

private:
    Database& database_;
};

class OrderApi {
public:
    explicit OrderApi(shop::Orders& orders) : orders_(orders) {}
    // A handler asks who the request acts for. It takes nothing extra for that.
    std::optional<shop::Order> find(long long id) {
        const jumper::Identity who = jumper::Context::current().identity();
        std::optional<shop::Order> order = orders_.find(id);
        if (order && order->customer != who.subject()) throw jumper::Problem{403};
        return order;
    }
    void health() {} // 204

private:
    shop::Orders& orders_;
};

void orders(jumper::Registry& app) {
    app.settings<shop::OrderSettings>("orders");
    app.add<shop::SystemClock>().as<shop::Clock>();
    app.add<shop::SqlStore>(jumper::deps<shop::Clock>{}).as<shop::Store>();
    app.add<shop::Orders>(jumper::deps<shop::Store, shop::OrderSettings>{});
}

void api(jumper::Registry& app) {
    app.add<Tokens>();
    app.add<Database>();
    app.add<RequestId>().as<jumper::Middleware>();
    app.add<Login>(jumper::deps<Tokens>{}).as<jumper::Middleware>();
    app.add<InTransaction>(jumper::deps<Database>{}).as<jumper::Middleware>();
    app.add<OrderApi>(jumper::deps<shop::Orders>{});
    jumper::routes(app, [](jumper::Routes<OrderApi>& r) {
        r.route<"GET /orders/{id}">(&OrderApi::find);
        r.route<"GET /health">(&OrderApi::health);
    });
}

int main(int argc, char** argv) { return jumper::run(argc, argv, jumper::starters::async, jumper::starters::web, orders, api); }
