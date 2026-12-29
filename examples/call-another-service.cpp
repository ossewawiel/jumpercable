// Task: call another service over HTTP (CTX-05, D-30).
//
// The client is a component. The plain one waits on its thread, and the awaiting one gives a task. Both send the trace
// of the request that they work for, and neither waits longer than that request may: the time that is left for the
// request is the most that the call takes.
#include <jumper/async/async.hpp>
#include <jumper/http/http.hpp>
#include <jumper/jumper.hpp>

#include <chrono>
#include <optional>
#include <string>
#include <utility>

struct Price {
    std::string sku;
    long long cents = 0;
};
constexpr auto describe(jumper::type<Price>) {
    using namespace jumper;
    return fields(field<&Price::sku>(), field<&Price::cents>(at_least(0)));
}

inline constexpr jumper::Code price_unreadable{"SHOP-PRI-0001"};

// Plain code: the default.
class Prices {
public:
    explicit Prices(jumper::HttpClient& http) : http_(http) {}

    // A status is a value, so the caller decides what a 404 means. Nothing is thrown for it. The sku may come from a
    // stranger, so it goes into the address through `url_encoded`: a `/` or a `?` in it cannot reach another path.
    std::optional<long long> cents(const std::string& sku) {
        const jumper::Response answer = http_.get("http://prices:8080/prices/" + jumper::url_encoded(sku));
        if (answer.status() == 404) return std::nullopt;
        if (answer.status() != 200) throw jumper::Error{price_unreadable, "the price service answered " + std::to_string(answer.status())};
        // The body comes from another program. `from_json` refuses what does not fit, and names each field.
        const jumper::Result<Price> price = jumper::from_json<Price>(answer.body());
        if (!price) throw jumper::Error{price_unreadable, "the price service sent a price that cannot be read", price.error().faults()};
        return price->cents;
    }

    // A request with a body. The client sends it once: it never repeats a POST.
    bool reserve(const Price& price) { return http_.send(jumper::Request{"POST", "http://prices:8080/reservations"}.with_json(price)).status() == 201; }

private:
    jumper::HttpClient& http_;
};

// The awaiting form, for a component that waits on many slow calls. The same calls, each with co_await.
class AwaitingPrices {
public:
    explicit AwaitingPrices(jumper::AwaitingHttpClient& http) : http_(http) {}

    // The request that asks for this may have 5 seconds left, and this call gets 2 of them. When the 2 seconds end the
    // call, `with_timeout` throws jumper::DeadlineExceeded here. When the request itself runs out of time first, or
    // its client goes away, the call ends with jumper::Cancelled, which passes through this function.
    jumper::Task<std::optional<long long>> cents(std::string sku) {
        const jumper::Response answer = co_await jumper::with_timeout(std::chrono::seconds{2}, http_.get("http://prices:8080/prices/" + jumper::url_encoded(sku)));
        if (answer.status() != 200) co_return std::nullopt;
        co_return jumper::from_json<Price>(answer.body()).value().cents;
    }

private:
    jumper::AwaitingHttpClient& http_;
};

void pricing(jumper::Registry& app) {
    app.add<Prices>(jumper::deps<jumper::HttpClient>{});
    app.add<AwaitingPrices>(jumper::deps<jumper::AwaitingHttpClient>{});
}

int main(int argc, char** argv) { return jumper::run(argc, argv, jumper::starters::async, jumper::starters::http_client, pricing); }
