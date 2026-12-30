// The first stage of the thin slice: a whole program with a route that reads and writes JSON, a route for the health
// of the process, and a clean stop. run_test.py starts it and asks it from outside.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/web/web.hpp>

#include <atomic>
#include <chrono>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace orders {
struct Line {
    std::string sku;
    int quantity = 1;
};
constexpr auto describe(jumper::type<Line>) {
    using namespace jumper;
    return fields(field<&Line::sku>(not_blank), field<&Line::quantity>(at_least(1)));
}
struct NewOrder {
    std::string customer;
    std::vector<Line> lines;
};
constexpr auto describe(jumper::type<NewOrder>) {
    using namespace jumper;
    return fields(field<&NewOrder::customer>(not_blank), field<&NewOrder::lines>(not_empty));
}
struct Order {
    long long id = 0;
    std::string customer;
    std::vector<Line> lines;
};
constexpr auto describe(jumper::type<Order>) { return jumper::fields(jumper::field<&Order::id>(), jumper::field<&Order::customer>(), jumper::field<&Order::lines>()); }

class Api {
public:
    std::optional<Order> find(std::string customer) {
        if (customer != "ann") return std::nullopt;
        return Order{7, std::move(customer), {{"a-1", 2}}};
    }
    Order place(NewOrder order) { return {++last_, std::move(order.customer), std::move(order.lines)}; }
    // Waits without a thread.
    jumper::Task<Order> later(std::string customer) {
        co_await jumper::sleep_for(std::chrono::milliseconds{700});
        co_return Order{3, std::move(customer), {}};
    }

private:
    std::atomic<long long> last_ = 7;
};

// jumper-ops has the probes of a platform. It is no part of this stage.
class Live {
public:
    explicit Live(const jumper::Availability& state) : state_(state) {}
    jumper::Task<jumper::Response> live() { co_return jumper::Response{state_.liveness() == jumper::Liveness::correct ? 200 : 503}; }

private:
    const jumper::Availability& state_;
};
} // namespace orders

void api(jumper::Registry& app) {
    app.add<orders::Api>();
    app.add<orders::Live>(jumper::deps<jumper::Availability>{});
    jumper::routes(app, [](jumper::Routes<orders::Api>& r) {
        r.route<"GET /orders/{customer}">(&orders::Api::find);
        r.route<"POST /orders">(&orders::Api::place);
        r.route<"GET /later/{customer}">(&orders::Api::later);
    });
    jumper::routes(app, [](jumper::Routes<orders::Live>& r) { r.route<"GET /health/live">(&orders::Live::live); });
}

int main(int argc, char** argv) { return jumper::run(argc, argv, jumper::starters::async, jumper::starters::web, api); }
