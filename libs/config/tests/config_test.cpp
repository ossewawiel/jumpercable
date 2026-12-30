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
    CHECK_EQ(Config::of({}).bind<shop::Orders>("orders").max_lines, 100); // Nothing of the machine leaks in.
    for (const char* name : {"JUMPER_PROFILES_ACTIVE", "ORDERS_MAXLINES", "ORDERS_TAGS_0", "ORDERS_NOBODY"}) set_variable(name, "");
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

} // namespace

int main(int argc, char** argv) {
    return check::run(argc, argv, {{"defaults_and_values", defaults_and_values}, {"every_fault_at_once", every_fault_at_once},
                                   {"a_required_value", a_required_value}, {"the_order_of_the_sources", the_order_of_the_sources},
                                   {"a_file_that_cannot_be_read", a_file_that_cannot_be_read}});
}
