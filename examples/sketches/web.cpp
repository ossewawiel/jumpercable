// Sketches for jumper-web, jumper-json and jumper-http (AG-01). Each one is a use that the headers must carry. They are
// short on purpose: the files one level up are the examples to start from.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/web/web.hpp>

#include <chrono>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../shop/shop_fields.hpp"
#include "clinic.hpp"

// 1. A domain class is routed as it stands. It includes no jumper header, and it has no handler class around it (P-02).
namespace sketch1 {
void api(jumper::Registry& app) {
    jumper::routes(app, [](jumper::Routes<shop::Orders>& r) { r.route<"GET /orders/{id}">(&shop::Orders::find); });
}
} // namespace sketch1

// 2. Two values from the path, in the order of the route, beside a query and the request itself.
namespace sketch2 {
struct Paging {
    int page = 1;
    int page_size = 20;
};
constexpr auto describe(jumper::type<Paging>) {
    using namespace jumper;
    return fields(field<&Paging::page>(at_least(1)), field<&Paging::page_size>(at_least(1), at_most(200)));
}
class Lines {
public:
    std::optional<shop::Line> line(long long order, const std::string& sku);
    std::vector<shop::Line> lines(long long order, jumper::Query<Paging> paging, jumper::Request request) const;
    void remove(long long order, const std::string& sku) noexcept; // 204
};
void api(jumper::Registry& app) {
    app.add<Lines>();
    jumper::routes(app, [](jumper::Routes<Lines>& r) {
        r.route<"GET /orders/{order}/lines/{sku}">(&Lines::line);
        r.route<"GET /orders/{order}/lines">(&Lines::lines);
        r.route<"DELETE /orders/{order}/lines/{sku}">(&Lines::remove);
    });
}
} // namespace sketch2

// 3. The awaiting form of a handler: the same route, the same values, and a task. It runs on an event loop, so it takes
// its values by value, and it awaits what is slow.
namespace sketch3 {
class Stock {
public:
    jumper::Task<int> count(std::string sku);
};
class Prices {
public:
    jumper::Task<long long> cents(std::string sku);
};
struct Quote {
    std::string sku;
    int in_stock = 0;
    long long cents = 0;
};
constexpr auto describe(jumper::type<Quote>) {
    using namespace jumper;
    return fields(field<&Quote::sku>(), field<&Quote::in_stock>(), field<&Quote::cents>());
}
class Quotes {
public:
    Quotes(Stock& stock, Prices& prices) : stock_(stock), prices_(prices) {}
    // When the two seconds are over, jumper::DeadlineExceeded leaves the handler, and the client gets 504.
    // When the client goes away, both calls are cancelled, and no answer is written.
    jumper::Task<Quote> quote(std::string sku) {
        auto [in_stock, cents] = co_await jumper::with_timeout(std::chrono::seconds{2}, jumper::all(stock_.count(sku), prices_.cents(sku)));
        co_return Quote{std::move(sku), in_stock, cents};
    }

private:
    Stock& stock_;
    Prices& prices_;
};
void api(jumper::Registry& app) {
    app.add<Stock>();
    app.add<Prices>();
    app.add<Quotes>(jumper::deps<Stock, Prices>{});
    jumper::routes(app, [](jumper::Routes<Quotes>& r) { r.route<"GET /quotes/{sku}">(&Quotes::quote); });
}
} // namespace sketch3

// 4. A body that is a list of anything, with a verdict for each item, and an answer with a status of its own.
// This is `POST /api/v1/events` of the first judge: the names in the text are `event_id`, and the answer writes `eventId`.
namespace sketch4 {
struct Verdict {
    std::string event_id;
    std::string said;
};
constexpr auto describe(jumper::type<Verdict>) {
    using namespace jumper;
    return fields(field<&Verdict::event_id>(), field<&Verdict::said>());
}
class Events {
public:
    jumper::Response take(jumper::Json events) {
        if (events.kind() != jumper::Json::Kind::list) throw jumper::Problem{400, "request body must be a JSON array"};
        std::vector<Verdict> verdicts;
        for (std::size_t at = 0; at < events.size(); ++at) {
            const jumper::Json event = events[at];
            const std::optional<std::string> id = event["event_id"].as_text();
            if (event.kind() != jumper::Json::Kind::object) verdicts.push_back({"", "event must be a JSON object"});
            else if (!id || id->empty()) verdicts.push_back({"", "event_id is required"});
            else verdicts.push_back({*id, "accepted"});
        }
        return jumper::Response{207}.with_json(verdicts);
    }
};
void api(jumper::Registry& app) {
    app.add<Events>();
    jumper::routes(app, [](jumper::Routes<Events>& r) { r.route<"POST /api/v1/events">(&Events::take); });
}
} // namespace sketch4

// 5. An answer in one of two forms, and an error body of the application's own. The handler takes the request, reads the
// `accept` header and the query itself, and returns a jumper::Response. The library checks no `accept` for such a route.
namespace sketch5 {
struct Message {
    std::string message;
};
constexpr auto describe(jumper::type<Message>) { return jumper::fields(jumper::field<&Message::message>()); }
class Summary {
public:
    jumper::Response summary(jumper::Request request) {
        const std::optional<std::string> from = request.query("from");
        if (!from || from->empty()) return jumper::Response{400}.with_json(Message{"from is required"});
        const bool as_csv = request.query("format") == "csv" || request.header("accept") == "text/csv";
        if (as_csv) return jumper::Response{200}.with_header("content-disposition", "attachment; filename=\"summary.csv\"").with_body(csv(*from), "text/csv");
        return jumper::Response{200}.with_body(json(*from), "application/json");
    }

private:
    std::string csv(const std::string& from);
    std::string json(const std::string& from);
};
void api(jumper::Registry& app) {
    app.add<Summary>();
    jumper::routes(app, [](jumper::Routes<Summary>& r) { r.route<"GET /api/v1/summary">(&Summary::summary); });
}
} // namespace sketch5

