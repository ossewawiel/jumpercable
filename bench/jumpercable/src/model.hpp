// What the service reads, what it answers, and the rows of its database.
#pragma once

#include <jumper/base/describe.hpp>
#include <jumper/http/http.hpp>

#include <optional>
#include <string>
#include <vector>

namespace fruits {

struct Address {
    std::string address, city, country;
};
struct Store {
    long long id = 0;
    std::string name, currency;
    Address address;
};
struct StorePrice {
    Store store;
    double price = 0;
};
struct Fruit {
    long long id = 0;
    std::string name;
    std::string description; // Empty: none.
    std::vector<StorePrice> store_prices;
};
constexpr auto describe(jumper::type<Address>) { return jumper::fields(jumper::field<&Address::address>(), jumper::field<&Address::city>(), jumper::field<&Address::country>()); }
constexpr auto describe(jumper::type<Store>) {
    return jumper::fields(jumper::field<&Store::id>(), jumper::field<&Store::name>(), jumper::field<&Store::currency>(), jumper::field<&Store::address>());
}
constexpr auto describe(jumper::type<StorePrice>) { return jumper::fields(jumper::field<&StorePrice::store>(), jumper::field<&StorePrice::price>()); }
constexpr auto describe(jumper::type<Fruit>) {
    return jumper::fields(jumper::field<&Fruit::id>(), jumper::field<&Fruit::name>(), jumper::field<&Fruit::description>(jumper::omit_empty),
                          jumper::field<&Fruit::store_prices>(jumper::omit_empty));
}

struct NewFruit {
    std::string name;
    std::optional<std::string> description;
};
struct NewPrice {
    long long store_id = 0;
    double price = 0;
};
constexpr auto describe(jumper::type<NewFruit>) { return jumper::fields(jumper::field<&NewFruit::name>(jumper::required, jumper::not_blank), jumper::field<&NewFruit::description>()); }
constexpr auto describe(jumper::type<NewPrice>) {
    return jumper::fields(jumper::field<&NewPrice::store_id>(jumper::required), jumper::field<&NewPrice::price>(jumper::required, jumper::at_least(0)));
}

// One row of the join. A fruit without a price has one row, in which everything from `store_id` on is null.
struct FruitRow {
    long long fruit_id = 0;
    std::string fruit_name;
    std::optional<std::string> description;
    std::optional<long long> store_id;
    std::optional<std::string> store_name, currency, address, city, country;
    std::optional<double> price;
};
constexpr auto describe(jumper::type<FruitRow>) {
    using namespace jumper;
    return fields(field<&FruitRow::fruit_id>(), field<&FruitRow::fruit_name>(), field<&FruitRow::description>(), field<&FruitRow::store_id>(), field<&FruitRow::store_name>(), field<&FruitRow::currency>(),
                  field<&FruitRow::address>(), field<&FruitRow::city>(), field<&FruitRow::country>(), field<&FruitRow::price>());
}
// The rows of one fruit stand together.
std::vector<Fruit> fruits_of(std::vector<FruitRow> rows);

jumper::Response json_of(const Fruit& fruit);
jumper::Response json_of(const std::vector<Fruit>& fruits);

} // namespace fruits
