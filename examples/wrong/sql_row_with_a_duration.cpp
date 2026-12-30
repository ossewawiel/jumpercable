// expect: jumper: a field of this struct is a std::vector, a duration or another struct, and no column of a row fills one
#include <jumper/sql/sql.hpp>

#include <chrono>
#include <optional>

struct Job {
    long long id = 0;
    std::optional<std::chrono::seconds> took;
};
constexpr auto describe(jumper::type<Job>) {
    using namespace jumper;
    return fields(field<&Job::id>(), field<&Job::took>());
}

std::optional<Job> one(jumper::SqlClient& db, long long id) {
    return db.sql("select id, took from jobs where id = :id").param("id", id).query<Job>().optional(); // wrong
}
