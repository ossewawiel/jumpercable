#include "check.hpp"

#include <jumper/json/json.hpp>

#include <chrono>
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
// How many bytes the program has asked for.
static std::size_t allocated = 0;
void* operator new(std::size_t size) {
    allocated += size;
    if (void* const made = std::malloc(size)) return made;
    throw std::bad_alloc();
}
void* operator new(std::size_t size, const std::nothrow_t&) noexcept { return allocated += size, std::malloc(size); }
void operator delete(void* of) noexcept { std::free(of); }
void operator delete(void* of, std::size_t) noexcept { std::free(of); }
#endif

namespace shop {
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
    CHECK_EQ(refused<shop::Node>(std::string(3000000, '['), {2000000}), "0005 2000000"); // The text costs no stack.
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
void what_a_text_costs() {
    const auto many = [](const std::string& item) {
        std::string out = item;
        while (out.size() < 1'000'000) out += "," + item;
        return out;
    };
    const std::string texts[] = {"{\"x\":[" + many("0") + "]}",
                                 "{\"x\":{" + many("\"id\":{\"lines\":[{}]}") + "}}",
                                 "{" + many("\"x\":\"id\"") + "}",
                                 "{\"lines\":[" + many("0") + "]}",
                                 "{\"lines\":[" + many("[0]") + "]}",
                                 "{\"id\":[" + many("{\"id\":0}") + "]}"};
    for (const std::string& text : texts) {
        const std::size_t before = allocated;
        static_cast<void>(from_json<shop::Order>(text));
        const std::size_t cost = allocated - before;
        check::that(cost < 300'000, (text.substr(0, 20) + " costs " + std::to_string(cost) + " bytes").c_str(), __FILE__, __LINE__);
    }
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

} // namespace

int main(int argc, char** argv) {
    return check::run(argc, argv, {{"writing", writing}, {"reading", reading}, {"every_fault_of_the_fields", every_fault_of_the_fields}, {"what_is_no_json", what_is_no_json},
                                   {"the_nesting", the_nesting}, {"damaged_text", damaged_text},
#ifndef JUMPER_TEST_CANNOT_REPLACE_NEW
                                   {"what_a_text_costs", what_a_text_costs},
#endif
                                   {"members_that_no_field_has", members_that_no_field_has}});
}
