// Sketches for jumper-ops (AG-01). Each one is a use that the header must carry. They are short on purpose: the files
// one level up are the examples to start from. The check `db` of the first database needs no code: jumper-sql adds it.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/ops/ops.hpp>
#include <jumper/postgres/postgres.hpp>
#include <jumper/sql/sql.hpp>
#include <jumper/web/web.hpp>

#include <atomic>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>

// 1. The smallest check.
namespace ops_sketch1 {
class Always : public jumper::HealthCheck {
public:
    std::string_view name() const noexcept override { return "always"; }
    jumper::Health check() override { return jumper::Health::up(); }
};
void parts(jumper::Registry& app) { app.add<Always>().as<jumper::HealthCheck>(); }
} // namespace ops_sketch1

// 2. Details of each kind: a number, a bool, a text of each form.
namespace ops_sketch2 {
class Queue : public jumper::HealthCheck {
public:
    std::string_view name() const noexcept override { return "mail-queue"; }
    jumper::Health check() override {
        const std::size_t waiting = waiting_.load();
        const std::string mode = "primary";
        const char* const zone = "north";
        if (waiting > 1000) return jumper::Health::down().with("waiting", waiting);
        return jumper::Health::up().with("waiting", waiting).with("paused", false).with("mode", mode).with("zone", zone).with("load", 0.25);
    }

private:
    std::atomic<std::size_t> waiting_{0};
};
} // namespace ops_sketch2

// 3. A check that throws is down. The caller learns no text, and the log gets the fault.
namespace ops_sketch3 {
class Licence : public jumper::HealthCheck {
public:
    std::string_view name() const noexcept override { return "licence"; }
    jumper::Health check() override { throw std::runtime_error("the licence file of ann@example.org is gone"); }
};
} // namespace ops_sketch3

// 4. A check that asks the database a question of the program's own. It runs on the plain pool, so it may use the
//    plain client. The name `db` belongs to the check that jumper-sql adds.
namespace ops_sketch4 {
class Database : public jumper::HealthCheck {
public:
    explicit Database(jumper::SqlClient& db) : db_(db) {}
    std::string_view name() const noexcept override { return "ledger"; }
    jumper::Health check() override {
        const long long open = db_.sql("select count(*) from ledger where closed_at is null").query<long long>().single();
        return jumper::Health::up().with("open", open);
    }

private:
    jumper::SqlClient& db_;
};
void parts(jumper::Registry& app) { app.add<Database>(jumper::deps<jumper::SqlClient>{}).as<jumper::HealthCheck>(); }
} // namespace ops_sketch4

// 5. A check that an operator switched off, and one that cannot tell.
namespace ops_sketch5 {
struct MailSettings {
    bool enabled = true;
};
constexpr auto describe(jumper::type<MailSettings>) { return jumper::fields(jumper::field<&MailSettings::enabled>()); }
class Mail : public jumper::HealthCheck {
public:
    explicit Mail(const MailSettings& settings) : enabled_(settings.enabled) {}
    std::string_view name() const noexcept override { return "mail"; }
    jumper::Health check() override {
        if (!enabled_) return jumper::Health::out_of_service();
        return asked_ ? jumper::Health::up() : jumper::Health::unknown();
    }

private:
    bool enabled_;
    bool asked_ = false;
};
} // namespace ops_sketch5

// 6. An answer is a value: a test of a check reads it with no application.
namespace ops_sketch6 {
bool by_hand() {
    ops_sketch2::Queue queue;
    const jumper::Health answer = queue.check();
    const jumper::Health more = answer.with("seen", true);
    const jumper::Health odd = jumper::Health::up().with("ratio", std::nan("")).with("load", 0.25); // "nan" in quotes, and 0.25 in every locale
    return answer.status() == jumper::Health::Status::up && answer.details().size() == 5 && more.details().back().name == "seen" &&
           !more.details().back().quoted && odd.details().front().quoted && odd.details().back().value == "0.25";
}
} // namespace ops_sketch6

// 7. A check that is there only with a setting.
namespace ops_sketch7 {
void parts(jumper::Registry& app) {
    app.settings<ops_sketch5::MailSettings>("mail");
    app.add<ops_sketch5::Mail>(jumper::deps<ops_sketch5::MailSettings>{}).as<jumper::HealthCheck>().when(jumper::property("mail.enabled"));
}
} // namespace ops_sketch7

// 8. A starter of the user's own brings its check with it.
namespace ops_sketch8 {
void storage_parts(jumper::StarterRegistry& starter) { starter.add<ops_sketch1::Always>().as<jumper::HealthCheck>(); }
inline constexpr jumper::Starter storage{"storage", storage_parts};
} // namespace ops_sketch8

// 9. The state that liveness shows is the application's own: a component says that the process is broken for good.
namespace ops_sketch9 {
class Worker {
public:
    explicit Worker(jumper::Availability& availability) : availability_(availability) {}
    void lost_its_disk() { availability_.broken("the data folder is gone"); } // liveness answers 503 from now on, and the platform restarts the pod

private:
    jumper::Availability& availability_;
};
} // namespace ops_sketch9

// 10. The wiring: the starters in main.
namespace ops_sketch10 {
int program(int argc, char** argv) {
    return jumper::run(argc, argv, jumper::starters::async, jumper::starters::web, jumper::starters::sql, jumper::starters::postgres, jumper::starters::ops,
                       ops_sketch1::parts, ops_sketch4::parts, ops_sketch7::parts, ops_sketch8::storage);
}
} // namespace ops_sketch10
