#include "driver.hpp"

#include "address.hpp"
#include "socket.hpp"
#include "values.hpp"

#include "base/src/text.hpp"
#include "sql/src/pool.hpp"

#ifndef _WIN32
#include <cerrno>
#include <netdb.h>
#include <sys/socket.h>
#endif

#include <libpq-fe.h>

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <new>
#include <optional>
#include <unordered_map>
#include <utility>

namespace jumper::detail {
namespace {

using After = SqlAnswer::After;
using Kind = SqlFailure::Kind;

SqlFailure failure(Kind kind, bool answered, std::string said) {
    SqlFailure made;
    made.kind = kind;
    made.answered = answered;
    made.said = std::move(said);
    while (!made.said.empty() && (made.said.back() == '\n' || made.said.back() == ' ')) made.said.pop_back();
    return made;
}
SqlAnswer failed(SqlFailure what, After after) {
    SqlAnswer made;
    made.failure = std::move(what);
    made.after = after;
    return made;
}

struct end_connection {
    void operator()(PGconn* one) const noexcept { PQfinish(one); }
};
struct end_cancel {
    void operator()(PGcancelConn* one) const noexcept { PQcancelFinish(one); }
};
struct end_result {
    void operator()(PGresult* one) const noexcept { PQclear(one); }
};
using connection = std::unique_ptr<PGconn, end_connection>;
using result = std::unique_ptr<PGresult, end_result>;

std::string field_of(const PGresult* from, int field) {
    const char* const text = PQresultErrorField(from, field);
    return text == nullptr ? std::string{} : std::string{text};
}

// ---- One session.

class session final : public SqlSession {
public:
    // postgres.hpp promises these three numbers. So a row and a column cost the same with every compiler.
    static constexpr std::size_t most_prepared = 256, size_of_row = 24, size_of_column = 64;

    // How many rows the client library collects before the driver takes them and counts their size. One row comes whole,
    // whatever its size.
    static constexpr int rows_at_once = 16;

    session(std::unique_ptr<watched_socket> socket, connection made, std::size_t largest_answer)
        : socket_(std::move(socket)), connection_(std::move(made)), cancel_(PQcancelCreate(connection_.get())), largest_answer_(largest_answer) {
        // The client library drops a message that nobody asked for, and tells only this function.
        PQsetNoticeReceiver(connection_.get(), [](void* mine, const PGresult* notice) {
            if (field_of(notice, PG_DIAG_MESSAGE_PRIMARY).find("arrived from server while idle") != std::string::npos) static_cast<session*>(mine)->out_of_turn_ = true;
        }, this);
    }
    session(const session&) = delete;
    session& operator=(const session&) = delete;

    // Sets what the login or a reset left otherwise. Nothing: every setting is right.
    Task<std::optional<SqlFailure>> set_up() {
        struct setting {
            const char *name, *value;
        };
        for (const setting one : {setting{"TimeZone", "UTC"}, setting{"DateStyle", "ISO, YMD"}, setting{"client_encoding", "UTF8"}, setting{"standard_conforming_strings", "on"}}) {
            const auto differs = [&] {
                const char* const now = PQparameterStatus(connection_.get(), one.name);
                return now == nullptr || std::string_view(now) != one.value;
            };
            if (!differs()) continue;
            const SqlAnswer answer = co_await plain(std::string("set ") + one.name + " = '" + one.value + "'");
            if (answer.failure) co_return answer.failure;
            if (differs()) co_return failure(Kind::cannot_connect, false, std::string("the server does not take the setting ") + one.name);
        }
        co_return std::nullopt;
    }

