// Task: handle a failure of the database (DATA-03, DATA-04, DATA-05, CTX-05). A failure.
//
// Every failure arrives as a jumper::Error. Its code says which kind it is, and its first fault carries what the
// database said: the code of the vendor as `sqlstate`, and the name of the rule that was broken as `constraint`.
// Catch the kind that the caller can do something about, and let every other one pass: the web answers 500 for it,
// and shows the client no word of the database.
#include <jumper/jumper.hpp>
#include <jumper/postgres/postgres.hpp>
#include <jumper/sql/sql.hpp>
#include <jumper/web/web.hpp>

#include <chrono>
#include <string>

struct NewAccount {
    std::string email;
    std::string name;
    std::string born; // "2010-09-07": a date is a text in 0.1, and the statement casts it
};
constexpr auto describe(jumper::type<NewAccount>) {
    using namespace jumper;
    return fields(field<&NewAccount::email>(not_blank), field<&NewAccount::name>(not_blank), field<&NewAccount::born>(not_blank));
}

struct Pairs {
    long long pairs = 0;
};
constexpr auto describe(jumper::type<Pairs>) { return jumper::fields(jumper::field<&Pairs::pairs>()); }

class Accounts {
public:
    explicit Accounts(jumper::SqlClient& db) : db_(db) {}

    // 1. Two kinds that the caller expects. The table has `constraint account_email unique (email)`, and `born` is a
    // date: a text that is no date fails in the database, where the statement casts it.
    jumper::Response add(NewAccount account) {
        try {
            db_.sql("insert into account (email, name, born) values (:email, :name, :born::date)").param_source(account).update();
        } catch (const jumper::Error& error) {
            // The database cannot take a value. That is the caller's mistake only where the handler knows which value
            // it is. `born` is the one text that the statement casts, and PostgreSQL has three codes for a text that
            // is no date: 22007 for "soon", 22008 for 2026-02-30, and 22009 for 2026-01-01+99. Every other
            // case passes on as the fault that it is: a name that is too long for its column has 22001.
            if (error.code() == jumper::codes::value_refused) {
                const jumper::Fault::Detail* state = error.faults().front().detail("sqlstate");
                if (state && (state->value == "22007" || state->value == "22008" || state->value == "22009"))
                    throw jumper::Problem{400, "The birthday is no date."};
                throw;
            }
            if (error.code() != jumper::codes::duplicate_key) throw;
            // error.report() is, in the log and never in an answer:
            //   JUMPER-SQL-0005: the database refused the statement: a value is there already
            //     constraint=account_email sqlstate=23505 answered=yes
            // It also has `said`, the database's own sentence, which is left out here.
            const jumper::Fault::Detail* rule = error.faults().front().detail("constraint");
            throw jumper::Problem{409, rule && rule->value == "account_email" ? "This address has an account already." : "The account is there already."};
        }
        return jumper::Response{201};
    }

    // 2. A statement with a time limit of its own. Past it, the library asks the database to give the statement up,
    // and the call throws jumper::Error with jumper::codes::statement_timeout when the database has answered. The
    // connection serves nobody else before that (DATA-05).
    Pairs count_slowly() {
        using namespace std::chrono_literals;
        try {
            return {db_.sql("select count(*) from account a, account b").timeout(2s).query<long long>().single()};
        } catch (const jumper::Error& error) {
            if (error.code() != jumper::codes::statement_timeout) throw;
            throw jumper::Problem{503, "The count takes too long right now."};
        }
    }
    // The request has a time limit too: `server.request-timeout`. A statement never runs longer than what is left of it
    // (CTX-05). When that limit ends the statement, the call ends as every wait of the request does: with
    // jumper::Cancelled, which nobody catches, and the server answers 503. The database is asked to give up the same way.

    // 3. Nothing to catch: every connection of the pool is in use, and none came free in time. The report says how many
    // there are, so the reader knows whether the pool is small or a connection is held too long (DATA-04):
    //   JUMPER-SQL-0012: no connection came free in 30s: the pool has 10 connections, and 10 are in use
    //     size=10 in_use=10 opening=0 waiting=3 waited=30s limit=10
    // 4. Nothing to catch either: the connection broke while the statement ran. The call throws
    // jumper::codes::lost_connection, the pool drops that connection, and the next call gets another one. The library
    // repeats nothing: only the caller knows whether the statement may run twice.
    // 5. Nothing to catch either: the answer to a statement is larger than `jumper.datasource.max-answer-size`, 10MB. The
    // driver reads no further, the pool drops that connection, and the call throws jumper::codes::answer_too_large:
    //   JUMPER-SQL-0018: the answer to a statement is larger than jumper.datasource.max-answer-size
    //     limit=10485760 answered=no
    // It is a fault of the program: a statement whose answer grows with the table needs a `limit`.

private:
    jumper::SqlClient& db_;
};

void accounts(jumper::Registry& app) {
    app.add<Accounts>(jumper::deps<jumper::SqlClient>{});
    jumper::routes(app, [](jumper::Routes<Accounts>& r) {
        r.route<"POST /accounts">(&Accounts::add);
        r.route<"GET /accounts/pairs">(&Accounts::count_slowly);
    });
}

int main(int argc, char** argv) {
    return jumper::run(argc, argv, jumper::starters::async, jumper::starters::web, jumper::starters::sql, jumper::starters::postgres, accounts);
}
