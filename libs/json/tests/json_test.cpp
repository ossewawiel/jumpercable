#include "check.hpp"

#include <jumper/json/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic ignored "-Wmismatched-new-delete" // It takes the two operators below for a fault, once they are inlined.
#endif
#if defined(__clang__)
#if __has_feature(thread_sanitizer)
#define JUMPER_TEST_CANNOT_REPLACE_NEW // It brings a `new` of its own, and refuses a second one. The same sanitizer of GCC takes it.
#endif
#endif
#ifndef JUMPER_TEST_CANNOT_REPLACE_NEW
// How many bytes the program holds, and the most that it has held. Each block has its size in front of it.
static std::size_t held = 0, most_held = 0;
inline constexpr std::size_t front = alignof(std::max_align_t);
void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    void* const made = std::malloc(front + size);
    if (made == nullptr) return nullptr;
    *static_cast<std::size_t*>(made) = size;
    held += size;
    if (held > most_held) most_held = held;
    return static_cast<char*>(made) + front;
}
void* operator new(std::size_t size) {
    if (void* const made = operator new(size, std::nothrow)) return made;
    throw std::bad_alloc();
}
void operator delete(void* of) noexcept {
    if (of == nullptr) return;
    void* const made = static_cast<char*>(of) - front;
    held -= *static_cast<std::size_t*>(made);
    std::free(made);
}
void operator delete(void* of, std::size_t) noexcept { operator delete(of); }
#endif

namespace shop {
struct Rest {
    std::string name;
};
constexpr auto describe(jumper::type<Rest>) { return jumper::fields(jumper::field<&Rest::name>(jumper::omit_empty)); }
struct Card {
    int id = 0;
    std::optional<std::string> note;
    std::optional<std::vector<std::string>> tags;
    std::vector<int> sizes;
    std::vector<std::byte> scan;
    std::string plain;
    Rest rest;
};
constexpr auto describe(jumper::type<Card>) {
    using namespace jumper;
    return fields(field<&Card::id>(), field<&Card::note>(omit_empty), field<&Card::tags>(omit_empty), field<&Card::sizes>(omit_empty), field<&Card::scan>(omit_empty), field<&Card::plain>(),
                  field<&Card::rest>());
}
struct Labels { // Its defaults are not empty.
    std::vector<std::string> all{"new"};
    std::optional<std::string> one{"x"};
};
constexpr auto describe(jumper::type<Labels>) { return jumper::fields(jumper::field<&Labels::all>(jumper::omit_empty), jumper::field<&Labels::one>(jumper::omit_empty)); }
struct Line {
    std::string sku;
    int quantity = 1;
};
constexpr auto describe(jumper::type<Line>) {
    return jumper::fields(jumper::field<&Line::sku>(jumper::required, jumper::not_blank), jumper::field<&Line::quantity>(jumper::at_least(1), jumper::at_most(99)));
}
struct Order {
    std::int64_t id = 0;
    std::string customer;
    std::vector<Line> lines;
    std::optional<double> time_to_pay;
    std::string pin;
    bool paid = false;
};
constexpr auto describe(jumper::type<Order>) {
    return jumper::fields(jumper::field<&Order::id>(), jumper::field<&Order::customer>(jumper::size(1, 10)), jumper::field<&Order::lines>(),
                          jumper::field<&Order::time_to_pay>(jumper::at_least(1)), jumper::field<&Order::pin>(jumper::secret), jumper::field<&Order::paid>(jumper::json_name{"is_paid"}));
}
struct Node {
    std::string name;
    std::vector<Node> children;
};
constexpr auto describe(jumper::type<Node>) { return jumper::fields(jumper::field<&Node::name>(), jumper::field<&Node::children>()); }
// A field of each kind, and no list.
struct Place {
    std::string town;
    std::optional<std::string> street;
    std::optional<double> height;
};
constexpr auto describe(jumper::type<Place>) { return jumper::fields(jumper::field<&Place::town>(jumper::not_blank), jumper::field<&Place::street>(), jumper::field<&Place::height>()); }
struct Visit {
    std::string name;
    std::optional<std::string> note;
    int count = 0;
    bool paid = false;
    std::chrono::milliseconds took{};
    Place from;
    std::optional<Place> to;
};
constexpr auto describe(jumper::type<Visit>) {
    return jumper::fields(jumper::field<&Visit::name>(jumper::required), jumper::field<&Visit::note>(), jumper::field<&Visit::count>(), jumper::field<&Visit::paid>(), jumper::field<&Visit::took>(),
                          jumper::field<&Visit::from>(), jumper::field<&Visit::to>());
}
} // namespace shop