    Task<SqlAnswer> run(std::string text, std::vector<SqlValue> values) override {
        std::vector<Oid> types;
        std::vector<std::string> texts;
        types.reserve(values.size());
        texts.reserve(values.size());
        for (const SqlValue& value : values) {
            const auto type = postgres_type_of(value);
            if (!type) co_return refused("the thin slice sends no value of this kind: a time or bytes");
            types.push_back(*type);
            texts.push_back(value.null ? std::string{} : postgres_text_of(value));
            if (texts.back().find('\0') != std::string::npos) co_return refused("a text with a zero byte");
        }
        if (values.size() > 65535) co_return refused("a statement takes at most 65535 values");
        std::vector<const char*> places;
        places.reserve(values.size());
        for (std::size_t at = 0; at < values.size(); ++at) places.push_back(values[at].null ? nullptr : texts[at].c_str());
        const int count = static_cast<int>(values.size());

        const bool in_transaction = PQtransactionStatus(connection_.get()) != PQTRANS_IDLE;
        for (bool again = false;; again = true) {
            std::string key(reinterpret_cast<const char*>(types.data()), types.size() * sizeof(Oid));
            key += text;
            auto known = prepared_.find(key);
            if (known == prepared_.end()) {
                if (prepared_.size() >= most_prepared)
                    forget(std::min_element(prepared_.begin(), prepared_.end(), [](const auto& one, const auto& other) { return one.second.last_use < other.second.last_use; }));
                while (!to_close_.empty()) { // The server takes this in a failed transaction too, and for a name that it does not have.
                    if (PQsendClosePrepared(connection_.get(), to_close_.back().c_str()) == 0) co_return not_sent();
                    SqlAnswer closed = co_await read_answer(0);
                    if (closed.failure) co_return closed;
                    to_close_.pop_back();
                }
                std::string name = "jumper_" + std::to_string(++last_name_);
                if (PQsendPrepare(connection_.get(), name.c_str(), text.c_str(), count, types.data()) == 0) co_return not_sent();
                SqlAnswer answer = co_await read_answer(0);
                if (answer.failure) {
                    if (answer.failure->kind == Kind::timeout) to_close_.push_back(std::move(name)); // It may have come in the moment after.
                    co_return answer;
                }
                known = prepared_.emplace(std::move(key), kept{std::move(name), 0}).first;
            }
            known->second.last_use = ++uses_;
            if (PQsendQueryPrepared(connection_.get(), known->second.name.c_str(), count, places.data(), nullptr, nullptr, 0) == 0) co_return not_sent();
            SqlAnswer answer = co_await read_answer(largest_answer_);
            if (prepares_ != prepares::nothing) whole_reset_ = true; // The caller has changed what is prepared.
            if (prepares_ == prepares::less) {
                prepared_.clear();
                to_close_.clear();
                co_return answer;
            }
            if (!answer.failure || !is_refused(known->second.name, *answer.failure)) co_return answer;
            forget(known); // Also when the refusal came from inside. At worst the text is prepared once more.
            // The statement did not run. Inside a transaction the failure has ended that too, so there the caller hears of it.
            if (again || in_transaction || is_from_inside_ || may_run_another(text)) co_return answer;
        }
    }

    Task<bool> give_up() override {
        // This may run on another thread than the call that it ends. So it touches nothing but the request, which was made at
        // the login: making one reads the connection.
        PGcancelConn* const request = cancel_.get();
        if (request == nullptr) co_return false;
        struct ready_again {
            PGcancelConn* of;
            ~ready_again() { PQcancelReset(of); } // It closes the socket, and keeps what the next request needs.
        } const at_the_end{request};
        watched_socket socket; // Destroyed before that.
        if (PQcancelStart(request) == 0) co_return false;
        for (PostgresPollingStatusType step = PGRES_POLLING_WRITING; step != PGRES_POLLING_OK;) {
            if (step == PGRES_POLLING_FAILED) co_return false;
            co_await socket.ready(PQcancelSocket(request), step == PGRES_POLLING_READING ? wanted::read : wanted::write);
            socket.let_go(); // The next step may close the socket, and open another with the same number.
            step = PQcancelPoll(request);
        }
        co_return true; // The server has closed the connection of the request.
    }

    Task<SqlAnswer> reset() override {
        // `discard all` without `deallocate all` and `discard plans`, unless a caller has changed what is prepared (D-86).
        SqlAnswer answer = co_await plain(whole_reset_ ? "discard all"
                                                       : "close all; set session authorization default; reset all; unlisten *; select pg_advisory_unlock_all(); discard temp; discard sequences");
        if (answer.failure || answer.after != After::idle) co_return answer;
        if (whole_reset_) {
            prepared_.clear();
            to_close_.clear();
            whole_reset_ = false;
        }
        if (auto failure = co_await set_up()) co_return failed(std::move(*failure), After::lost);
        co_return answer;
    }

