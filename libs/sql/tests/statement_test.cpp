// The text of a statement, its values, and what a row can be. No database, and no pool.
#include "sql/src/result.hpp"
#include "sql/src/statement.hpp"

#include "check.hpp"

#include <jumper/sql/driver.hpp>
#include <jumper/sql/sql.hpp>

#include <limits>

namespace jt {
struct Fruit {
    long long id = 0;
    std::string name;
    std::optional<std::string> description;
    std::optional<double> price;
    int stock = 0;
};
constexpr auto describe(jumper::type<Fruit>) {
    return jumper::fields(jumper::field<&Fruit::id>(), jumper::field<&Fruit::name>(), jumper::field<&Fruit::description>(), jumper::field<&Fruit::price>(), jumper::field<&Fruit::stock>());
}
struct Tagged {
    std::string name;
    std::vector<std::string> tags;
};
constexpr auto describe(jumper::type<Tagged>) { return jumper::fields(jumper::field<&Tagged::name>(), jumper::field<&Tagged::tags>()); }

using jumper::SqlDialect;
using jumper::SqlValue;
using jumper::detail::sql_call;
using jumper::detail::sql_piece;
constexpr SqlDialect postgres{.marker = SqlDialect::Marker::dollar_number, .dollar_quotes = true, .escape_strings = true, .nested_comments = true};

// The names in brackets, and a marker in angles: `a = [id]`.
std::string pieces(std::string_view text) {
    std::string all;
    for (const sql_piece& one : jumper::detail::sql_pieces(postgres, text)) {
        if (one.is == sql_piece::kind::name) (all += '[') += std::string(one.text) + "]";
        else if (one.is == sql_piece::kind::marker) (all += '<') += std::string(one.text) + ">";
        else all += one.text;
    }
    return all;
}

void names() {
    CHECK_EQ(pieces("select :id, :last_name2 from a"), "select [id], [last_name2] from a");
    CHECK_EQ(pieces(":a:b"), "[a][b]");
    CHECK_EQ(pieces(":payload::jsonb"), "[payload]::jsonb");
    CHECK_EQ(pieces("x::int"), "x::int");
    CHECK_EQ(pieces("f(a := 1), list[1:2], ':' "), "f(a := 1), list[1:2], ':' ");
    CHECK_EQ(pieces("a = :"), "a = :");
    CHECK_EQ(pieces(""), "");
    CHECK_EQ(pieces("$1 and $23"), "<$1> and <$23>");
    CHECK_EQ(pieces("a$1 b$c$ :x"), "a$1 b$c$ [x]"); // A `$` inside a word is a letter of it.
}
void quotes() {
    CHECK_EQ(pieces("':a' :b"), "':a' [b]");
    CHECK_EQ(pieces("'it''s :a' :b"), "'it''s :a' [b]");
    CHECK_EQ(pieces("'\\' :b '"), "'\\' [b] '"); // A backslash is a backslash.
    CHECK_EQ(pieces("e'\\' :a' :b"), "e'\\' :a' [b]");
    CHECK_EQ(pieces("E'\\\\' :b"), "E'\\\\' [b]");
    CHECK_EQ(pieces("e'a''\\' :b' :c"), "e'a''\\' :b' [c]"); // After a quote twice, it is still such a text.
    CHECK_EQ(pieces("name'\\' :b '"), "name'\\' [b] '"); // The `e` of a longer word begins no such text.
    CHECK_EQ(pieces("\":a\"\"$1\" :b"), "\":a\"\"$1\" [b]");
    CHECK_EQ(pieces("$$ :a $1 $$ :b"), "$$ :a $1 $$ [b]");
    CHECK_EQ(pieces("$x$ :a $$ $y$ $x$ :b"), "$x$ :a $$ $y$ $x$ [b]");
    CHECK_EQ(pieces("':a"), "':a");
    CHECK_EQ(pieces("e'\\"), "e'\\");
    CHECK_EQ(pieces("$x$ :a"), "$x$ :a");
}
void comments() {
    CHECK_EQ(pieces("-- :a '\n:b"), "-- :a '\n[b]");
    CHECK_EQ(pieces("/* :a /* ' */ :c */ :b"), "/* :a /* ' */ :c */ [b]");
    CHECK_EQ(pieces("/* :a"), "/* :a");
    CHECK_EQ(pieces("a - :b / :c"), "a - [b] / [c]");
}
void first_word() {
    const auto word = [](std::string_view text) { return jumper::detail::sql_first_word(postgres, text); };
    CHECK_EQ(word("SeT role x"), "set");
    CHECK_EQ(word(" \t\n-- a comment\n/* one /* two */ */ ; ;ROLLBACK;"), "rollback");
    CHECK_EQ(word("settle"), "settle");
    CHECK_EQ(word("(select 1)"), "");
    CHECK_EQ(word("/* open"), "");
}

sql_call statement(const jumper::Sql& text) {
    sql_call made;
    made.text = text;
    return made;
}
struct sent {
    std::string text;
    std::vector<SqlValue> values;
};
sent compose(const sql_call& call) {
    auto made = jumper::detail::sql_compose(postgres, call);
    return {std::move(made.text), std::move(made.values)};
}
template <class V> void give(sql_call& call, std::string_view name, const V& value) {
    jumper::detail::sql_bind(call, name, jumper::detail::sql_values(value), !jumper::detail::sql_can_be_sent<V>);
}
std::string why(const jumper::Error* error, const char* detail = "what") {
    if (error == nullptr || error->faults().empty()) return "(nothing)";
    const auto* found = error->faults().front().detail(detail);
    return std::string(error->code().text()) + " " + (found ? found->value : "(absent)");
}

void values_and_text_stay_apart() {
    sql_call call = statement("select * from a where name = :name and id in (:ids) and :name <> ''");
    const std::string evil = "x'; drop table a; --";
    give(call, "name", evil);
    give(call, "ids", std::vector<long long>{7, 8});
    const sent made = compose(call);
    CHECK_EQ(made.text, "select * from a where name = $1 and id in ($2, $3) and $1 <> ''");
    CHECK_EQ(made.values.size(), 3u);
    CHECK_EQ(made.values[0].text, evil);
    CHECK_EQ(made.values[2].integer, 8);
    CHECK(made.values[2].width == 8);
}
void kinds() {
    using jumper::detail::sql_of;
    CHECK(sql_of(5).width == 4);
    CHECK(sql_of(5u).width == 8);
    CHECK(sql_of(std::optional<int>{}).null);
    CHECK(sql_of(std::optional<int>{}).kind == SqlValue::Kind::integer);
    CHECK(sql_of(true).kind == SqlValue::Kind::boolean);
    CHECK(sql_of(1.5f).real == 1.5);
    CHECK(sql_of(static_cast<const char*>(nullptr)).null);
    CHECK_EQ(why(CHECK_THROWS(jumper::Error, sql_of(std::numeric_limits<std::uint64_t>::max())).get()), "JUMPER-SQL-0001 value");
}
void what_cannot_be_sent() {
    const auto refused = [](const sql_call& call) { return why(CHECK_THROWS(jumper::Error, compose(call)).get()); };
    CHECK_EQ(refused(statement("select :id")), "JUMPER-SQL-0001 value_missing");
    CHECK_EQ(refused(statement("select $1")), "JUMPER-SQL-0001 text");
    sql_call unused = statement("select 1");
    give(unused, "id", 1);
    CHECK_EQ(refused(unused), "JUMPER-SQL-0001 value_unused");
    sql_call empty = statement("select 1 where 1 in (:ids)");
    give(empty, "ids", std::vector<int>{});
    CHECK_EQ(refused(empty), "JUMPER-SQL-0001 empty_list");
    sql_call zero = statement("select :a");
    give(zero, "a", std::string("a\0b", 3));
    const auto error = CHECK_THROWS(jumper::Error, compose(zero));
    CHECK_EQ(why(error.get()), "JUMPER-SQL-0001 value");
    CHECK_EQ(why(error.get(), "name"), "JUMPER-SQL-0001 a");
    sql_call limit = statement("select 1");
    CHECK_EQ(why(CHECK_THROWS(jumper::Error, jumper::detail::sql_limit(limit, std::chrono::seconds{0})).get()), "JUMPER-SQL-0001 limit");
}
void a_part_that_is_off() {
    sql_call call = statement(jumper::Sql("select 1") + jumper::Sql::when(false, " where a = :a"));
    give(call, "a", 1);
    const sent made = compose(call);
    CHECK_EQ(made.text, "select 1");
    CHECK(made.values.empty());
}
void fields_of_a_struct() {
    using namespace jumper::detail;
    sql_call call = statement("insert into f values (:name, :description, :stock)");
    const Fruit pear{3, "Pear", std::nullopt, 1.5, 4};
    sql_bind_fields(call, shape_of<Fruit>(), mark_of<Fruit>(), type_name<Fruit>(), &pear);
    sent made = compose(call); // The fields that the text does not name are not sent.
    CHECK_EQ(made.values.size(), 3u);
    CHECK_EQ(made.values[0].text, "Pear");
    CHECK(made.values[1].null);
    CHECK(made.values[1].kind == SqlValue::Kind::text);
    CHECK(made.values[2].width == 4);
    give(call, "name", "Plum"); // A `param` goes before a field.
    CHECK_EQ(compose(call).values[0].text, "Plum");
    const Tagged tagged{"a", {"b"}};
    sql_bind_fields(call, shape_of<Tagged>(), mark_of<Tagged>(), type_name<Tagged>(), &tagged);
    CHECK_EQ(why(CHECK_THROWS(jumper::Error, compose(call)).get()), "JUMPER-SQL-0001 value_missing"); // The first struct is gone.
    sql_call list = statement("select :tags");
    sql_bind_fields(list, shape_of<Tagged>(), mark_of<Tagged>(), type_name<Tagged>(), &tagged);
    CHECK_EQ(why(CHECK_THROWS(jumper::Error, compose(list)).get()), "JUMPER-SQL-0001 value");
}

// ---- Rows.

jumper::SqlColumn column(std::string name, SqlValue::Kind kind, unsigned char width = 8) { return {.name = std::move(name), .type = "a_type", .kind = kind, .width = width}; }
SqlValue null(SqlValue::Kind kind) {
    SqlValue made;
    made.kind = kind;
    return made;
}
SqlValue whole(std::int64_t value) { return jumper::detail::sql_of(value); }
SqlValue real(double value) { return jumper::detail::sql_of(value); }
SqlValue text(std::string value, SqlValue::Kind kind = SqlValue::Kind::text) {
    SqlValue made = jumper::detail::sql_of(value);
    made.kind = kind;
    return made;
}
jumper::detail::sql_result fruits() {
    using K = SqlValue::Kind;
    jumper::detail::sql_result made;
    made.answer.columns = {column("ID", K::integer), column("name", K::text), column("description", K::text), column("price", K::real), column("stock", K::integer, 4), column("extra", K::other)};
    made.answer.rows.push_back({whole(1), text("Apple"), text(""), real(1.29), whole(-3), null(K::other)});
    made.answer.rows.push_back({whole(2), text("Pear"), null(K::text), null(K::real), whole(4), null(K::other)});
    return made;
}
template <class T> std::vector<T> read(const jumper::detail::sql_result& from) {
    if constexpr (jumper::detail::described<T>) return jumper::detail::sql_list<T>(from, jumper::detail::sql_reader_of<T>(jumper::detail::mark_of<T>()));
    else return jumper::detail::sql_list<T>(from, jumper::detail::sql_reader_of<T>({}));
}
void rows_as_structs() {
    const std::vector<Fruit> all = read<Fruit>(fruits());
    CHECK_EQ(all.size(), 2u);
    CHECK_EQ(all[0].id, 1);
    CHECK_EQ(all[0].description.value_or("none"), "");
    CHECK_EQ(all[0].price.value_or(0), 1.29);
    CHECK_EQ(all[0].stock, -3);
    CHECK(!all[1].description && !all[1].price);
}
void rows_that_do_not_fit() {
    using K = SqlValue::Kind;
    const auto refused = [](const jumper::detail::sql_result& from) { return why(CHECK_THROWS(jumper::Error, read<Fruit>(from)).get(), "why"); };
    auto missing = fruits();
    missing.answer.columns[4].name = "stocks";
    missing.answer.rows.clear(); // The columns are checked also when there is no row.
    CHECK_EQ(refused(missing), "JUMPER-SQL-0002 missing");
    auto kind = fruits();
    kind.answer.columns[3].kind = K::decimal;
    CHECK_EQ(refused(kind), "JUMPER-SQL-0002 kind");
    auto twice = fruits();
    twice.answer.columns[5].name = "Name";
    CHECK_EQ(refused(twice), "JUMPER-SQL-0002 twice");
    auto empty = fruits();
    empty.answer.rows[1][1] = null(K::text);
    CHECK_EQ(refused(empty), "JUMPER-SQL-0002 null");
    auto large = fruits();
    large.answer.rows[1][4] = whole(3000000000);
    CHECK_EQ(refused(large), "JUMPER-SQL-0002 range");
    auto odd = fruits();
    odd.answer.rows[0][2] = text("infinity", K::other); // Never read as empty, also by a std::optional.
    CHECK_EQ(refused(odd), "JUMPER-SQL-0002 kind");
}
template <class T> std::string one_value(SqlValue::Kind kind, SqlValue value, unsigned char width = 8) {
    jumper::detail::sql_result from;
    from.answer.columns = {column("n", kind, width)};
    from.answer.rows.push_back({std::move(value)});
    try {
        if constexpr (std::is_same_v<T, std::string>) return read<T>(from).front();
        else return std::to_string(read<T>(from).front());
    } catch (const jumper::Error& failed) { return why(&failed, "why"); }
}
void one_value_of_each_kind() {
    using K = SqlValue::Kind;
    constexpr auto least = std::numeric_limits<std::int64_t>::min(), most = std::numeric_limits<std::int64_t>::max();
    CHECK_EQ(one_value<long long>(K::integer, whole(least)), std::to_string(least));
    CHECK_EQ(one_value<int>(K::integer, whole(-2147483648LL)), "-2147483648");
    CHECK_EQ(one_value<int>(K::integer, whole(-2147483649LL)), "JUMPER-SQL-0002 range");
    CHECK_EQ(one_value<unsigned>(K::integer, whole(4294967295LL)), "4294967295");
    CHECK_EQ(one_value<unsigned>(K::integer, whole(-1)), "JUMPER-SQL-0002 range");
    CHECK_EQ(one_value<unsigned long long>(K::integer, whole(-1)), "JUMPER-SQL-0002 range");
    CHECK_EQ(one_value<double>(K::integer, whole(4)), std::to_string(4.0));
    CHECK_EQ(one_value<double>(K::integer, whole(most)), "JUMPER-SQL-0002 range"); // No double holds it.
    CHECK_EQ(one_value<double>(K::decimal, text("1.5", K::decimal)), "JUMPER-SQL-0002 kind");
    CHECK_EQ(one_value<std::string>(K::decimal, text("10.50", K::decimal)), "10.50");
    CHECK_EQ(one_value<float>(K::real, real(1.5)), "JUMPER-SQL-0002 kind");
    CHECK_EQ(one_value<float>(K::real, real(1.5), 4), std::to_string(1.5));
    CHECK_EQ(one_value<long long>(K::integer, null(K::integer)), "JUMPER-SQL-0002 null");
    CHECK_EQ(why(CHECK_THROWS(jumper::Error, read<long long>(fruits())).get(), "why"), "JUMPER-SQL-0002 columns");
}
void a_row_function() {
    using namespace jumper::detail;
    const auto from = fruits();
    const auto reader = sql_reader_with<std::string>([](const jumper::SqlRow& row) { return row.get<std::string>("NAME") + row.get<std::optional<std::string>>("description").value_or("-"); });
    CHECK_EQ(sql_list<std::string>(from, reader)[1], "Pear-");
    const jumper::SqlRow row(from, 0);
    CHECK_EQ(why(CHECK_THROWS(jumper::Error, row.get<int>("nothing")).get(), "why"), "JUMPER-SQL-0002 missing");
    CHECK_EQ(why(CHECK_THROWS(jumper::Error, row.get<std::optional<long long>>("name")).get(), "why"), "JUMPER-SQL-0002 kind");
    CHECK(row.get<SqlValue>("extra").null);
    CHECK_EQ(why(CHECK_THROWS(jumper::Error, sql_single<std::string>(from, reader)).get(), "found"), "JUMPER-SQL-0003 several");
    CHECK_EQ(why(CHECK_THROWS(jumper::Error, sql_single<std::string>({}, reader)).get(), "found"), "JUMPER-SQL-0003 0");
    CHECK(!sql_optional<std::string>({}, reader));
}
} // namespace jt

int main(int argc, char** argv) {
    return check::run(argc, argv,
                      {{"names", jt::names},
                       {"quotes", jt::quotes},
                       {"comments", jt::comments},
                       {"the first word", jt::first_word},
                       {"values and text stay apart", jt::values_and_text_stay_apart},
                       {"kinds", jt::kinds},
                       {"what cannot be sent", jt::what_cannot_be_sent},
                       {"a part that is off", jt::a_part_that_is_off},
                       {"fields of a struct", jt::fields_of_a_struct},
                       {"rows as structs", jt::rows_as_structs},
                       {"rows that do not fit", jt::rows_that_do_not_fit},
                       {"one value of each kind", jt::one_value_of_each_kind},
                       {"a row function", jt::a_row_function}});
}
