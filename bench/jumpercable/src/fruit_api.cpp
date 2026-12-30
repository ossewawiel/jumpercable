#include "fruit_api.hpp"

#include <jumper/web/web.hpp>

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

} // namespace

void fruit_api(jumper::Registry& app) {
    app.add<FruitService>(jumper::deps<jumper::SqlClient>{});
    app.add<FruitApi>(jumper::deps<FruitService>{});
    jumper::routes(app, [](jumper::Routes<FruitApi>& r) {
        r.route<"GET /fruits">(&FruitApi::all);
        r.route<"GET /fruits/{name}">(&FruitApi::one);
        r.route<"POST /fruits">(&FruitApi::create);
        r.route<"PUT /fruits/{name}/prices">(&FruitApi::replace_prices);
    });
}

} // namespace fruits