    bool usable() noexcept override {
        // What came while nobody asked: a notice, a setting that changed, or the farewell of the server.
        for (int look = 0; look < 16; ++look) {
            char one = 0;
            const auto socket = PQsocket(connection_.get());
            if (socket < 0 || PQstatus(connection_.get()) != CONNECTION_OK) return false;
            if (PQisBusy(connection_.get()) != 0 || out_of_turn_) return false; // It also reads what came together with the last answer.
#ifdef _WIN32
            const int came = recv(static_cast<SOCKET>(socket), &one, 1, MSG_PEEK);
            if (came < 0) return WSAGetLastError() == WSAEWOULDBLOCK;
#else
            const auto came = recv(socket, &one, 1, MSG_PEEK | MSG_DONTWAIT);
            if (came < 0) return errno == EAGAIN || errno == EWOULDBLOCK;
#endif
            if (came == 0 || PQconsumeInput(connection_.get()) == 0 || PQisBusy(connection_.get()) != 0) return false;
            if (PQtransactionStatus(connection_.get()) != PQTRANS_IDLE) return false;
        }
        return false; // Somebody who talks without end is no database.
    }

private:
    // Nothing was sent, so the transaction is as it was.
    SqlAnswer refused(std::string said) const { return failed(failure(Kind::statement_refused, true, std::move(said)), state()); }
    SqlAnswer lost(std::string said) { return failed(failure(Kind::lost_connection, false, std::move(said)), After::lost); }
    SqlAnswer not_sent() { return lost(PQerrorMessage(connection_.get())); }

    // One statement of the driver's own, without values.
    Task<SqlAnswer> plain(std::string text) {
        if (PQsendQuery(connection_.get(), text.c_str()) == 0) co_return not_sent();
        co_return co_await read_answer(0);
    }

    // What the driver keeps for one text.
    struct kept {
        std::string name;
        std::uint64_t last_use;
    };
    using kept_ones = std::unordered_map<std::string, kept>;
    void forget(kept_ones::iterator one) {
        to_close_.push_back(std::move(one->second.name));
        prepared_.erase(one);
    }
    // `explain execute` and `create table as execute` work out their arguments, and then PostgreSQL refuses the statement of the caller
    // with the same words and no context. No text has that command without the word. One that only names it costs a failure, and
    // that is better than work done twice.
    static bool may_run_another(std::string_view text) { return lowered(text).find("execute") != std::string::npos; }
    // Whether the kept statement may be the one that the server refused.
    bool is_refused(std::string_view name, const SqlFailure& why) const {
        if (why.sqlstate != "26000") return has_other_columns_;
        const std::size_t at = why.said.find(name); // The name stands in every language. `execute` of a caller names another one.
        const std::size_t end = at + name.size();
        return at != std::string::npos && (end == why.said.size() || why.said[end] < '0' || why.said[end] > '9');
    }

    After state() const noexcept {
        if (PQstatus(connection_.get()) != CONNECTION_OK) return After::lost;
        switch (PQtransactionStatus(connection_.get())) {
        case PQTRANS_IDLE: return After::idle;
        case PQTRANS_INTRANS: return After::in_transaction;
        case PQTRANS_INERROR: return After::failed_transaction;
        default: return After::lost;
        }
    }

    // Sends what is left of the statement, and reads the whole answer. `largest` is in bytes, and 0 is no limit.
    Task<SqlAnswer> read_answer(std::size_t largest) {
        has_other_columns_ = is_from_inside_ = false;
        prepares_ = prepares::nothing;
        PGconn* const on = connection_.get();
        static_cast<void>(PQsetChunkedRowsMode(on, rows_at_once)); // So a large answer stops at the limit, and does not hold the loop.
        for (int left = PQflush(on); left != 0; left = PQflush(on)) {
            if (left < 0) co_return not_sent();
            co_await socket_->ready(PQsocket(on), wanted::either);
            if (PQconsumeInput(on) == 0) co_return not_sent(); // The server may not read on before somebody reads what it says.
        }
        SqlAnswer answer;
        std::size_t size = 0;
        bool answered = false;
        for (;;) {
            while (PQisBusy(on) != 0) {
                co_await socket_->ready(PQsocket(on), wanted::read);
                if (PQconsumeInput(on) != 0) continue;
                if (PQstatus(on) == CONNECTION_OK) co_return not_sent();
                break; // Closed. The next result says why.
            }
            const result one(PQgetResult(on));
            if (!one) break;
            answered = true;
            switch (PQresultStatus(one.get())) {
            case PGRES_EMPTY_QUERY:
            case PGRES_COMMAND_OK: count_rows(answer, one.get()); break;
            case PGRES_TUPLES_CHUNK:
            case PGRES_TUPLES_OK:
                if (!take_rows(answer, one.get(), size)) co_return lost("the server sent something that is no value of its type");
                if (largest != 0 && size > largest) co_return failed(failure(Kind::answer_too_large, false, "the driver read no further"), After::lost);
                count_rows(answer, one.get());
                break;
            case PGRES_COPY_IN:
            case PGRES_COPY_OUT:
            case PGRES_COPY_BOTH: co_return failed(failure(Kind::statement_refused, true, "a statement that wants data from the program, or sends it a stream"), After::lost);
            default:
                if (!answer.failure) answer.failure = failure_of_result(one.get());
            }
        }
        // The library passes over some nonsense in silence, and then there is no result at all.
        if (!answered) co_return lost("the server ended a statement without an answer");
        answer.after = answer.failure && answer.failure->kind == Kind::lost_connection ? After::lost : state();
        if (answer.failure) {
            answer.rows.clear();
            answer.affected = 0;
        } else if (answer.after == After::lost) answer.failure = failure(Kind::lost_connection, false, PQerrorMessage(on));
        co_return answer;
    }

