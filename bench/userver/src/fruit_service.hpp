#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <schemas/fruits.hpp>
#include <userver/components/component_base.hpp>
#include <userver/storages/postgres/postgres_fwd.hpp>

namespace fruits {

class FruitService final : public userver::components::ComponentBase {
public:
    static constexpr std::string_view kName = "fruit-service";

    FruitService(const userver::components::ComponentConfig& config,
                 const userver::components::ComponentContext& context);

    std::vector<Fruit> GetAllFruits() const;
    std::optional<Fruit> GetFruitByName(const std::string& name) const;
    Fruit CreateFruit(NewFruit&& fruit) const;

    /// Replaces all prices of a fruit, or none: a transaction that is dropped rolls back.
    std::optional<Fruit> ReplacePrices(const std::string& name, const std::vector<NewPrice>& prices) const;

    /// Throws when the database does not answer within a second.
    void CheckDatabase() const;

private:
    userver::storages::postgres::ClusterPtr cluster_;
};

} // namespace fruits
