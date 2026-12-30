#include "fruit_service.hpp"

#include <jumper/base/error.hpp>
#include <jumper/json/json.hpp>
#include <jumper/web/web.hpp>

#include <utility>

namespace fruits {
namespace {

#define FRUITS_READ(condition)                                                                                                                  \
    "select f.id as fruit_id, f.name as fruit_name, f.description, s.id as store_id, s.name as store_name, s.currency, s.address, s.city, "    \
    "s.country, p.price::float8 as price from fruits f left join store_fruit_prices p on p.fruit_id = f.id left join stores s on s.id = "      \
    "p.store_id " condition " order by f.id, s.id"
constexpr jumper::Sql read_all{FRUITS_READ("")}, read_one{FRUITS_READ("where f.name = :name")};
#undef FRUITS_READ

template <class Db> std::optional<Fruit> read(const Db& db, const std::string& name) {
    std::vector<Fruit> found = fruits_of(db.sql(read_one).param("name", name).template query<FruitRow>().list());
    if (found.empty()) return std::nullopt;
    return std::move(found.front());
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

std::vector<Fruit> FruitService::get_all_fruits() { return fruits_of(db_.sql(read_all).query<FruitRow>().list()); }
std::optional<Fruit> FruitService::get_fruit_by_name(const std::string& name) { return read(db_, name); }

Fruit FruitService::create_fruit(NewFruit fruit) {
    return or_conflict([&]() -> Fruit {
        const long long id = db_.sql("insert into fruits (id, name, description) values (nextval('fruits_seq'), :name, :description) returning id")
                                 .param("name", fruit.name)
                                 .param("description", fruit.description)
                                 .query<long long>()
                                 .single();
        return {id, std::move(fruit.name), std::move(fruit.description).value_or(""), {}};
    });
}

std::optional<Fruit> FruitService::replace_prices(const std::string& name, const std::vector<NewPrice>& prices) {
    return or_conflict([&]() -> std::optional<Fruit> {
        const jumper::SqlConnection kept = db_.connection(); // Without a commit, the pool undoes the transaction.
        kept.sql("begin").update();
        const std::optional<long long> id = kept.sql("select id from fruits where name = :name for update").param("name", name).query<long long>().optional();
        if (!id) return std::nullopt;
        kept.sql("delete from store_fruit_prices where fruit_id = :id").param("id", *id).update();
        kept.sql("insert into store_fruit_prices (fruit_id, store_id, price) select :id, n.\"storeId\", n.price from jsonb_to_recordset(:prices::jsonb) as n(\"storeId\" bigint, price numeric)")
            .param("id", *id)
            .param("prices", jumper::to_json(prices))
            .update();
        std::optional<Fruit> changed = read(kept, name);
        kept.sql("commit").update();
        return changed;
    });
}

} // namespace fruits