    void count_rows(SqlAnswer& answer, PGresult* from) {
        const std::string_view what = PQcmdStatus(from);
        if (what == "PREPARE") prepares_ = prepares::more; // `PREPARE TRANSACTION` is another command.
        if (what.starts_with("DEALLOCATE") || what.starts_with("DISCARD")) prepares_ = prepares::less;
        for (const std::string_view writes : {"INSERT ", "UPDATE ", "DELETE ", "MERGE "})
            if (what.starts_with(writes)) answer.affected = std::strtoll(PQcmdTuples(from), nullptr, 10);
    }
    static bool take_rows(SqlAnswer& answer, const PGresult* from, std::size_t& size) {
        const int columns = PQnfields(from), rows = PQntuples(from);
        if (answer.columns.empty()) {
            answer.columns.reserve(static_cast<std::size_t>(columns));
            for (int at = 0; at < columns; ++at) answer.columns.push_back(postgres_column(PQfname(from, at), PQftype(from, at)));
        }
        if (answer.columns.size() != static_cast<std::size_t>(columns)) return false;
        for (int row = 0; row < rows; ++row) {
            std::vector<SqlValue>& to = answer.rows.emplace_back(answer.columns.size());
            size += size_of_row + answer.columns.size() * size_of_column; // A row without a column costs memory too.
            for (int at = 0; at < columns; ++at) {
                const SqlColumn& column = answer.columns[static_cast<std::size_t>(at)];
                SqlValue& value = to[static_cast<std::size_t>(at)];
                if (PQgetisnull(from, row, at) != 0) {
                    value.kind = column.kind;
                    value.width = column.width;
                    continue;
                }
                const auto length = static_cast<std::size_t>(PQgetlength(from, row, at));
                size += length;
                if (PQfformat(from, at) != 0 || !read_postgres_value(column, {PQgetvalue(from, row, at), length}, value)) return false;
            }
        }
        return true;
    }

    SqlFailure failure_of_result(const PGresult* from) {
        SqlFailure made;
        made.sqlstate = field_of(from, PG_DIAG_SQLSTATE);
        made.said = field_of(from, PG_DIAG_MESSAGE_PRIMARY);
        if (made.said.empty()) made = failure(Kind::other, false, PQresultErrorMessage(from));
        made.constraint = field_of(from, PG_DIAG_CONSTRAINT_NAME);
        if (made.sqlstate.empty()) { // The client library itself: the connection closed, or the server broke the protocol.
            made.kind = Kind::lost_connection;
            return made;
        }
        made.kind = postgres_failure_kind(made.sqlstate);
        made.answered = made.sqlstate != "08007" && made.sqlstate != "40003";
        has_other_columns_ = made.sqlstate == "0A000" && field_of(from, PG_DIAG_SOURCE_FUNCTION) == "RevalidateCachedQuery";
        // The same codes come from what a statement runs, and sending that again would do its work twice. A function, a procedure
        // and a `do` block say where they were, the innermost first. With `log_parameter_max_length_on_error` the server also names
        // the values of a statement that never began. In another language this is not known, and the caller hears of it once.
        const std::string context = field_of(from, PG_DIAG_CONTEXT);
        is_from_inside_ = !context.empty() && !context.starts_with("unnamed portal with parameters: ");
        return made;
    }

