#pragma once

#include "model.hpp"

#include <jumper/sql/sql.hpp>

#include <optional>
#include <string>
#include <vector>

namespace fruits {

// The work of each route, with the statements that bench/README.md fixes.
class FruitService {
public:
    explicit FruitService(jumper::SqlClient& db) : db_(db) {}
    std::vector<Fruit> get_all_fruits();
    std::optional<Fruit> get_fruit_by_name(const std::string& name);
    Fruit create_fruit(NewFruit fruit);
    // Replaces all prices of a fruit, or none. Nothing: there is no such fruit.
    std::optional<Fruit> replace_prices(const std::string& name, const std::vector<NewPrice>& prices);

private:
    jumper::SqlClient& db_;
};

} // namespace fruits
