// expect: jumper: this connection goes back before its statement runs. Keep it first: jumper::AwaitingSqlConnection one = co_await db.connection();
#include <jumper/async/async.hpp>
#include <jumper/sql/sql.hpp>

jumper::Task<> ping(jumper::AwaitingSqlClient& db) {
    co_await (co_await db.connection()).sql("select 1").update(); // wrong
}