    std::unique_ptr<watched_socket> socket_;
    connection connection_;
    const std::unique_ptr<PGcancelConn, end_cancel> cancel_; // Only `give_up` uses it. Null: there was no memory.
    const std::size_t largest_answer_;
    // Each text is prepared on its first use, and has a name from then on. The key is the types of the values and the text.
    kept_ones prepared_;
    std::vector<std::string> to_close_; // Forgotten here, and the server may still hold them. They go before the next one comes.
    std::uint64_t last_name_ = 0, uses_ = 0;
    bool whole_reset_ = false; // A caller has changed what is prepared, so the next reset clears everything.
    // Of the last answer.
    enum class prepares : unsigned char { nothing, more, less } prepares_ = prepares::nothing;
    bool has_other_columns_ = false, is_from_inside_ = false;
    bool out_of_turn_ = false; // The server said something that belongs to no statement.
};

// ---- Opening one.

struct found_host {
    std::vector<std::string> ips;
    std::string said;
};
found_host look_up(const std::string& host) { // It blocks.
    addrinfo hints{};
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* first = nullptr;
    found_host found;
    if (const int failed = getaddrinfo(host.c_str(), nullptr, &hints, &first); failed != 0) {
        found.said = "the host " + host + " is not known: " + gai_strerror(failed);
        return found;
    }
    const std::unique_ptr<addrinfo, void (*)(addrinfo*)> all(first, [](addrinfo* one) { freeaddrinfo(one); });
    for (const addrinfo* one = first; one != nullptr && found.ips.size() < 8; one = one->ai_next) {
        char text[64];
        if (getnameinfo(one->ai_addr, static_cast<socklen_t>(one->ai_addrlen), text, sizeof text, nullptr, 0, NI_NUMERICHOST) == 0) found.ips.emplace_back(text);
    }
    if (found.ips.empty()) found.said = "the host " + host + " has no address";
    return found;
}

SqlOpened no_connection(const char* stage, std::string said, std::string fix = {}) {
    SqlOpened made;
    made.failure = failure(Kind::cannot_connect, false, std::move(said));
    made.failure->stage = stage;
    made.failure->fix = std::move(fix);
    return made;
}

} // namespace

SqlDialect postgres_driver::dialect() const noexcept {
    return {.marker = SqlDialect::Marker::dollar_number, .dollar_quotes = true, .escape_strings = true, .nested_comments = true};
}
std::vector<Fault> postgres_driver::check(const SqlAddress& address) const { return read_postgres_address(address).faults; }

Task<SqlOpened> postgres_driver::open(SqlAddress address) {
    const postgres_address where = read_postgres_address(address);
    if (!where.faults.empty()) co_return no_connection("address", where.faults.front().reason, where.faults.front().fix);
    const found_host found = co_await blocking([host = where.host] { return look_up(host); });
    if (found.ips.empty()) co_return no_connection("address", found.said);

    connection on(PQconnectStart(postgres_connection_string(where, found.ips, address.username, address.password).c_str()));
    if (!on) throw std::bad_alloc{};
    // The library would write a notice to the error stream of the process.
    PQsetNoticeReceiver(on.get(), [](void*, const PGresult*) {}, nullptr);
    auto socket = std::make_unique<watched_socket>();
    bool logs_in = false; // From here on the server has answered.
    PostgresPollingStatusType step = PQstatus(on.get()) == CONNECTION_BAD ? PGRES_POLLING_FAILED : PGRES_POLLING_WRITING;
    while (step != PGRES_POLLING_OK) {
        if (step == PGRES_POLLING_FAILED) {
            const std::string said = PQerrorMessage(on.get());
            const bool wants_plain_text = said.find("cleartext password") != std::string::npos;
            co_return no_connection(logs_in ? "login" : "connect", said, wants_plain_text ? "the server asks for the password as plain text. Set scram-sha-256 at the server" : "");
        }
        co_await socket->ready(PQsocket(on.get()), step == PGRES_POLLING_READING ? wanted::read : wanted::write);
        socket->let_go(); // The next step may close the socket, and open another with the same number.
        // The proof for `scram-sha-256` is thousands of hashes, and the server chooses how many. So this is no work for an event loop.
        step = co_await blocking([one = on.get()] { return PQconnectPoll(one); });
        logs_in = logs_in || (PQstatus(on.get()) != CONNECTION_BAD && PQstatus(on.get()) >= CONNECTION_AWAITING_RESPONSE);
    }
    if (PQserverVersion(on.get()) < 90000 || PQsetnonblocking(on.get(), 1) != 0) co_return no_connection("login", "the server is no PostgreSQL that this driver knows");
    auto made = std::make_unique<session>(std::move(socket), std::move(on), address.max_answer_size);
    if (auto wrong = co_await made->set_up()) co_return no_connection("login", wrong->said);
    co_return SqlOpened{std::move(made), std::nullopt};
}

void postgres_parts(StarterRegistry& starter) {
    // The starter `sql` binds the struct. The pool asks the driver again at the start, as it asks a driver from outside.
    starter.check(deps<datasource_settings>{}, [](const datasource_settings& wanted) { return postgres_driver{}.check(wanted.address()); });
    starter.add<postgres_driver>().as<SqlDriver>();
}

} // namespace jumper::detail
