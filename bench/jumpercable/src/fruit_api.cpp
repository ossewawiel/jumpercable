#include "fruit_api.hpp"
#include "token_check.hpp"

#include <jumper/log/log.hpp>
#include <jumper/web/web.hpp>

#include <chrono>
#include <utility>

namespace fruits {
namespace {

class FruitApi {
public:
    explicit FruitApi(FruitService& fruits) : fruits_(fruits) {}
    jumper::Response all() { return json_of(fruits_.get_all_fruits()); }
    jumper::Response one(std::string name) { return found(fruits_.get_fruit_by_name(name)); }
    jumper::Response create(NewFruit fruit) { return json_of(fruits_.create_fruit(std::move(fruit))); }
    jumper::Response replace_prices(std::string name, std::vector<NewPrice> prices) { return found(fruits_.replace_prices(name, prices)); }

private:
    // A fruit that is not there: 404 without a body.
    static jumper::Response found(std::optional<Fruit> fruit) { return fruit ? json_of(std::move(*fruit)) : jumper::Response{404}; }
    FruitService& fruits_;
};

// The one route that writes over what is there asks for a token, before anybody reads the body.
class Login final : public jumper::Middleware {
public:
    Login(TokenCheck& tokens, jumper::Logs& logs) : tokens_(tokens), log_(logs.logger("fruits.login")) {}
    jumper::Task<jumper::Response> handle(jumper::Request request, jumper::Next next) override {
        if (jumper::Context::current().name() == "PUT /fruits/{name}/prices") {
            const std::string given = request.header("authorization").value_or("");
            if (const char* const why = tokens_.refuse(given, std::chrono::system_clock::now())) {
                log_.warn("a token was refused {why}", why);
                co_return jumper::Response(jumper::Problem{401}).with_header("www-authenticate", "Bearer");
            }
        }
        co_return co_await next(std::move(request));
    }

private:
    const TokenCheck& tokens_;
    jumper::Logger& log_;
};

} // namespace

void fruit_api(jumper::Registry& app) {
    app.settings<TokenSettings>("fruits.token");
    app.add<TokenCheck>(jumper::deps<TokenSettings>{});
    app.add<Login>(jumper::deps<TokenCheck, jumper::Logs>{}).as<jumper::Middleware>();
    app.add<FruitService>(jumper::deps<jumper::SqlClient, jumper::Telemetry>{});
    app.add<FruitApi>(jumper::deps<FruitService>{});
    jumper::routes(app, [](jumper::Routes<FruitApi>& r) {
        r.route<"GET /fruits">(&FruitApi::all);
        r.route<"GET /fruits/{name}">(&FruitApi::one);
        r.route<"POST /fruits">(&FruitApi::create);
        r.route<"PUT /fruits/{name}/prices">(&FruitApi::replace_prices);
    });
}

} // namespace fruits
