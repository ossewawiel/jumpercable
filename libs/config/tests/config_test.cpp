#include "config/src/settings.hpp"

#include "check.hpp"

#include <jumper/config/config.hpp>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using jumper::Config;
using namespace std::chrono_literals;
namespace inner = jumper::detail;

namespace shop {
struct Mail {
    std::string host;
    std::optional<int> port;
};
constexpr auto describe(jumper::type<Mail>) {
    using namespace jumper;
    return fields(field<&Mail::host>(), field<&Mail::port>());
}
struct Orders {
    int max_lines = 100;
    std::chrono::milliseconds time_to_pay = 30s;
    std::vector<std::string> tags;
    std::vector<Mail> relays;
    std::string password;
    long long body = 1024;
    Mail mail;
};
constexpr auto describe(jumper::type<Orders>) {
    using namespace jumper;
    return fields(field<&Orders::max_lines>(at_least(1), at_most(500)), field<&Orders::time_to_pay>(at_least(1s)), field<&Orders::tags>(),
                  field<&Orders::relays>(), field<&Orders::password>(secret, size(0, 8)), field<&Orders::body>(bytes), field<&Orders::mail>());
}
struct Url {
    std::string url;
};
constexpr auto describe(jumper::type<Url>) {
    using namespace jumper;
    return fields(field<&Url::url>(required));
}
struct Service {
    std::optional<int> port;
    std::vector<std::string> hosts{"here"};
    std::vector<Mail> relays;
    std::optional<Url> store;
};
constexpr auto describe(jumper::type<Service>) {
    using namespace jumper;
    return fields(field<&Service::port>(), field<&Service::hosts>(), field<&Service::relays>(), field<&Service::store>());
}
} // namespace shop

