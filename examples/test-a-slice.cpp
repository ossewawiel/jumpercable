// Task: test one layer of a service, and start nothing else (TST-02). A test.
//
// A slice is a shorter list. The application starts the starters and the modules that the test names, and the test
// gives what they need from the rest of the program. Here the web layer runs, and no store, no database and no clock.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/test/test.hpp>
#include <jumper/web/web.hpp>

#include <cstdio>
#include <optional>
#include <string>

struct Price {
    std::string sku;
    long long cents = 0;
};
constexpr auto describe(jumper::type<Price>) { return jumper::fields(jumper::field<&Price::sku>(), jumper::field<&Price::cents>()); }

// What the web layer needs from the layer below it.
class Catalogue {
public:
    virtual ~Catalogue() = default;
    virtual std::optional<Price> price(const std::string& sku) = 0;
};

class PriceApi {
public:
    explicit PriceApi(Catalogue& catalogue) : catalogue_(catalogue) {}
    std::optional<Price> find(std::string sku) { return catalogue_.price(sku); } // an empty optional is a 404

private:
    Catalogue& catalogue_;
};

// The web module of main. The module `catalogue` of main, with its database, is not in this test.
void price_api(jumper::Registry& app) {
    app.add<PriceApi>(jumper::deps<Catalogue>{});
    jumper::routes(app, [](jumper::Routes<PriceApi>& r) { r.route<"GET /prices/{sku}">(&PriceApi::find); });
}

class OnePrice : public Catalogue {
public:
    std::optional<Price> price(const std::string& sku) override { return sku == "a-1" ? std::optional<Price>{Price{"a-1", 250}} : std::nullopt; }
};

bool the_web_layer_answers_alone() {
    OnePrice catalogue;
    jumper::TestApplication app{jumper::Config::of({}), jumper::starters::async, jumper::starters::web, price_api};
    app.provide<Catalogue>(catalogue); // the slice has no module that gives a Catalogue, so the test gives one
    app.start();
    return app.get("/prices/a-1").status() == 200 && app.get("/prices/zz").status() == 404;
}

// A failure: a slice that needs something and gets it from nobody does not start, and the fault names the need.
bool a_slice_without_its_need_does_not_start() {
    jumper::TestApplication app{jumper::Config::of({}), jumper::starters::async, jumper::starters::web, price_api};
    try {
        app.start();
        return false;
    } catch (const jumper::Error& error) {
        return error.faults().front().code == jumper::codes::missing_component;
    }
}

int main() {
    int failed = 0;
    if (!the_web_layer_answers_alone()) ++failed, std::puts("the web layer does not answer alone");
    if (!a_slice_without_its_need_does_not_start()) ++failed, std::puts("a slice without its need starts");
    return failed;
}
