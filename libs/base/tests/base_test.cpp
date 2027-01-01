#include "base/src/fields.hpp"
#include "base/src/text.hpp"
#include "check.hpp"

#include <jumper/base/base.hpp>
#include <jumper/base/clock.hpp>
#include <jumper/base/context.hpp>

#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace std::chrono_literals;
namespace inner = jumper::detail;

namespace shop {
struct Line {
    std::string sku;
    int quantity = 1;
};
constexpr auto describe(jumper::type<Line>) {
    using namespace jumper;
    return fields(field<&Line::sku>(not_blank, size(1, 5)), field<&Line::quantity>(at_least(1), at_most(99)));
}
struct Node {
    std::string name;
    std::vector<Node> children;
    std::optional<Line> line;
};
constexpr auto describe(jumper::type<Node>) {
    using namespace jumper;
    return fields(field<&Node::name>(), field<&Node::children>(), field<&Node::line>());
}
} // namespace shop

namespace {

std::string json(std::string_view text) {
    std::string out;
    inner::append_json_text(out, text);
    return out;
}
std::string number(double value) {
    std::string out;
    return inner::append_number(out, value) ? out : "none";
}

void json_text() {
    CHECK_EQ(json("plain"), "\"plain\"");
    CHECK_EQ(json("a\"b\\c\n\r\t\b\f\x01\x7f"), "\"a\\\"b\\\\c\\n\\r\\t\\b\\f\\u0001\x7f\"");
    CHECK_EQ(json("caf\xC3\xA9"), "\"caf\xC3\xA9\"");
    CHECK_EQ(json("\xF0\x9F\x8D\x8E"), "\"\xF0\x9F\x8D\x8E\"");
    CHECK_EQ(json("a\xFFz"), "\"a\xEF\xBF\xBDz\"");
    CHECK_EQ(json("\xC3"), "\"\xEF\xBF\xBD\"");
    CHECK_EQ(json(std::string_view("a\0b", 3)), "\"a\\u0000b\"");
}

void utf8() {
    for (const char* good : {"", "a", "\xC2\x80", "\xE0\xA0\x80", "\xED\x9F\xBF", "\xEE\x80\x80", "\xF0\x90\x80\x80", "\xF4\x8F\xBF\xBF"})
        CHECK(inner::is_utf8(good));
    // Too long a form, a surrogate, beyond the last character, cut off, and a byte that starts nothing.
    for (const char* bad : {"\xC0\x80", "\xC1\xBF", "\xE0\x9F\xBF", "\xED\xA0\x80", "\xF0\x8F\xBF\xBF", "\xF4\x90\x80\x80", "\xF5\x80\x80\x80",
                            "\xE2\x82", "\xC3", "\x80", "\xFF", "a\xC3z"})
        CHECK(!inner::is_utf8(bad));
}

void numbers() {
    CHECK_EQ(number(0), "0.0");
    CHECK_EQ(number(9.0003), "9.0003");
    CHECK_EQ(number(0.1), "0.1");
    CHECK_EQ(number(9999999999.99), "9999999999.99");
    CHECK_EQ(number(std::numeric_limits<double>::infinity()), "none");
    CHECK_EQ(number(std::numeric_limits<double>::quiet_NaN()), "none");
    CHECK(inner::read_whole("42")->size == 42);
    CHECK(inner::read_whole("-7")->negative);
    for (const char* bad : {"", "-", "+7", " 7", "7 ", "7.0", "0x1", "18446744073709551616"}) CHECK(!inner::read_whole(bad));
    CHECK_EQ(*inner::read_real("1.5e3"), 1500.0);
    for (const char* bad : {"", "nan", "inf", "-inf", "1e999", "1,5", "+1"}) CHECK(!inner::read_real(bad));
    CHECK_EQ(inner::read_byte_count("8KB")->size, 8192u);
    CHECK_EQ(inner::read_byte_count("10mb")->size, 10485760u);
    CHECK_EQ(inner::read_byte_count("7B")->size, 7u);
    CHECK_EQ(inner::read_byte_count("7")->size, 7u);
    for (const char* bad : {"KB", "8K", "8XB", "99999999999TB", "1.5MB"}) CHECK(!inner::read_byte_count(bad));
}

void durations() {
    CHECK(*inner::read_duration("200ms") == 200ms);
    CHECK(*inner::read_duration("5s") == 5s);
    CHECK(*inner::read_duration("2m") == 2min);
    CHECK(*inner::read_duration("1h") == 1h);
    CHECK(*inner::read_duration("1d") == 24h);
    CHECK(*inner::read_duration("1500") == 1500ms);
    CHECK(*inner::read_duration("PT1M30S") == 90s);
    CHECK(*inner::read_duration("P1DT0.25S") == 24h + 250ms);
    for (const char* bad : {"", "s", "5 s", "5x", "PT", "P", "P1", "PT1S1M", "PT1M1M", "P1H", "PT1D", "PT1.5M", "PT1.S", "99999999999d", "1.5s"})
        CHECK(!inner::read_duration(bad));
    CHECK_EQ(inner::duration_text(2s), "2s");
    CHECK_EQ(inner::duration_text(250ms), "250ms");
    CHECK_EQ(inner::duration_text(1500us), "1500us");
    CHECK_EQ(inner::duration_text(0ns), "0s");
}

std::vector<std::string> broken(const inner::shape& of, std::size_t place, const void* object) {
    std::vector<std::string> out;
    const inner::member& field = of.members[place];
    inner::check_rules(field, inner::inside_of(field, object), [&](std::string rule) { out.push_back(std::move(rule)); });
    return out;
}

void rules() {
    const inner::shape& line = inner::shape_of<shop::Line>();
    shop::Line one{"abc", 5};
    CHECK(broken(line, 0, &one).empty() && broken(line, 1, &one).empty());
    one = {"  ", 0};
    CHECK(broken(line, 0, &one) == std::vector<std::string>{"not_blank"});
    CHECK(broken(line, 1, &one) == std::vector<std::string>{"at_least(1)"});
    one = {"", -3};
    CHECK((broken(line, 0, &one) == std::vector<std::string>{"not_blank", "size(1, 5)"}));
    CHECK(broken(line, 1, &one) == std::vector<std::string>{"at_least(1)"});
    one = {"abcdef", 100};
    CHECK(broken(line, 0, &one) == std::vector<std::string>{"size(1, 5)"});
    CHECK(broken(line, 1, &one) == std::vector<std::string>{"at_most(99)"});
}

template <class T> bool fits(std::string_view text, T wanted) {
    T got{};
    return inner::read_value(inner::shape_of<T>(), false, text, &got) && got == wanted;
}
template <class T> bool refused(std::string_view text) {
    T got{};
    return !inner::read_value(inner::shape_of<T>(), false, text, &got);
}
void values() {
    CHECK(fits<std::int8_t>("-128", -128) && refused<std::int8_t>("-129") && refused<std::int8_t>("128"));
    CHECK(fits<std::uint16_t>("65535", 65535) && refused<std::uint16_t>("65536") && refused<std::uint16_t>("-1"));
    CHECK(fits<std::int64_t>("-9223372036854775808", std::numeric_limits<std::int64_t>::min()));
    CHECK(refused<std::int64_t>("9223372036854775808") && refused<std::int64_t>("-9223372036854775809"));
    CHECK(fits<std::uint64_t>("18446744073709551615", std::numeric_limits<std::uint64_t>::max()));
    CHECK(fits<bool>("YES", true) && fits<bool>("off", false) && refused<bool>("2"));
    CHECK(fits<std::chrono::seconds>("2s", 2s) && refused<std::chrono::seconds>("2500ms"));
    CHECK(fits<float>("1.5", 1.5f) && refused<float>("1e300"));
}

void marks() {
    CHECK(inner::same_list(inner::shape_of<shop::Line>(), inner::mark_of<shop::Line>().value));
    CHECK(inner::same_list(inner::shape_of<shop::Node>(), inner::mark_of<shop::Node>().value));
    CHECK(inner::same_list(inner::shape_of<std::vector<shop::Node>>(), inner::mark_of<shop::Node>().value));
    const auto thrown = CHECK_THROWS(jumper::Error, inner::check_mark(inner::shape_of<shop::Line>(), {1}, "shop::Line"));
    CHECK(thrown && thrown->code() == jumper::codes::two_field_lists && thrown->faults().at(0).detail("type")->value == "shop::Line");
    CHECK_EQ(thrown->reason(), "two files of the program do not agree about the field list of shop::Line.");
}

void errors() {
    const jumper::Error error(jumper::Code{"SHOP-1"}, "it did not start.",
                              {{jumper::Code{"SHOP-2"}, "a key is unknown.", "write lines.", "application.yaml:7", {}}});
    CHECK_EQ(std::string(error.what()), "SHOP-1 it did not start.");
    CHECK_EQ(error.report(), "SHOP-1 it did not start.\n  SHOP-2 application.yaml:7: a key is unknown.\n    fix: write lines.");
    jumper::Result<int, std::string> failed{std::string("no")};
    CHECK(CHECK_THROWS(jumper::Error, failed.value())->code() == jumper::codes::result_without_value);
    CHECK(CHECK_THROWS(jumper::Error, jumper::Result<int>(1).error())->code() == jumper::codes::result_without_error);
}

void context() {
    using jumper::Context;
    CHECK(!Context::current().identity() && !Context::current().trace() && Context::current().name().empty());
    CHECK(!Context::current().time_left());
    Context::current().check();
    jumper::Trace trace;
    trace.trace_id[0] = 1;
    const Context ann = Context{}.with_identity(jumper::Identity{"ann"}).with_trace(trace).with_name("GET /");
    const std::string seen = jumper::with(ann, [] {
        CHECK(static_cast<bool>(Context::current().trace()));
        return Context::current().identity().subject() + " " + Context::current().name();
    });
    CHECK_EQ(seen, "ann GET /");
    CHECK(!Context::current().identity());
    CHECK(!jumper::Identity{""});
}

} // namespace

int main(int argc, char** argv) {
    return check::run(argc, argv, {{"json_text", json_text}, {"utf8", utf8}, {"numbers", numbers}, {"durations", durations},
                                   {"rules", rules}, {"values", values}, {"marks", marks}, {"errors", errors}, {"context", context}});
}
