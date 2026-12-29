// Sketches for jumper-container (AG-01). Sketches 1 to 9 are for a user. Sketches 10 to 14 are for the author of a starter (AG-08).
#include "clinic.hpp"
#include "shop/shop_fields.hpp"

#include <jumper/container/container.hpp>

#include <memory>
#include <string>

namespace container_sketches { // Each sketch has a namespace of its own, so that one file holds them all.

// 1. A module lists its components. Each line names what the constructor takes, in the same order.
namespace s01 {
void orders(jumper::Registry& app) {
    app.settings<shop::OrderSettings>("orders");
    app.add<shop::SystemClock>().as<shop::Clock>();
    app.add<shop::SqlStore>(jumper::deps<shop::Clock>{}).as<shop::Store>();
    app.add<shop::Orders>(jumper::deps<shop::Store, shop::OrderSettings>{});
}
} // namespace s01

// 2. Two components of one type. A tag tells them apart, where they are added and where they are needed.
namespace s02 {
struct Archive;
class Mover {
public:
    Mover(shop::Store& live, shop::Store& archive);
};
void stores(jumper::Registry& app) {
    app.add<shop::SystemClock>().as<shop::Clock>();
    app.add<shop::SqlStore>(jumper::deps<shop::Clock>{}).as<shop::Store>();
    app.add<shop::MemoryStore>().as<shop::Store>().tag<Archive>();
    app.add<Mover>(jumper::deps<shop::Store, jumper::tagged<Archive, shop::Store>>{});
}
} // namespace s02

// 3. A component whose constructor takes a value and not a component. A function makes it from the listed dependencies.
namespace s03 {
class Greeter {
public:
    explicit Greeter(std::string words);
};
struct GreeterSettings {
    std::string words = "hello";
};
constexpr auto describe(jumper::type<GreeterSettings>) { return jumper::fields(jumper::field<&GreeterSettings::words>()); }
void greeting(jumper::Registry& app) {
    app.settings<GreeterSettings>("greeter");
    app.add<Greeter>(jumper::deps<GreeterSettings>{}, [](const GreeterSettings& settings) { return Greeter{settings.words}; });
}
} // namespace s03

// 4. A function chooses the class while the program starts. The component is known by its interface.
namespace s04 {
void store(jumper::Registry& app) {
    app.settings<shop::OrderSettings>("orders");
    app.add<shop::SystemClock>().as<shop::Clock>();
    app.add<shop::Store>(jumper::deps<shop::OrderSettings, shop::Clock>{},
                         [](const shop::OrderSettings& settings, shop::Clock& clock) -> std::unique_ptr<shop::Store> {
                             if (settings.region) return std::make_unique<shop::SqlStore>(clock);
                             return std::make_unique<shop::MemoryStore>();
                         });
}
} // namespace s04

// 5. A user's own component takes the place of a starter's default (CTR-08). Nothing else is needed: it is added like any other.
namespace s05 {
void own_store(jumper::Registry& app) { app.add<shop::MemoryStore>().as<shop::Store>(); }
} // namespace s05

// 6. PetClinic: the original has three sets of repositories and picks one by profile. Each component names its profile.
namespace s06 {
void repositories(jumper::Registry& app) {
    app.add<clinic::JdbcOwners>(jumper::deps<clinic::Database>{}).as<clinic::Owners>().when(jumper::profile("jdbc"));
    app.add<clinic::MemoryOwners>().as<clinic::Owners>().when(jumper::profile("memory"));
}
} // namespace s06

// 7. PetClinic: one service over four repositories. The list is long, and it is still one line that the compiler checks.
namespace s07 {
void services(jumper::Registry& app) {
    app.add<clinic::ClinicService>(jumper::deps<clinic::Owners, clinic::Pets, clinic::Vets, clinic::Visits>{});
}
} // namespace s07

// 8. A component that exists only when a setting says so. A user's component may ask about settings and profiles, and nothing else.
namespace s08 {
class Audit {
public:
    explicit Audit(shop::Store& store);
};
void audit(jumper::Registry& app) { app.add<Audit>(jumper::deps<shop::Store>{}).when(jumper::property("orders.audit")); }
} // namespace s08

// 9. One class behind two interfaces. A module needs only the declaration of an interface that another module gives.
namespace s09 {
class Reader;
class Writer;
class Copier {
public:
    Copier(Reader& from, Writer& to);
};
void copying(jumper::Registry& app) { app.add<Copier>(jumper::deps<Reader, Writer>{}); }
} // namespace s09

// 10. A starter: a default that steps aside for the user's own component, and a condition for the whole starter.
namespace s10 {
void storage_parts(jumper::StarterRegistry& starter) {
    starter.when(jumper::property("store.url"));
    starter.add_default<shop::Clock, shop::SystemClock>();
    starter.add_default<shop::Store, shop::SqlStore>(jumper::deps<shop::Clock>{});
}
inline constexpr jumper::Starter storage{"storage", storage_parts};
} // namespace s10

// 11. A starter's component that depends on another starter. The condition is the dependency: nothing else is declared.
namespace s11 {
class Metrics;
class StoreTimer {
public:
    StoreTimer(shop::Store& store, Metrics& metrics);
};
void timing_parts(jumper::StarterRegistry& starter) {
    starter.add<StoreTimer>(jumper::deps<shop::Store, Metrics>{}).when(jumper::present<Metrics>(), jumper::property("store.timing").or_unset());
}
inline constexpr jumper::Starter timing{"store-timing", timing_parts};
} // namespace s11

// 12. Two starters have a default for one type. One of them says who goes first.
namespace s12 {
void cache_parts(jumper::StarterRegistry& starter) {
    starter.yields_to("storage");
    starter.when(jumper::property("cache.kind").is("memory"), jumper::starter("storage"));
    starter.add_default<shop::Store, shop::MemoryStore>();
}
inline constexpr jumper::Starter cache{"memory-store", cache_parts};
} // namespace s12

// 13. A component that takes every component of one kind, such as all health checks.
namespace s13 {
class Check {
public:
    virtual ~Check() = default;
    virtual bool healthy() = 0;
};
class StoreCheck : public Check {
public:
    explicit StoreCheck(shop::Store& store);
    bool healthy() override;
};
class Health {
public:
    explicit Health(jumper::All<Check> checks) : checks_(checks) {}
    bool healthy() {
        for (Check& check : checks_)
            if (!check.healthy()) return false;
        return true;
    }

private:
    jumper::All<Check> checks_;
};
void health_parts(jumper::StarterRegistry& starter) {
    starter.add<StoreCheck>(jumper::deps<shop::Store>{}).as<Check>().when(jumper::present<shop::Store>());
    starter.add<Health>(jumper::deps<jumper::All<Check>>{});
}
inline constexpr jumper::Starter health{"health", health_parts};
} // namespace s13

// 14. A starter's component that is there only when nothing else gives its type, and only in one profile.
namespace s14 {
class ConsoleMailer : public shop::Mailer {
public:
    void send(const std::string& to, const std::string& text) override;
};
void mail_parts(jumper::StarterRegistry& starter) {
    starter.add<ConsoleMailer>().as<shop::Mailer>().when(jumper::missing<shop::Mailer>(), jumper::profile("dev"));
}
inline constexpr jumper::Starter dev_mail{"dev-mail", mail_parts};
} // namespace s14

// 15. One class in the profile "dev", another one everywhere else.
namespace s15 {
class ConsoleMailer : public shop::Mailer {
public:
    void send(const std::string& to, const std::string& text) override;
};
class SmtpMailer : public shop::Mailer {
public:
    void send(const std::string& to, const std::string& text) override;
};
void mail(jumper::Registry& app) {
    app.add<ConsoleMailer>().as<shop::Mailer>().when(jumper::profile("dev"));
    app.add<SmtpMailer>().as<shop::Mailer>().when(!jumper::profile("dev"));
}
} // namespace s15

// 16. A starter whose author cannot change the other starter says that its own default goes first.
namespace s16 {
void fast_store_parts(jumper::StarterRegistry& starter) {
    starter.wins_over("storage");
    starter.add_default<shop::Store, shop::MemoryStore>();
}
inline constexpr jumper::Starter fast_store{"fast-store", fast_store_parts};
} // namespace s16

// 17. Settings may arrive by value: the component keeps its own copy.
namespace s17 {
class Retrier {
public:
    explicit Retrier(shop::RetrySettings retry) : retry_(retry) {}

private:
    shop::RetrySettings retry_;
};
void retrying(jumper::Registry& app) {
    app.settings<shop::RetrySettings>("retry");
    app.add<Retrier>(jumper::deps<shop::RetrySettings>{});
}
} // namespace s17

// 18. A component that must only come after another one. It lists the other, takes it without a name and keeps nothing.
namespace s18 {
class Migrations {
public:
    explicit Migrations(shop::Store& store);
    void run();
};
class Reports {
public:
    Reports(shop::Store& store, Migrations&) : store_(store) {}
    void start();

private:
    shop::Store& store_;
};
void reports(jumper::Registry& app) {
    app.add<Migrations>(jumper::deps<shop::Store>{}).on_start(&Migrations::run);
    app.add<Reports>(jumper::deps<shop::Store, Migrations>{}).on_start(&Reports::start); // starts after Migrations::run
}
} // namespace s18

// 19. Settings with a tag arrive as const too, in a constructor and in a function that makes a component.
namespace s19 {
struct Slow;
class Retrier {
public:
    explicit Retrier(const shop::RetrySettings& retry) : retry_(retry) {}
    int attempts() const { return retry_.attempts; }

private:
    const shop::RetrySettings& retry_;
};
class Backoff {
public:
    explicit Backoff(int attempts) : attempts_(attempts) {}
    int attempts() const { return attempts_; }

private:
    int attempts_;
};
void retrying(jumper::Registry& app) {
    app.settings<shop::RetrySettings>("retry.slow").tag<Slow>();
    app.add<Retrier>(jumper::deps<jumper::tagged<Slow, shop::RetrySettings>>{});
    app.add<Backoff>(jumper::deps<jumper::tagged<Slow, shop::RetrySettings>>{}, [](const shop::RetrySettings& retry) { return Backoff{retry.attempts}; });
}
} // namespace s19

// 20. A start function and a stop function that share their names with other functions. The one without a parameter is taken.
namespace s20 {
class Menu {
public:
    void print();
    void print(const std::string& title);
    void close();
    void close(bool at_once);
};
void menus(jumper::Registry& app) { app.add<Menu>().on_start(&Menu::print).on_stop(&Menu::close, std::chrono::seconds{1}); }
} // namespace s20

} // namespace container_sketches
