// expect: jumper: a field of this struct is a std::vector, a duration or another struct, and no column of a row fills one
#include <jumper/sql/sql.hpp>

#include <string>
#include <vector>

struct Address {
    std::string city;
};
constexpr auto describe(jumper::type<Address>) {
    using namespace jumper;
    return fields(field<&Address::city>());
}
struct Owner {
    long long id = 0;
    Address address;
};
constexpr auto describe(jumper::type<Owner>) {
    using namespace jumper;
    return fields(field<&Owner::id>(), field<&Owner::address>());
}

jumper::Task<std::vector<Owner>> all(jumper::AwaitingSqlClient& db) {
    co_return co_await db.sql("select id, city from owners").query<Owner>().list(); // wrong
}
