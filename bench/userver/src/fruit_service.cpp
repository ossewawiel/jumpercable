#include "fruit_service.hpp"

#include <chrono>
#include <cstdint>
#include <utility>

#include <fruits/sql_queries.hpp>
#include <userver/components/component.hpp>
#include <userver/decimal64/decimal64.hpp>
#include <userver/storages/postgres/cluster.hpp>
#include <userver/storages/postgres/component.hpp>
#include <userver/storages/postgres/io/decimal64.hpp>
#include <userver/tracing/span.hpp>

namespace fruits {

namespace {

namespace pg = userver::storages::postgres;
using Price = userver::decimal64::Decimal<2>;

/// One row of the join. A fruit without prices has one row without a store.
struct Row {
    std::int64_t id;
    std::string name;
    std::optional<std::string> description;
    std::optional<std::int64_t> store_id;
    std::optional<std::string> store_name;
    std::optional<std::string> currency;
    std::optional<std::string> address;
    std::optional<std::string> city;
    std::optional<std::string> country;
    std::optional<Price> price;
};

std::optional<std::string> NotEmpty(std::optional<std::string>&& text) {
    return text && !text->empty() ? std::move(text) : std::nullopt;
}

/// The rows of one fruit stand together.
std::vector<Fruit> ToFruits(const pg::ResultSet& rows) {
    std::vector<Fruit> fruits;
    for (Row row : rows.AsSetOf<Row>(pg::kRowTag)) {
        if (fruits.empty() || fruits.back().id != row.id) {
            fruits.push_back({.id = row.id,
                              .name = std::move(row.name),
                              .description = NotEmpty(std::move(row.description))});
        }
        if (!row.store_id)
            continue;
        auto& prices = fruits.back().storePrices;
        if (!prices)
            prices.emplace();
        prices->push_back({
            .store = {.id = *row.store_id,
                      .name = std::move(*row.store_name),
                      .currency = std::move(*row.currency),
                      .address = {.address = std::move(*row.address),
                                  .city = std::move(*row.city),
                                  .country = std::move(*row.country)}},
            .price = row.price->ToDoubleInexact(),
        });
    }
    return fruits;
}

std::optional<Fruit> ToFruit(const pg::ResultSet& rows) {
    auto fruits = ToFruits(rows);
    if (fruits.empty())
        return std::nullopt;
    return std::move(fruits.front());
}

} // namespace

FruitService::FruitService(const userver::components::ComponentConfig& config,
                           const userver::components::ComponentContext& context)
    : ComponentBase(config, context),
      cluster_(context.FindComponent<userver::components::Postgres>("database").GetCluster()) {}

std::vector<Fruit> FruitService::GetAllFruits() const {
    const userver::tracing::Span span{"FruitService.getAllFruits"};
    return ToFruits(cluster_->Execute(pg::ClusterHostType::kMaster, sql::kReadAll));
}

std::optional<Fruit> FruitService::GetFruitByName(const std::string& name) const {
    userver::tracing::Span span{"FruitService.getFruitByName"};
    span.AddTag("arg.name", name);
    return ToFruit(cluster_->Execute(pg::ClusterHostType::kMaster, sql::kReadOne, name));
}

Fruit FruitService::CreateFruit(NewFruit&& fruit) const {
    userver::tracing::Span span{"FruitService.createFruit"};
    span.AddTag("arg.fruit", fruit.name);
    const auto result =
        cluster_->Execute(pg::ClusterHostType::kMaster, sql::kCreate, fruit.name, fruit.description);
    return {.id = result.AsSingleRow<std::int64_t>(),
            .name = std::move(fruit.name),
            .description = NotEmpty(std::move(fruit.description))};
}

std::optional<Fruit> FruitService::ReplacePrices(const std::string& name,
                                                 const std::vector<NewPrice>& prices) const {
    userver::tracing::Span span{"FruitService.replacePrices"};
    span.AddTag("arg.name", name);
    std::vector<std::int64_t> stores;
    std::vector<Price> amounts;
    stores.reserve(prices.size());
    amounts.reserve(prices.size());
    for (const auto& price : prices) {
        stores.push_back(price.storeId);
        amounts.push_back(Price::FromFloatInexact(price.price));
    }

    auto transaction = cluster_->Begin("replace_prices", pg::ClusterHostType::kMaster, {});
    const auto id = transaction.Execute(sql::kLock, name).AsOptionalSingleRow<std::int64_t>();
    if (!id) {
        transaction.Rollback();
        return std::nullopt;
    }
    transaction.Execute(sql::kDeletePrices, *id);
    transaction.Execute(sql::kInsertPrices, *id, stores, amounts);
    auto fruit = ToFruit(transaction.Execute(sql::kReadOne, name));
    transaction.Commit();
    return fruit;
}

void FruitService::CheckDatabase() const {
    constexpr std::chrono::milliseconds kLimit{1000};
    cluster_->Execute(pg::ClusterHostType::kMaster, pg::CommandControl{kLimit, kLimit}, sql::kCheck);
}

} // namespace fruits