namespace {

// Runs in a folder of its own, which holds the given files.
struct folder {
    std::filesystem::path before = std::filesystem::current_path(), here;
    folder() {
        static int count = 0;
        here = before / ("config-test-" + std::to_string(++count));
        std::filesystem::remove_all(here);
        std::filesystem::create_directories(here / "config");
        std::filesystem::current_path(here);
    }
    ~folder() {
        std::filesystem::current_path(before);
        std::filesystem::remove_all(here);
    }
    folder(const folder&) = delete;
    folder& operator=(const folder&) = delete;
    static void write(const char* name, const std::string& text) { std::ofstream(name, std::ios::binary) << text; }
};
void set_variable(const char* name, const char* value) {
#if defined(_WIN32)
    _putenv_s(name, value);
#else
    if (*value == '\0') unsetenv(name);
    else setenv(name, value, 1);
#endif
}
std::string detail(const jumper::Error& error, std::size_t fault, std::string_view name) {
    const jumper::Fault::Detail* const found = error.faults().at(fault).detail(name);
    return found ? found->value : "(none)";
}

void defaults_and_values() {
    const auto none = Config::of({}).bind<shop::Orders>("orders");
    CHECK_EQ(none.max_lines, 100);
    const auto some = Config::of({{"orders.maxLines", "7"}, {"orders.time_to_pay", "PT2S"}, {"orders.tags", "a, b"}, {"orders.body", "2KB"},
                                  {"orders.mail.port", "25"}, {"orders.relays[0].host", "x"}, {"orders.relays[1].host", "y"}})
                          .bind<shop::Orders>("orders");
    CHECK_EQ(some.max_lines, 7);
    CHECK(some.time_to_pay == 2s);
    CHECK((some.tags == std::vector<std::string>{"a", "b"}));
    CHECK_EQ(some.body, 2048);
    CHECK(some.mail.port == 25);
    CHECK(some.relays.size() == 2 && some.relays[1].host == "y");
}

void every_fault_at_once() {
    const auto config = Config::of({{"orders.max-lines", "0"}, {"orders.time-to-pay", "soon"}, {"orders.password", "far too long"}, {"orders.max-line", "3"}});
    const auto error = CHECK_THROWS(jumper::Error, config.bind<shop::Orders>("orders"));
    CHECK(error->code() == jumper::codes::settings_refused);
    CHECK_EQ(error->faults().size(), 4u);
    CHECK(error->faults()[0].code == jumper::codes::broken_rule);
    CHECK_EQ(detail(*error, 0, "rule"), "at_least(1)");
    CHECK_EQ(error->faults()[0].reason, "the setting orders.max-lines breaks the rule at_least(1).");
    CHECK_EQ(error->faults()[1].reason, "the setting orders.time-to-pay is `soon`, and that is no duration that its field can hold.");
    CHECK_EQ(error->faults()[2].reason, "the setting orders.password breaks the rule size(0, 8).");
    CHECK_EQ(error->faults()[3].reason, "nothing knows the setting orders.max-line.");
    CHECK(error->faults()[1].code == jumper::codes::unreadable_value);
    CHECK_EQ(detail(*error, 2, "value"), "******");
    CHECK(error->report().find("far too long") == std::string::npos);
    CHECK(error->faults()[3].code == jumper::codes::unknown_key);
    CHECK_EQ(detail(*error, 3, "closest"), "orders.max-lines");
}

void a_required_value() {
    const auto error = CHECK_THROWS(jumper::Error, Config::of({}).bind<shop::Url>("db"));
    CHECK(error->faults().at(0).code == jumper::codes::missing_value);
    CHECK_EQ(detail(*error, 0, "key"), "db.url");
}

void the_order_of_the_sources() {
    const folder here;
    folder::write("application.yaml", "orders:\n  max-lines: 1\n  mail:\n    host: file\n  tags:\n    - one\n    - two\nserver.port.extra: 9\n");
    folder::write("config/application.yaml", "orders.max_lines: 2\n");
    folder::write("application-fast.yaml", "orders:\n  maxLines: 3\n");
    const char* const arguments[] = {"shop", "--orders.max-lines=5", "ignored", "--flag"};
    CHECK_EQ(Config::load().bind<shop::Orders>("orders").max_lines, 2);
    CHECK_EQ(Config::load().bind<shop::Orders>("orders").mail.host, "file");
    CHECK((Config::load().bind<shop::Orders>("orders").tags == std::vector<std::string>{"one", "two"}));
    CHECK(Config::load().active_profiles() == std::vector<std::string>{"default"});
    set_variable("JUMPER_PROFILES_ACTIVE", "fast");
    CHECK_EQ(Config::load().bind<shop::Orders>("orders").max_lines, 3);
    CHECK(Config::load().active_profiles() == std::vector<std::string>{"fast"});
    set_variable("ORDERS_MAXLINES", "4");
    set_variable("ORDERS_TAGS_0", "three");
    set_variable("ORDERS_NOBODY", "ignored");
    CHECK_EQ(Config::load().bind<shop::Orders>("orders").max_lines, 4);
    CHECK(Config::load().bind<shop::Orders>("orders").tags == std::vector<std::string>{"three"}); // Two lists are never mixed.
    CHECK_EQ(Config::load(4, arguments).bind<shop::Orders>("orders").max_lines, 5);
    CHECK_EQ(Config::load(4, arguments).with({{"orders.max-lines", "6"}}).bind<shop::Orders>("orders").max_lines, 6);
    const auto refused = CHECK_THROWS(jumper::Error, Config::load().with({{"jumper.profiles.active", "../fast"}}));
    CHECK_EQ(refused->reason(), "the name of a profile is letters, digits, - and _.");
    CHECK_EQ(Config::of({}).bind<shop::Orders>("orders").max_lines, 100); // Nothing of the machine leaks in.
    for (const char* name : {"JUMPER_PROFILES_ACTIVE", "ORDERS_MAXLINES", "ORDERS_TAGS_0", "ORDERS_NOBODY"}) set_variable(name, "");
}

// A platform sets variables that begin as a setting does. They are no setting, whatever field stands at their beginning.
void variables_of_a_platform() {
    const folder here;
    const char* const theirs[] = {"ORDERS_PORT_8080_TCP", "ORDERS_HOSTS_FILE", "ORDERS_HOSTS_0_FILE", "ORDERS_RELAYS_0_PORT_25_TCP", "ORDERS_RELAYS", "ORDERS_STORE_SERVICE_HOST", "ORDERS_STORE_URL_FILE", "ORDERS_STORE"};
    for (const char* name : theirs) {
        set_variable(name, "tcp://10.0.0.1:8080");
        const auto service = Config::load().bind<shop::Service>("orders");
        const bool untouched = !service.port && service.hosts == std::vector<std::string>{"here"} && service.relays.empty() && !service.store;
        check::that(untouched, name, __FILE__, __LINE__);
        set_variable(name, "");
    }
    set_variable("MANAGEMENT_SERVER_PORT_80_TCP", "tcp://10.0.0.1:80"); // Kubernetes sets it beside a service "management-server".
    CHECK(!Config::load().bind<shop::Service>("management.server").port);
    set_variable("MANAGEMENT_SERVER_PORT_80_TCP", "");
    // Beside them, the variables that do match count.
    for (const char* name : theirs) set_variable(name, "x");
    set_variable("ORDERS_PORT", "80");
    set_variable("ORDERS_HOSTS_0", "a");
    set_variable("ORDERS_RELAYS_0_HOST", "b");
    set_variable("ORDERS_STORE_URL", "c");
    const auto service = Config::load().bind<shop::Service>("orders");
    CHECK(service.port == 80 && service.hosts == std::vector<std::string>{"a"});
    CHECK(service.relays.size() == 1 && service.relays[0].host == "b" && !service.relays[0].port);
    CHECK(service.store && service.store->url == "c");
    for (const char* name : theirs) set_variable(name, "");
    for (const char* name : {"ORDERS_PORT", "ORDERS_HOSTS_0", "ORDERS_RELAYS_0_HOST", "ORDERS_STORE_URL"}) set_variable(name, "");
}
void a_list_with_a_gap() {
    const auto missing = [](std::initializer_list<std::pair<std::string_view, std::string_view>> values) {
        const auto error = CHECK_THROWS(jumper::Error, Config::of(values).bind<shop::Service>("orders"));
        return error && error->faults().size() == 1 && error->faults()[0].code == jumper::codes::missing_value ? detail(*error, 0, "key") : std::string("another fault");
    };
    CHECK_EQ(missing({{"orders.hosts[1]", "b"}}), "orders.hosts[0]");
    CHECK_EQ(missing({{"orders.hosts[0]", "a"}, {"orders.hosts[2]", "c"}, {"orders.hosts[7]", "d"}}), "orders.hosts[1]");
    CHECK_EQ(missing({{"orders.relays[10].host", "b"}, {"orders.relays[0].host", "a"}}), "orders.relays[1]");
    const auto ten = Config::of({{"orders.hosts[0]", "0"}, {"orders.hosts[1]", "1"}, {"orders.hosts[2]", "2"}, {"orders.hosts[3]", "3"}, {"orders.hosts[4]", "4"}, {"orders.hosts[5]", "5"},
                                 {"orders.hosts[6]", "6"}, {"orders.hosts[7]", "7"}, {"orders.hosts[8]", "8"}, {"orders.hosts[9]", "9"}, {"orders.hosts[10]", "10"}})
                         .bind<shop::Service>("orders");
    CHECK(ten.hosts.size() == 11 && ten.hosts[2] == "2" && ten.hosts[10] == "10");
}
// The highest source that has the list gives all of it, also the members of its items.
void the_items_of_two_lists_are_not_mixed() {
    const auto relays = Config::of({{"orders.relays[0].host", "low"}, {"orders.relays[0].port", "25"}, {"orders.relays[1].host", "low"}})
                            .with({{"orders.relays[0].host", "high"}})
                            .bind<shop::Service>("orders")
                            .relays;
    CHECK(relays.size() == 1 && relays[0].host == "high" && !relays[0].port);
    // Nor a member that is no optional: it has the value of the code.
    const auto other = Config::of({{"orders.relays[0].host", "low"}, {"orders.relays[0].port", "25"}}).with({{"orders.relays[0].port", "26"}}).bind<shop::Service>("orders").relays;
    CHECK(other.size() == 1 && other[0].host.empty() && other[0].port == 26);
}
// An index is a plain number. Anything else between the brackets is no item of the list, so nothing knows the key.
void an_index_that_is_no_number() {
    const auto unknown = [](const Config& config) {
        try {
            static_cast<void>(config.bind<shop::Service>("orders"));
            return std::string("accepted");
        } catch (const jumper::Error& error) {
            return error.faults().size() == 1 && error.faults()[0].code == jumper::codes::unknown_key ? detail(error, 0, "key") : std::string("another fault");
        }
    };
    for (const std::string index : {"x", "01", "00", "", "99999999999999999999999", "-1", "_1", "1-", "+1", " 1", "0x1", "[0]"})
        for (const std::string& key : {"orders.hosts[" + index + "]", "orders.relays[" + index + "].host"}) {
            CHECK_EQ(unknown(Config::of({{key, "a"}})), key);
            CHECK_EQ(unknown(Config::of({{"orders.hosts[0]", "a"}, {"orders.hosts[1]", "b"}, {"orders.relays[0].host", "a"}, {key, "a"}})), key);
            const folder here;
            const std::string argument = "--" + key + "=a";
            const char* const arguments[] = {"shop", argument.c_str()};
            CHECK_EQ(unknown(Config::load(2, arguments)), key);
            folder::write("application.yaml", "'" + key + "': a\n");
            CHECK_EQ(unknown(Config::load()), key);
        }
    for (const std::string key : {"orders.hosts[0", "orders.hosts0]", "orders.hosts[0]]", "orders.hosts[0][0]", "orders.port[0]"}) CHECK_EQ(unknown(Config::of({{key, "a"}})), key);
    CHECK_EQ(unknown(Config::of({{"orders.hosts[0]", "a"}, {"orders.relays[0].HO_ST", "b"}})), "accepted");
}

std::string where_it_stops(const std::string& text) {
    const folder here;
    folder::write("application.yaml", text);
    const auto error = CHECK_THROWS(jumper::Error, Config::load());
    if (!error || !(error->code() == jumper::codes::unreadable_file)) return "another fault";
    const std::string where = error->faults().at(0).where;
    return where.substr(where.rfind('/') + 1);
}
void a_file_that_cannot_be_read() {
    CHECK_EQ(where_it_stops("a: 1\nb: [1, 2\n"), "application.yaml:3");
    CHECK_EQ(where_it_stops("a: 1\n\tb: 2\n"), "application.yaml:2");
    CHECK_EQ(where_it_stops("- a\n"), "application.yaml:1");
    CHECK_EQ(where_it_stops("a: 1\nA: 2\n"), "application.yaml:2");
    CHECK_EQ(where_it_stops("a: &x 1\nb: *x\n"), "application.yaml:1");
    CHECK_EQ(where_it_stops("a: 1\n---\nb: 1\n"), "application.yaml:2");
    std::string deep = "a: ";
    for (int at = 0; at < 100; ++at) deep += "[";
    CHECK_EQ(where_it_stops(deep), "application.yaml:1");
    const folder here;
    folder::write("application.yaml", "# nothing\n");
    CHECK_EQ(Config::load().bind<shop::Orders>("orders").max_lines, 100);
    folder::write("application.yaml", "orders:\n  max-lines:\n  password: ~\n");
    CHECK_EQ(Config::load().bind<shop::Orders>("orders").max_lines, 100);
}

void the_way_in_for_the_library() {
    const Config config = Config::of({{"jumper.profiles.active", "dev"}, {"orders.max-lines", "7"}});
    const inner::config_state& state = config.state();
    CHECK(state.find("orders.maxlines") != nullptr && state.find("orders.maxlines")->value == "7");
    CHECK_EQ(state.profiles.front(), "dev");
    CHECK(&Config(config).state() == &state); // A copy shares it.
}

} // namespace

int main(int argc, char** argv) {
    return check::run(argc, argv, {{"defaults_and_values", defaults_and_values}, {"every_fault_at_once", every_fault_at_once},
                                   {"a_required_value", a_required_value}, {"the_order_of_the_sources", the_order_of_the_sources},
                                   {"variables_of_a_platform", variables_of_a_platform}, {"a_list_with_a_gap", a_list_with_a_gap},
                                   {"the_items_of_two_lists_are_not_mixed", the_items_of_two_lists_are_not_mixed},
                                   {"an_index_that_is_no_number", an_index_that_is_no_number},
                                   {"a_file_that_cannot_be_read", a_file_that_cannot_be_read}, {"the_way_in_for_the_library", the_way_in_for_the_library}});
}