namespace {

using jumper::from_json;
using jumper::to_json;

// `code field rule`, one for each fault.
std::string faults_of(const jumper::Error& error) {
    std::string out;
    for (const jumper::Fault& fault : error.faults()) {
        out += (out.empty() ? "" : "; ") + std::string(fault.code.text().substr(12));
        for (const jumper::Fault::Detail& one : fault.details) out += " " + one.value;
    }
    return out;
}
template <class T> std::string refused(std::string_view text, jumper::JsonLimits limits = {}) {
    const auto read = from_json<T>(text, limits);
    if (read) return "accepted";
    CHECK(read.error().code() == jumper::codes::json_refused);
    return faults_of(read.error());
}

void writing() {
    shop::Order order{7, "a\"n\n\xC3\xA9\xFF", {{"a-1", 2}, {"b", 3}}, 9.5, "1234", true};
    CHECK_EQ(to_json(order), "{\"id\":7,\"customer\":\"a\\\"n\\n\xC3\xA9\xEF\xBF\xBD\",\"lines\":[{\"sku\":\"a-1\",\"quantity\":2},{\"sku\":\"b\",\"quantity\":3}],"
                             "\"timeToPay\":9.5,\"pin\":\"******\",\"is_paid\":true}");
    order.time_to_pay.reset();
    order.lines.clear();
    CHECK(to_json(order).find("\"lines\":[],\"timeToPay\":null") != std::string::npos);
    CHECK_EQ(to_json(std::vector<double>{0, 1.25, 9999999999.99, std::numeric_limits<double>::infinity()}), "[0.0,1.25,9999999999.99,null]");
    CHECK_EQ(to_json(0.1f), "0.1");
    CHECK_EQ(to_json(std::numeric_limits<std::int64_t>::min()), "-9223372036854775808");
    CHECK_EQ(to_json(std::numeric_limits<std::uint64_t>::max()), "18446744073709551615");
}

void reading() {
    const auto order = from_json<shop::Order>(" {\"\\u0069d\": 7, \"customer\": \"ann\\u00e9\\ud83d\\ude00\\/\", \"other\": [1, {\"id\": 9}], \"lines\": [{\"sku\": 12.50, \"quantity\": 2}], "
                                              "\"timeToPay\": 1e1, \"is_paid\": true, \"id\": 8}\r\n");
    CHECK(static_cast<bool>(order));
    CHECK_EQ(order.value().id, 8);
    CHECK_EQ(order.value().customer, "ann\xC3\xA9\xF0\x9F\x98\x80/");
    CHECK_EQ(order.value().lines.at(0).sku, "12.50"); // With the letters that the number has in the text.
    CHECK_EQ(order.value().lines.at(0).quantity, 2);
    CHECK(order.value().time_to_pay == 10.0 && order.value().paid);
    CHECK(from_json<std::vector<int>>("[]").value().empty());
    CHECK(!from_json<std::optional<int>>("null").value());
    CHECK_EQ(from_json<std::uint64_t>("18446744073709551615").value(), std::numeric_limits<std::uint64_t>::max());
    CHECK(from_json<std::chrono::milliseconds>("\"PT1.5S\"").value() == std::chrono::milliseconds{1500});
}

void every_fault_of_the_fields() {
    CHECK_EQ(refused<shop::Order>(R"({"id":"5","customer":"","lines":[{"quantity":0},{"sku":" ","quantity":1.5},7],"timeToPay":0.5,"is_paid":1})"),
             "0002 id whole_number; 0003 customer size(1, 10); 0004 lines[0].sku required; 0003 lines[0].quantity at_least(1); 0003 lines[1].sku not_blank; "
             "0002 lines[1].quantity whole_number; 0002 lines[2] object; 0003 timeToPay at_least(1); 0002 is_paid bool");
    CHECK_EQ(refused<shop::Order>("[]"), "0002 object");
    CHECK_EQ(refused<shop::Order>("null"), "0002 object");
    CHECK_EQ(refused<shop::Order>("{}"), refused<shop::Order>(R"({"customer":null})"));
    CHECK_EQ(refused<std::int8_t>("128"), "0002 whole_number");
    CHECK_EQ(refused<unsigned>("-1"), "0002 whole_number");
    CHECK_EQ(refused<int>("1e2"), "0002 whole_number");
    CHECK_EQ(refused<double>("1e999"), "0002 number");
    // An earlier member that comes again gives no fault of its field. It must still be JSON.
    CHECK_EQ(refused<shop::Line>(R"({"sku":[],"sku":"a"})"), "accepted");
    std::string many = "[";
    for (int at = 0; at < 300; ++at) many += "true,";
    CHECK_EQ(from_json<std::vector<int>>(many + "1]").error().faults().size(), 100u);
}

void what_is_no_json() {
    for (const std::string_view text :
         {"", " ", "{", "}", "[", "[1", "[1,", "[1,]", "[,1]", "{\"a\"}", "{\"a\":}", "{\"a\":1,}", "{a:1}", "{\"a\":1 \"b\":2}", "{1:2}", "[1}", "{\"a\":1]", "'a'", "nul", "nulll", "True", "+1", "01",
          "-", "-01", "1.", ".5", "1e", "1e+", "0x10", "NaN", "Infinity", "-Infinity", "1 2", "[] []", "\"", "\"\\", "\"\\x\"", "\"\\u12\"", "\"\\u12g4\"", "\"\\u0000\"", "\"\\ud800\"", "\"\\udc00\"",
          "\"\\ud800\\u0041\"", "\"\\ud800x\"", "\"\t\"", "\"\x7F\xC0\x80\"", "\"\xED\xA0\x80\"", "\"\xF5\x80\x80\x80\"", "\"\xC3\"", "\xEF\xBB\xBF{}", "/* a */ 1", "1 // a", "[1]\v"}) {
        const auto read = from_json<std::vector<int>>(text);
        CHECK(!read);
        CHECK_EQ(read.error().faults().size(), 1u);
        if (read.error().faults()[0].code != jumper::codes::malformed_json) std::printf("    text: %s\n", std::string(text).c_str());
        CHECK(read.error().faults()[0].code == jumper::codes::malformed_json);
    }
    CHECK_EQ(refused<int>(std::string_view("1\0", 2)), "0001 1");
    CHECK_EQ(refused<int>("  x"), "0001 2");
    CHECK_EQ(from_json<std::string>("\"\x7F\"").value(), "\x7F"); // RFC 8259 allows it.
}

void the_nesting() {
    const auto nested = [](std::size_t depth) { return std::string(depth, '[') + std::string(depth, ']'); };
    CHECK_EQ(refused<shop::Node>("[[1]]", {1}), "0005 1");
    CHECK_EQ(refused<shop::Node>("[[1]]", {2}), "0002 object");
    CHECK_EQ(refused<shop::Node>("1", {0}), "0002 object");
    CHECK_EQ(refused<shop::Node>("[1]", {0}), "0005 0");
    CHECK_EQ(refused<shop::Node>(nested(1001)), "0002 object"); // The innermost list sits inside 1000 others.
    CHECK_EQ(refused<shop::Node>(nested(1002)), "0005 1000");
    CHECK_EQ(refused<shop::Node>(std::string(1000000, '[')), "0005 1000");
    CHECK_EQ(refused<shop::Node>(std::string(3000000, '['), {2000000, 3000000}), "0005 2000000"); // The text costs no stack.
    // A struct that holds itself.
    std::string tree;
    for (int at = 0; at < 499; ++at) tree += "{\"name\":\"n\",\"children\":[";
    tree += "{\"name\":\"last\"}";
    for (int at = 0; at < 499; ++at) tree += "]}";
    const auto root = from_json<shop::Node>(tree);
    CHECK(static_cast<bool>(root));
    CHECK_EQ(from_json<shop::Node>(to_json(root.value())).value().children.size(), 1u);
}

// A client decides what is in the text. Nothing is kept of a member that no field has, and little of items that no field takes.
#ifndef JUMPER_TEST_CANNOT_REPLACE_NEW
template <class T> std::size_t costs(const std::string& text, std::size_t most) {
    const std::size_t before = most_held = held;
    static_cast<void>(from_json<T>(text, {.list_items = text.size()})); // The limit of the items would hide what the reader keeps.
    check::that(most_held - before < most, (text.substr(0, 60) + " costs " + std::to_string(most_held - before) + " bytes").c_str(), __FILE__, __LINE__);
    return most_held - before;
}
void what_a_text_costs() {
    const auto many = [](const std::string& item, std::size_t size = 1'000'000) {
        std::string out = item;
        while (out.size() < size) out += "," + item;
        return out;
    };
    const std::string texts[] = {"{\"x\":[" + many("0") + "]}",
                                 "{\"x\":{" + many("\"id\":{\"lines\":[{}]}") + "}}",
                                 "{" + many("\"x\":\"id\"") + "}",
                                 "{\"lines\":[" + many("0") + "]}",
                                 "{\"lines\":[" + many("[0]") + "]}",
                                 "{\"id\":[" + many("{\"id\":0}") + "]}"};
    for (const std::string& text : texts) costs<shop::Order>(text, 300'000);

    // A struct without a list costs no more than its text, whatever comes in which order and how often: one copy of the
    // letters that count or of a name with an escape, and a little for the reader itself.
    std::vector<std::string> units{R"("\u006eame":"a")", R"("name":"\u0061")", R"("x\n":{"name":[0]})"};
    for (const char* name : {"name", "note", "count", "paid", "took", "from", "to"})
        for (const char* value : {"0", "null", "true", "\"\"", "\"a\"", "[]", "{}", "[0,[0],{\"town\":0}]", "{\"town\":0,\"town\":0}", "{\"x\":0,\"street\":null,\"height\":1,\"town\":{\"town\":0}}"})
            units.push_back('"' + std::string(name) + "\":" + value);
    std::size_t worst = 0; // Of a text of a megabyte.
    const auto fixed = [&worst](const std::string& text) {
        const std::size_t cost = costs<shop::Visit>(text, text.size() + 100'000);
        if (text.size() > 900'000) worst = std::max(worst, cost * 1000 / text.size());
    };
    std::string each;
    for (const std::string& unit : units) {
        fixed("{" + many(unit, 200'000) + "}");
        fixed(R"({"from":{"town":"a"},)" + many(unit, 200'000) + R"(,"to":{}})");
        fixed(R"({"to":{)" + many(unit, 200'000) + "}}");
        each += (each.empty() ? "" : ",") + unit;
    }
    fixed("{" + many(each) + "}");
    fixed("{" + many(R"("from":{"street":"a"},"name":0,"to":{"town":[]},"name":"b")") + "}");
    const std::string long_text(1'000'000, 'a'), deep(999, '[');
    fixed(R"({"name":")" + long_text + R"("})");
    fixed(R"({"name":"\n)" + long_text + R"("})");
    fixed(R"({"took":"\n)" + long_text + R"("})");
    fixed(R"({"count":)" + std::string(1'000'000, '1') + "}");
    fixed(R"({"to":{"street":")" + long_text + R"("},"to":{"street":"\n"}})");
    fixed(R"({"\n)" + long_text + R"(":0})");
    fixed(R"({"name":)" + deep + std::string(999, ']') + "," + many(R"("note":)" + deep + std::string(999, ']')) + "}");
    fixed(many(R"({"name":0})"));
    std::printf("     at most %zu.%03zu bytes for a byte of a text without a list\n", worst / 1000, worst % 1000);
}
#endif
// What no field has is still read: it must be JSON, and no deeper than the limit.
void members_that_no_field_has() {
    CHECK_EQ(refused<shop::Line>(R"({"x":[{"sku":1,"quantity":[2]},"\u0061",null,{}],"sku":"a","\u0071uantity":5,"y":{"quantity":0}})"), "accepted");
    CHECK_EQ(from_json<shop::Line>(R"({"x":{"quantity":7},"\u0071uantity":5,"sku":"a","y":[{"quantity":8}]})").value().quantity, 5);
    for (const std::string_view bad : {R"({"x":[1,2},"sku":"a"})", R"({"x":{"a":1,},"sku":"a"})", R"({"x":{"a" 1},"sku":"a"})", R"({"x":{1:2},"sku":"a"})", R"({"x":01,"sku":"a"})",
                                       R"({"x":"\q","sku":"a"})", R"({"x":[[{"y":nul}]],"sku":"a"})", R"({"x":{}]})", R"({"x":[}})", R"({"sku":["a"})"})
        CHECK_EQ(refused<shop::Line>(bad).substr(0, 4), "0001");
    CHECK_EQ(refused<shop::Line>(R"({"x":[[1]],"sku":"a"})", {3}), "accepted");
    CHECK_EQ(refused<shop::Line>(R"({"x":[[1]],"sku":"a"})", {2}), "0005 2");
    // Items of another kind, and a good one behind more of them than faults are told.
    std::string items = "{\"lines\":[";
    for (int at = 0; at < 150; ++at) items += at % 2 == 0 ? "[{}]," : "7,";
    CHECK_EQ(from_json<shop::Order>(items + "{}]}").error().faults().size(), 100u);
    CHECK_EQ(refused<std::vector<std::optional<shop::Line>>>("[null,{\"sku\":\"a\"},null,3]"), "0002 [3] object");
}

// The last of several members with one name counts, and it leaves nothing of the others behind. What stands between them stays.
void members_that_come_again() {
    const auto visit = from_json<shop::Visit>(R"({"name":"a","from":{"town":"b","street":"c","town":"d"},"count":1,"to":{"town":"e"},"name":[{"name":0}],"from":{"town":"f"},"count":2,"na\u006de":"g","note":null,"note":"h"})");
    CHECK(static_cast<bool>(visit));
    CHECK(visit.value().name == "g" && visit.value().note == "h" && visit.value().count == 2);
    CHECK(visit.value().from.town == "f" && !visit.value().from.street && visit.value().to && visit.value().to->town == "e");
    CHECK_EQ(refused<shop::Visit>(R"({"to":{"town":"a"},"name":"a","from":7,"count":"x","to":{"height":"x","town":"","height":[]},"name":null,"count":true})"),
             "0004 name required; 0002 count whole_number; 0002 from object; 0003 to.town not_blank; 0002 to.height number");
    const auto order = from_json<shop::Order>(R"({"customer":"a","lines":[{"sku":"a"},{"sku":"b"}],"id":1,"lines":[{"sku":"c","quantity":1,"sku":"d"},{"quantity":5,"sku":"e","quantity":6}],"customer":"b","id":2})");
    CHECK(static_cast<bool>(order));
    CHECK(order.value().customer == "b" && order.value().id == 2 && order.value().lines.size() == 2);
    CHECK(order.value().lines[0].sku == "d" && order.value().lines[1].sku == "e" && order.value().lines[1].quantity == 6);
}
// `null` is an item of a list whose items may be empty. However many come, the items behind them are read.
void a_list_with_many_nulls() {
    std::string text = "[";
    for (int at = 0; at < 101; ++at) text += "null,";
    const auto lines = from_json<std::vector<std::optional<shop::Line>>>(text + R"({"sku":"a","quantity":7}])");
    CHECK(static_cast<bool>(lines));
    CHECK(lines.value().size() == 102 && !lines.value()[100] && lines.value()[101] && lines.value()[101]->quantity == 7);
    CHECK_EQ(refused<std::vector<std::optional<shop::Line>>>(text + "3]"), "0002 [101] object");
}

// The lists of one text hold 10,000 items together, and the reader stops at the next one.
void how_many_items() {
    const auto list = [](std::size_t count, const std::string& item) {
        std::string out = "[";
        for (std::size_t at = 0; at < count; ++at) out += (at == 0 ? "" : ",") + item;
        return out + "]";
    };
    CHECK_EQ(refused<std::vector<int>>(list(10'000, "1")), "accepted");
    CHECK_EQ(refused<std::vector<int>>(list(10'001, "1")), "0007 10000");
    CHECK_EQ(refused<std::vector<int>>(list(10'001, "1"), {.list_items = 10'001}), "accepted");
    CHECK_EQ(refused<std::vector<std::vector<int>>>("[[1,2],[3]]", {.list_items = 5}), "accepted");
    CHECK_EQ(refused<std::vector<std::vector<int>>>("[[1,2],[3]]", {.list_items = 4}), "0007 4");
    CHECK_EQ(refused<std::vector<int>>("[ ]", {.list_items = 0}), "accepted");
    CHECK_EQ(refused<std::vector<int>>("[1", {.list_items = 0}), "0007 0"); // It stops there, and sees no end that is missing.
    // A list that no field has, one of the wrong kind, and one of a member that comes again.
    CHECK_EQ(refused<shop::Line>(R"({"sku":"a","x":)" + list(10'000, "{}") + "}"), "accepted");
    CHECK_EQ(refused<shop::Line>(R"({"sku":"a","x":)" + list(10'001, "{}") + "}"), "0007 10000");
    CHECK_EQ(refused<shop::Line>(R"({"sku":[1,2,3]})", {.list_items = 2}), "0007 2");
    CHECK_EQ(refused<std::vector<shop::Line>>(list(10'001, "7")), "0007 10000");
    CHECK_EQ(refused<shop::Order>(R"({"customer":"a","lines":[{"sku":"a"}],"lines":[{"sku":"b"}]})", {.list_items = 1}), "0007 1");
    // The members of an object are no items, here.
    std::string members = R"({"sku":"a")";
    for (int at = 0; at < 20'000; ++at) members += R"(,"x":{})";
    CHECK_EQ(refused<shop::Line>(members + "}"), "accepted");
}

std::string value_refused(std::string_view text, jumper::JsonLimits limits = {}) {
    const auto read = jumper::Json::parse(text, limits);
    if (read) return "accepted";
    CHECK(read.error().code() == jumper::codes::json_refused);
    return faults_of(read.error());
}
// `Json::parse` keeps every member, so there a member counts as an item.
void a_value_of_any_form() {
    using jumper::Json;
    CHECK_EQ(value_refused(R"({"a":1,"b":{"c":2}})", {.list_items = 3}), "accepted");
    CHECK_EQ(value_refused(R"({"a":1,"b":{"c":2}})", {.list_items = 2}), "0007 2");
    CHECK_EQ(value_refused(R"({"a":1,"a":2})", {.list_items = 1}), "0007 1");
    CHECK_EQ(value_refused(R"([{"a":[1]}])", {.list_items = 3}), "accepted");
    CHECK_EQ(value_refused(R"([{"a":[1]}])", {.list_items = 2}), "0007 2");
    std::string members = R"({"x":0)";
    for (int at = 1; at < 10'000; ++at) members += R"(,"x":0)";
    CHECK_EQ(value_refused(members + "}"), "accepted");
    CHECK_EQ(value_refused(members + R"(,"x":0})"), "0007 10000");
    CHECK_EQ(value_refused("[[1]]", {.nesting = 1}), "0005 1");
    for (const std::string_view bad : {"", "{", "[1,]", R"({"a":1,})", R"({"a"})", "[1 2]", "nul", "1 2"}) CHECK_EQ(value_refused(bad).substr(0, 4), "0001");

    const Json all = Json::parse(R"( {"id":7,"n\u0061me":"a\u00e9\n","list":[true,null,[1,2.5],{"x":false}],"id":8,"none":null,"big":1E400,"":"empty"} )").value();
    CHECK(all.kind() == Json::Kind::object && all.size() == 7 && all["id"].as_number() == 8.0);
    CHECK_EQ(all["name"].as_text().value(), "a\xC3\xA9\n");
    CHECK_EQ(all[""].as_text().value(), "empty");
    const Json list = all["list"];
    CHECK(list.kind() == Json::Kind::list && list.size() == 4 && list[0].as_bool() == true && list[1].kind() == Json::Kind::null);
    CHECK(list[2][1].as_number() == 2.5 && list[3]["x"].as_bool() == false && list[3]["x"].kind() == Json::Kind::boolean);
    CHECK(all["none"].kind() == Json::Kind::null && all["absent"].kind() == Json::Kind::null && list[4].kind() == Json::Kind::null);
    CHECK(all["big"].kind() == Json::Kind::number && !all["big"].as_number());
    CHECK(!all["id"].as_text() && !all["name"].as_number() && !list.as_bool() && list["x"].kind() == Json::Kind::null && all[1].kind() == Json::Kind::null);
    CHECK(Json().kind() == Json::Kind::null && Json().size() == 0 && Json()["a"][1].kind() == Json::Kind::null);
    // A part keeps the whole alive, and a deep text costs no stack.
    const Json part = Json::parse(R"({"a":[{"b":"kept"}]})").value()["a"][std::size_t{0}]["b"];
    CHECK_EQ(part.as_text().value(), "kept");
    const std::size_t depth = 200'000;
    Json deep = Json::parse(std::string(depth, '[') + std::string(depth, ']'), {.nesting = depth, .list_items = depth}).value();
    for (std::size_t at = 1; at < depth; ++at) deep = deep[std::size_t{0}];
    CHECK(deep.kind() == Json::Kind::list && deep.size() == 0);
}

// Every prefix of a good text, and the text with one byte changed. The sanitizers look at it.
void damaged_text() {
    const std::string good = R"({"id":-7,"customer":"a\u00e9\ud83d\ude00\n","lines":[{"sku":"x","quantity":2},{}],"timeToPay":1.5e1,"pin":null,"is_paid":false})";
    std::size_t accepted = 0;
    for (std::size_t size = 0; size < good.size(); ++size) CHECK(!from_json<shop::Order>(std::string_view(good).substr(0, size)));
    for (std::size_t at = 0; at < good.size(); ++at)
        for (int byte = 0; byte < 256; ++byte) {
            std::string text = good;
            text[at] = static_cast<char>(static_cast<unsigned char>(byte));
            const std::unique_ptr<char[]> exact(new char[text.size()]); // No byte behind it, so a read too far is seen.
            std::copy(text.begin(), text.end(), exact.get());
            accepted += static_cast<bool>(from_json<shop::Order>(std::string_view(exact.get(), text.size())));
        }
    std::printf("     %zu of %zu damaged texts were still an order\n", accepted, good.size() * 256);
}

void fields_that_are_left_out() {
    shop::Card card;
    CHECK_EQ(to_json(card), R"({"id":0,"plain":"","rest":{}})");
    CHECK_EQ(to_json(shop::Rest{}), "{}"); // The outermost value is always written.
    CHECK_EQ(to_json(std::vector<shop::Rest>(2)), "[{},{}]");
    card.note = ""; // It holds something.
    card.tags = std::vector<std::string>{};
    card.rest.name = "x";
    CHECK_EQ(to_json(card), R"({"id":0,"note":"","tags":[],"plain":"","rest":{"name":"x"}})");
    card.note = "n";
    card.sizes = {0};
    card.scan = {};
    CHECK_EQ(to_json(card), R"({"id":0,"note":"n","tags":[],"sizes":[0],"plain":"","rest":{"name":"x"}})");

    // What was left out reads back as the default of the struct says, and an optional is always empty again.
    const auto back = from_json<shop::Card>(to_json(shop::Card{}));
    CHECK(back && !back->note && !back->tags && back->sizes.empty());
    CHECK_EQ(to_json(shop::Labels{{}, {}}), "{}");
    const auto labels = from_json<shop::Labels>("{}");
    CHECK(labels && labels->all.size() == 1 && !labels->one);
}

} // namespace

int main(int argc, char** argv) {
    return check::run(argc, argv, {{"writing", writing}, {"reading", reading}, {"every_fault_of_the_fields", every_fault_of_the_fields}, {"what_is_no_json", what_is_no_json},
                                   {"the_nesting", the_nesting}, {"damaged_text", damaged_text},
#ifndef JUMPER_TEST_CANNOT_REPLACE_NEW
                                   {"what_a_text_costs", what_a_text_costs},
#endif
                                   {"members_that_no_field_has", members_that_no_field_has}, {"members_that_come_again", members_that_come_again},
                                   {"a_list_with_many_nulls", a_list_with_many_nulls}, {"fields_that_are_left_out", fields_that_are_left_out},
                                   {"how_many_items", how_many_items}, {"a_value_of_any_form", a_value_of_any_form}});
}
