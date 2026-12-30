#include "fruit_service.hpp"

#include <jumper/base/error.hpp>
#include <jumper/json/json.hpp>
#include <jumper/web/web.hpp>

#include <cstddef>
#include <string_view>
#include <utility>

namespace fruits {
namespace {

#define FRUITS_READ(condition)                                                                                                                  \
    "select f.id as fruit_id, f.name as fruit_name, f.description, s.id as store_id, s.name as store_name, s.currency, s.address, s.city, "    \
    "s.country, p.price::float8 as price from fruits f left join store_fruit_prices p on p.fruit_id = f.id left join stores s on s.id = "      \
    "p.store_id " condition " order by f.id, s.id"
constexpr const char read_all[] = FRUITS_READ(""), read_one[] = FRUITS_READ("where f.name = :name");
#undef FRUITS_READ
constexpr const char lock[] = "select id from fruits where name = :name for update", remove[] = "delete from store_fruit_prices where fruit_id = :id";
constexpr const char insert_fruit[] = "insert into fruits (id, name, description) values (nextval('fruits_seq'), :name, :description) returning id";
constexpr const char insert_prices[] =
    "insert into store_fruit_prices (fruit_id, store_id, price) select :id, n.\"storeId\", n.price from jsonb_to_recordset(:prices::jsonb) as n(\"storeId\" bigint, price numeric)";

// The thin slice has no spans for statements in jumper-sql, so each one gets its span here. The text holds no value.
template <std::size_t Size, class Work> auto ask(jumper::Telemetry& telemetry, const char (&statement)[Size], const Work& work) {
    return telemetry.span("query", [&] {
        jumper::Span::current().set("db.system.name", "postgresql").set("db.query.text", std::string_view(statement));
        return work();
    });
}
// What the caller sent does not go together with what is there.
template <class F> auto or_conflict(F work) {
    try {
        return work();
    } catch (const jumper::Error& failed) {
        if (failed.code() == jumper::codes::duplicate_key || failed.code() == jumper::codes::broken_reference) throw jumper::Problem{409};
        throw;
    }
}

} // namespace

template <class Db> std::optional<Fruit> FruitService::read(const Db& db, const std::string& name) {
    std::vector<Fruit> found = fruits_of(ask(telemetry_, read_one, [&] { return db.sql(read_one).param("name", name).template query<FruitRow>().list(); }));
    if (found.empty()) return std::nullopt;
    return std::move(found.front());
}

std::vector<Fruit> FruitService::get_all_fruits() {
    return telemetry_.span("FruitService.getAllFruits", [&] { return fruits_of(ask(telemetry_, read_all, [&] { return db_.sql(read_all).query<FruitRow>().list(); })); });
}
std::optional<Fruit> FruitService::get_fruit_by_name(const std::string& name) {
    return telemetry_.span("FruitService.getFruitByName", [&] { return read(db_, name); });
}

Fruit FruitService::create_fruit(NewFruit fruit) {
    return telemetry_.span("FruitService.createFruit", [&] {
        return or_conflict([&]() -> Fruit {
            const long long id = ask(telemetry_, insert_fruit, [&] { return db_.sql(insert_fruit).param("name", fruit.name).param("description", fruit.description).query<long long>().single(); });
            return {id, std::move(fruit.name), std::move(fruit.description).value_or(""), {}};
        });
    });
}

std::optional<Fruit> FruitService::replace_prices(const std::string& name, const std::vector<NewPrice>& prices) {
    return telemetry_.span("FruitService.replacePrices", [&] {
        return or_conflict([&]() -> std::optional<Fruit> {
            const jumper::SqlConnection kept = db_.connection(); // Without a commit, the pool undoes the transaction.
            kept.sql("begin").update();
            const std::optional<long long> id = ask(telemetry_, lock, [&] { return kept.sql(lock).param("name", name).query<long long>().optional(); });
            if (!id) return std::nullopt;
            ask(telemetry_, remove, [&] { return kept.sql(remove).param("id", *id).update(); });
            ask(telemetry_, insert_prices, [&] { return kept.sql(insert_prices).param("id", *id).param("prices", jumper::to_json(prices)).update(); });
            std::optional<Fruit> changed = read(kept, name);
            kept.sql("commit").update();
            return changed;
        });
    });
}

} // namespace fruits