// 6. The exceptions of the domain become answers in one place. The domain throws its own types and knows no status.
// The 409 is made from a jumper::Problem, so it has a failure: a transaction around this middleware still rolls back.
namespace sketch6 {
class OrderClosed : public std::exception {};
class Mapping final : public jumper::Middleware {
public:
    jumper::Task<jumper::Response> handle(jumper::Request request, jumper::Next next) override {
        const jumper::Response answer = co_await next(std::move(request));
        if (!answer.failure()) co_return answer;
        try {
            std::rethrow_exception(answer.failure());
        } catch (const OrderClosed&) {
            co_return jumper::Problem{409, "the order is closed"};
        } catch (const std::exception&) {
            co_return answer; // The 500 that the library made, without a text.
        }
    }
};
void api(jumper::Registry& app) { app.add<Mapping>().as<jumper::Middleware>(); }
} // namespace sketch6

// 7. A starter brings routes of its own, as an operations module will. Its component and its routes are added as a
// user's are, and the application lists nothing for them.
namespace sketch7 {
struct Build {
    std::string version;
};
constexpr auto describe(jumper::type<Build>) { return jumper::fields(jumper::field<&Build::version>()); }
class Info {
public:
    Build build() const { return {"1.4.2"}; }
};
void info_parts(jumper::StarterRegistry& starter) {
    starter.add<Info>();
    jumper::routes(starter, [](jumper::Routes<Info>& r) { r.route<"GET /info/build">(&Info::build); });
}
inline constexpr jumper::Starter info{"info", info_parts};
} // namespace sketch7

// 8. A handler that reads a body itself, with a limit of its own, and reports every field as the library does.
namespace sketch8 {
class Imports {
public:
    jumper::Result<shop::Order, jumper::Problem> import(jumper::Request request) {
        if (request.header("content-type") != "application/vnd.shop.order+json") return jumper::Problem{415};
        jumper::Result<shop::Order> order = jumper::from_json<shop::Order>(request.body(), jumper::JsonLimits{.nesting = 8});
        if (!order) return jumper::Problem{400, order.error()}; // `errors` names each field, and no value
        return *std::move(order);
    }
};
void api(jumper::Registry& app) {
    app.add<Imports>();
    jumper::routes(app, [](jumper::Routes<Imports>& r) { r.route<"POST /imports">(&Imports::import); });
}
} // namespace sketch8

// 9. An outgoing call from a plain handler. The client is under the context of the request: it sends the trace on, and
// it gives up when the request has no time left.
namespace sketch9 {
class Proxy {
public:
    explicit Proxy(jumper::HttpClient& http) : http_(http) {}
    jumper::Response forward(const std::string& sku) {
        const jumper::Response answer = http_.get("http://prices:8080/prices/" + jumper::url_encoded(sku));
        if (answer.status() >= 500) throw jumper::Problem{502, "the price service failed"};
        return jumper::Response{answer.status()}.with_body(answer.body(), answer.header("content-type").value_or("application/json"));
    }

private:
    jumper::HttpClient& http_;
};
void api(jumper::Registry& app) {
    app.add<Proxy>(jumper::deps<jumper::HttpClient>{});
    jumper::routes(app, [](jumper::Routes<Proxy>& r) { r.route<"GET /prices/{sku}">(&Proxy::forward); });
}
} // namespace sketch9

// 10. PetClinic REST, the second proof: its owners. One route goes straight to the interface of the domain, whatever class
// gives it. Two need a line of their own, because the domain takes a name where the web has a query, and returns a
// bool where the web has a status. No concept is new.
namespace clinic {
// The field list stands in the namespace of its struct, where the compiler looks for it. In a program it has a header
// of its own beside clinic.hpp. `first_name` is `firstName` in the text, as PetClinic writes it.
constexpr auto describe(jumper::type<Owner>) {
    using namespace jumper;
    return fields(field<&Owner::id>(), field<&Owner::first_name>(not_blank), field<&Owner::last_name>(not_blank), field<&Owner::telephone>(not_blank, size(1, 10)));
}
} // namespace clinic
namespace sketch10 {
struct ByName {
    std::string last_name;
};
constexpr auto describe(jumper::type<ByName>) { return jumper::fields(jumper::field<&ByName::last_name>()); }

class OwnerApi {
public:
    explicit OwnerApi(clinic::Owners& owners) : owners_(owners) {}
    std::vector<clinic::Owner> list(jumper::Query<ByName> by) { return owners_.find_by_last_name(by->last_name); } // ?lastName=Davis
    jumper::Result<void, jumper::Problem> remove(int id) { // 204, or the problem
        if (!owners_.remove(id)) return jumper::Problem{404};
        return {};
    }

private:
    clinic::Owners& owners_;
};
void api(jumper::Registry& app) {
    app.add<clinic::MemoryOwners>().as<clinic::Owners>();
    app.add<OwnerApi>(jumper::deps<clinic::Owners>{});
    jumper::routes(app, [](jumper::Routes<clinic::Owners>& r) { r.route<"GET /api/owners/{ownerId}">(&clinic::Owners::find); });
    jumper::routes(app, [](jumper::Routes<OwnerApi>& r) {
        r.route<"GET /api/owners">(&OwnerApi::list);
        r.route<"DELETE /api/owners/{ownerId}">(&OwnerApi::remove);
    });
}
} // namespace sketch10
