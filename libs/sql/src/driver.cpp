// What a session does that has only `run`: see <jumper/sql/driver.hpp>.
#include "statement.hpp"

#include <utility>

namespace jumper {
namespace {
SqlFailure not_offered(const char* what) {
    return detail::sql_failure(SqlFailure::Kind::statement_refused, true, std::string("this driver has no ") + what);
}
} // namespace

Task<SqlAnswer> SqlSession::run_script(std::string) {
    SqlAnswer answer;
    answer.failure = not_offered("way to run a text with several statements");
    answer.after = SqlAnswer::After::idle; // Nothing was sent.
    co_return answer;
}
Task<bool> SqlSession::give_up() { co_return false; }
Task<SqlAnswer> SqlSession::reset() { co_return SqlAnswer{}; }
bool SqlSession::usable() noexcept { return true; }
Task<SqlLock> SqlSession::try_lock(std::string) { co_return SqlLock{false, not_offered("lock")}; }
Task<SqlLock> SqlSession::unlock(std::string) { co_return SqlLock{false, not_offered("lock")}; }

} // namespace jumper
