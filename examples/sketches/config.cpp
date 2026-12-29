// Sketches for jumper-config (AG-01). Most of this module is behaviour and not calls: files, the environment and the
// command line are read in Spring's order with no code at all (CFG-01, CFG-02, CFG-03).
#include "shop/shop_fields.hpp"

#include <jumper/config/config.hpp>
#include <jumper/container/container.hpp>

#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace config_sketches { // Each sketch has a namespace of its own, so that one file holds them all.

// 1. The common case. A module binds a struct to a prefix, and a component takes the struct in its constructor.
namespace s01 {
void orders(jumper::Registry& app) {
    app.settings<shop::OrderSettings>("orders");
    app.add<shop::MemoryStore>().as<shop::Store>();
    app.add<shop::Orders>(jumper::deps<shop::Store, shop::OrderSettings>{});
}
} // namespace s01

// 2. Without the container: a program that adopts only this module (D-31). The files, the environment and the arguments
//    are read in the standard order.
namespace s02 {
shop::OrderSettings read(int argc, char** argv) {
    const jumper::Config config = jumper::Config::load(argc, argv);
    return config.bind<shop::OrderSettings>("orders");
}
} // namespace s02

// 3. A test gives exactly these values. No file and no environment variable can change the result.
namespace s03 {
shop::OrderSettings small_orders() {
    const jumper::Config config = jumper::Config::of({{"orders.max-lines", "5"}, {"orders.api-key", "test-key"}});
    return config.bind<shop::OrderSettings>("orders");
}
} // namespace s03

// 4. A test changes one value on top of everything that the program would read. It is the highest source of CFG-01.
namespace s04 {
jumper::Config with_short_payment(int argc, char** argv) {
    return jumper::Config::load(argc, argv).with({{"orders.time-to-pay", "2s"}});
}
} // namespace s04

// 5. Profiles are a setting too. The last active profile wins (CFG-03).
namespace s05 {
bool is_test_run() {
    const jumper::Config config = jumper::Config::of({{"jumper.profiles.active", "postgres,test"}});
    return config.active_profiles().back() == "test";
}
} // namespace s05

// 6. Every fault comes in one error: a wrong type, a broken rule, an unknown key and a missing value (CFG-04, CFG-05).
namespace s06 {
std::size_t count_faults() {
    const jumper::Config config = jumper::Config::of({{"orders.max-lines", "many"}, {"orders.time-to-pay", "0s"}, {"orders.max-line", "7"}});
    try {
        static_cast<void>(config.bind<shop::OrderSettings>("orders"));
        return 0;
    } catch (const jumper::Error& error) {
        std::cerr << error.report();
        return error.faults().size(); // 4: "many", "0s", the unknown key with the closest known one, and the missing api-key
    }
}
} // namespace s06

// 7. A test reads a fault as data: the key, the rule and the place, without taking a text apart (CFG-05).
namespace s07 {
bool names_the_rule(const jumper::Config& config) {
    try {
        static_cast<void>(config.bind<shop::OrderSettings>("orders"));
        return false;
    } catch (const jumper::Error& error) {
        for (const jumper::Fault& fault : error.faults()) {
            const jumper::Fault::Detail* key = fault.detail("key");
            const jumper::Fault::Detail* rule = fault.detail("rule");
            if (fault.code == jumper::codes::broken_rule && key && key->value == "orders.max-lines" && rule && rule->value == "at_least(1)") return true;
        }
        return false;
    }
}
} // namespace s07

// 8. Two sets of the same struct, under two prefixes. A tag tells the components apart.
namespace s08 {
struct Archive;
class Archiver {
public:
    explicit Archiver(const shop::RetrySettings& retry);
};
void retries(jumper::Registry& app) {
    app.settings<shop::RetrySettings>("orders.retry");
    app.settings<shop::RetrySettings>("archive.retry").tag<Archive>();
    app.add<Archiver>(jumper::deps<jumper::tagged<Archive, shop::RetrySettings>>{});
}
} // namespace s08

// 9. A starter's settings. The description of each field goes into the published schema (CFG-10).
namespace s09 {
struct MailSettings {
    std::string host;
    int port = 25;
    std::string password;
};
constexpr auto describe(jumper::type<MailSettings>) {
    using namespace jumper;
    return fields(field<&MailSettings::host>("The mail server.", required), field<&MailSettings::port>("Its port.", at_least(1), at_most(65535)),
                  field<&MailSettings::password>("The password of the mail account.", secret));
}
void mail(jumper::StarterRegistry& starter) { starter.settings<MailSettings>("mail"); }
} // namespace s09

// 10. PetClinic: one flag in the settings. A component reads the bound struct and never a key by its name.
namespace s10 {
struct ClinicSettings {
    bool show_inactive_vets = false;
    int page_size = 20;
};
constexpr auto describe(jumper::type<ClinicSettings>) {
    using namespace jumper;
    return fields(field<&ClinicSettings::show_inactive_vets>("Lists vets that no longer work here."),
                  field<&ClinicSettings::page_size>("Rows in one page.", at_least(1), at_most(200)));
}
class Vets {
public:
    explicit Vets(const ClinicSettings& settings);
};
void clinic(jumper::Registry& app) {
    app.settings<ClinicSettings>("petclinic");
    app.add<Vets>(jumper::deps<ClinicSettings>{});
}
} // namespace s10

// 11. A host that has its own settings hands them over as pairs, and gets the same checks.
namespace s11 {
shop::RetrySettings from_the_host(const std::string& attempts) {
    return jumper::Config::of({{"retry.attempts", attempts}}).bind<shop::RetrySettings>("retry");
}
} // namespace s11

// 12. A tree in the settings: a struct that holds itself in a list. `menu.children[0].name` sets the first child.
namespace s12 {
struct Menu {
    std::string name;
    std::vector<Menu> children;
};
constexpr auto describe(jumper::type<Menu>) { return jumper::fields(jumper::field<&Menu::name>(jumper::not_blank), jumper::field<&Menu::children>()); }

Menu menu(const jumper::Config& config) { return config.bind<Menu>("menu"); }
void menus(jumper::Registry& app) { app.settings<Menu>("menu"); }
} // namespace s12

// 13. Two structs that hold each other: a team has members, and a member leads teams.
namespace s13 {
struct Team;
struct Member {
    std::string name;
    std::vector<Team> leads;
};
struct Team {
    std::string name;
    std::vector<Member> members;
    std::optional<int> floor;
};
constexpr auto describe(jumper::type<Member>) { return jumper::fields(jumper::field<&Member::name>(), jumper::field<&Member::leads>()); }
constexpr auto describe(jumper::type<Team>) {
    return jumper::fields(jumper::field<&Team::name>(), jumper::field<&Team::members>(), jumper::field<&Team::floor>());
}
// Each struct has a mark of its own, and the walk ends at a struct that it is already inside.
static_assert(jumper::detail::mark_of<Team>().value != jumper::detail::mark_of<Member>().value);

Team team(const jumper::Config& config) { return config.bind<Team>("team"); }
Member member(const jumper::Config& config) { return config.bind<Member>("member"); }
} // namespace s13

} // namespace config_sketches
