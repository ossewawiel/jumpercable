#include "model.hpp"

#include <jumper/json/json.hpp>

#include <utility>

namespace fruits {

std::vector<Fruit> fruits_of(std::vector<FruitRow> rows) {
    std::vector<Fruit> all;
    for (FruitRow& row : rows) {
        if (all.empty() || all.back().id != row.fruit_id) all.push_back({row.fruit_id, std::move(row.fruit_name), std::move(row.description).value_or(""), {}});
        if (!row.store_id) continue;
        all.back().store_prices.push_back({{*row.store_id, std::move(*row.store_name), std::move(*row.currency), {std::move(*row.address), std::move(*row.city), std::move(*row.country)}}, *row.price});
    }
    return all;
}

// jumper::to_json writes every field of a struct, also one that is empty. So each form of the answer has a struct of its own.
namespace {
struct Bare {
    long long id;
    std::string name;
};
struct Described {
    long long id;
    std::string name, description;
};
struct Priced {
    long long id;
    std::string name;
    std::vector<StorePrice> store_prices;
};
constexpr auto describe(jumper::type<Bare>) { return jumper::fields(jumper::field<&Bare::id>(), jumper::field<&Bare::name>()); }
constexpr auto describe(jumper::type<Described>) { return jumper::fields(jumper::field<&Described::id>(), jumper::field<&Described::name>(), jumper::field<&Described::description>()); }
constexpr auto describe(jumper::type<Priced>) { return jumper::fields(jumper::field<&Priced::id>(), jumper::field<&Priced::name>(), jumper::field<&Priced::store_prices>()); }

std::string text_of(Fruit one) {
    if (one.store_prices.empty())
        return one.description.empty() ? jumper::to_json(Bare{one.id, std::move(one.name)}) : jumper::to_json(Described{one.id, std::move(one.name), std::move(one.description)});
    return one.description.empty() ? jumper::to_json(Priced{one.id, std::move(one.name), std::move(one.store_prices)}) : jumper::to_json(one);
}
jumper::Response answer(std::string text) { return jumper::Response{200}.with_body(std::move(text), "application/json"); }
} // namespace

jumper::Response json_of(Fruit fruit) { return answer(text_of(std::move(fruit))); }
// One list cannot hold four types. So the library writes each entry, and only the brackets and the commas are written here.
jumper::Response json_of(std::vector<Fruit> fruits) {
    std::string text = "[";
    for (Fruit& one : fruits) {
        if (text.size() > 1) text += ',';
        text += text_of(std::move(one));
    }
    return answer(text + ']');
}

} // namespace fruits
