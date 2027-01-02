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

namespace {
jumper::Response answer(std::string text) { return jumper::Response{200}.with_body(std::move(text), "application/json"); }
} // namespace

jumper::Response json_of(const Fruit& fruit) { return answer(jumper::to_json(fruit)); }
jumper::Response json_of(const std::vector<Fruit>& fruits) { return answer(jumper::to_json(fruits)); }

} // namespace fruits
