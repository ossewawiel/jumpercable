#pragma once

#include "model.hpp"

#include <jumper/sql/sql.hpp>
#include <jumper/telemetry/telemetry.hpp>

#include <optional>
#include <string>
#include <vector>

namespace fruits {

// The work of each route, with the statements that bench/README.md fixes.
class FruitService {
public:
    FruitService(jumper::SqlClient& db, jumper::Telemetry& telemetry) : db_(db), telemetry_(telemetry) {}
    std::vector<Fruit> get_all_fruits();
    std::optional<Fruit> get_fruit_by_name(const std::string& name);
    Fruit create_fruit(NewFruit fruit);
    // Replaces all prices of a fruit, or none. Nothing: there is no such fruit.
    std::optional<Fruit> replace_prices(const std::string& name, const std::vector<NewPrice>& prices);

private:
    template <class Db> std::optional<Fruit> read(const Db& db, const std::string& name);
    jumper::SqlClient& db_;
    jumper::Telemetry& telemetry_;
};

} // namespace fruits
