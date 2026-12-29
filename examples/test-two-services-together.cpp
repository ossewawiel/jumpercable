// Task: test a service together with the service that it calls (TST-03, CTX-05). A test.
//
// Two applications run in one process, each on a free port of its own. The second is a stand-in for the service that
// the first one calls: a module with one route. Its address is a setting of the first. The two share nothing: each
// has its own components, its own log lines and its own spans.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/telemetry/telemetry.hpp>
#include <jumper/test/test.hpp>
#include <jumper/web/web.hpp>

#include <algorithm>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

struct Price {
    std::string sku;
    long long cents = 0;
};
constexpr auto describe(jumper::type<Price>) { return jumper::fields(jumper::field<&Price::sku>(), jumper::field<&Price::cents>()); }

struct PriceSettings {
    std::string url;
};
constexpr auto describe(jumper::type<PriceSettings>) { return jumper::fields(jumper::field<&PriceSettings::url>(jumper::required)); }

// The service under test: it answers with the price that the price service gives.
class Quotes {
public:
    Quotes(jumper::HttpClient& http, const PriceSettings& settings) : http_(http), url_(settings.url) {}
    std::optional<Price> quote(std::string sku) {
        const jumper::Response reply = http_.get(url_ + "/cents/" + jumper::url_encoded(sku));
        if (reply.status() != 200) return std::nullopt;
        return jumper::from_json<Price>(reply.body()).value();
    }

private:
    jumper::HttpClient& http_;
    std::string url_;
};
void quotes(jumper::Registry& app) {
    app.settings<PriceSettings>("prices");
    app.add<Quotes>(jumper::deps<jumper::HttpClient, PriceSettings>{});
    jumper::routes(app, [](jumper::Routes<Quotes>& r) { r.route<"GET /quotes/{sku}">(&Quotes::quote); });
}

// The stand-in for the price service.
class FakePrices {
public:
    Price cents(std::string sku) { return {sku, 250}; }
};
void fake_prices(jumper::Registry& app) {
    app.add<FakePrices>();
    jumper::routes(app, [](jumper::Routes<FakePrices>& r) { r.route<"GET /cents/{sku}">(&FakePrices::cents); });
}

bool a_quote_comes_from_the_price_service_in_one_trace() {
    jumper::TestApplication prices{jumper::Config::of({}), jumper::starters::async, jumper::starters::web, jumper::starters::telemetry, fake_prices};
    prices.start();
    const std::string url = prices.url();
    jumper::TestApplication app{jumper::Config::of({{"prices.url", url}}), jumper::starters::async, jumper::starters::web, jumper::starters::http_client,
                                jumper::starters::telemetry, quotes};
    app.start();

    const jumper::Response answer = app.get("/quotes/a-1");
    if (answer.status() != 200 || jumper::from_json<Price>(answer.body()).value().cents != 250) return false;

    // CTX-05: the request, the call and the request at the other service are one trace, and each is the child of the one before.
    const std::vector<jumper::RecordedSpan> here = app.spans();
    const std::vector<jumper::RecordedSpan> there = prices.spans();
    const auto served = std::ranges::find(here, "GET /quotes/{sku}", &jumper::RecordedSpan::name);
    const auto called = std::ranges::find(here, jumper::RecordedSpan::Kind::client, &jumper::RecordedSpan::kind);
    const auto answered = std::ranges::find(there, "GET /cents/{sku}", &jumper::RecordedSpan::name);
    return served != here.end() && called != here.end() && answered != there.end() && called->parent_span_id == served->span_id &&
           answered->parent_span_id == called->span_id && answered->trace_id == served->trace_id && here.size() == 2 && there.size() == 1;
}

int main() {
    int failed = 0;
    if (!a_quote_comes_from_the_price_service_in_one_trace()) ++failed, std::puts("a quote does not come from the price service in one trace");
    return failed;
}
