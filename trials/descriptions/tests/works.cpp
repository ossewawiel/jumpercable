// A user's program: C++20, and it includes no JSON library.
#include <cstdio>
#include <jumper/readers.hpp>

#include "types.hpp"

#if __has_include(<glaze/json.hpp>)
#error "a user can reach Glaze"
#endif
#if __cplusplus >= 202302L || (defined(_MSVC_LANG) && _MSVC_LANG >= 202302L)
#error "this must build as C++20"
#endif

const jumper::shape& order_from_another_file();

namespace {
int failed = 0;
void same(std::string_view what, std::string_view got, std::string_view want) {
    if (got == want) return;
    ++failed;
    std::printf("FAILED %.*s\n  got  %.*s\n  want %.*s\n", static_cast<int>(what.size()), what.data(), static_cast<int>(got.size()), got.data(),
                static_cast<int>(want.size()), want.data());
}
std::string words(const std::vector<jumper::fault>& faults) {
    std::string out;
    for (const auto& f : faults) out += f.where + " = '" + f.value + "' from " + f.source + ": needs " + f.expected + "; ";
    return out;
}

void json() {
    using jumper::read_json;
    shop::Order order;
    same("read", words(read_json(order, R"({"id": 9007199254740993, "customerName": "Zo\u00eb \"Z\"", "discount": 10, "to": {"street": "Main", "number": 3},
        "lines": [{"sku": "a", "quantity": 2}, {"sku": "b"}], "timeToPay": "2m", "apiKey": "k", "mass": 1.5, "paid": true, "cached": 1, "new": [{"x": null}]})")), "");
    same("a skipped field stays", std::to_string(order.cached), "7");
    const std::string written = jumper::write_json(order);
    same("write", written, "{\"id\":9007199254740993,\"customerName\":\"Zo\xc3\xab \\\"Z\\\"\",\"discount\":10,\"to\":{\"street\":\"Main\",\"number\":3},"
        "\"lines\":[{\"sku\":\"a\",\"quantity\":2},{\"sku\":\"b\",\"quantity\":1}],\"timeToPay\":\"2m\",\"apiKey\":\"******\",\"mass\":1.5,\"paid\":true}");
    shop::Order again;
    read_json(again, written);
    again.api_key = "k";
    same("round trip", jumper::write_json(again), written);

    same("broken rules", words(read_json(order, R"({"customerName": "", "to": {"street": "", "number": 0}, "lines": [{"quantity": 1}, {"quantity": 100}], "timeToPay": "0s"})")),
         "customerName = '' from body: needs not empty; to.street = '' from body: needs not empty; to.number = '0' from body: needs at least 1; "
         "lines[1].quantity = '100' from body: needs at most 99; timeToPay = '0d' from body: needs at least 1s; ");
    const auto where = [&](const std::string& body) { shop::Order o; const auto f = read_json(o, body); return f.empty() ? "accepted" : f[0].where + "|" + f[0].expected; };
    same("wrong type, deep", where(R"({"lines": [{"sku": "a"}, {"sku": 5}]})"), "lines[1].sku|JSON that fits string");
    same("number too large", where(R"({"to": {"number": 3000000000}})"), "to.number|JSON that fits int");
    same("a time that whole seconds cannot hold", where(R"({"timeToPay": "20ms"})"), "timeToPay|JSON that fits duration");
    same("a part of a number", where(R"({"to": {"number": 1.5}})"), "to.number|JSON that fits int");
    same("null where no null fits", where(R"({"customerName": null})"), "customerName|JSON that fits string");
    same("null for an optional", where(R"({"customerName": "a", "discount": null, "to": {"street": "s", "number": 1}})"), "accepted");
    for (const char* body : {"", "{", "[]", "nul", "{\"id\":1,}", "{\"id\" 1}", "{\"id\":1} x", "{\"new\": [1,}", "{\"new\": tru}", "{'id':1}", "{\"id\":01}", "{\"id\":1 \"paid\":true}"})
        if (where(body) == "accepted" || where(body).find("JSON") == std::string::npos) same(std::string("must be refused: ") + body, where(body), "refused");
    same("another order, and a key with an escape", where(R"({"to": {"numb\u0065r": 2, "street": "s"}, "\u0063ustomerName": "a"})"), "accepted");
    same("the text of a field is not its key", where(R"({"to": {"street": "s", "number": 1}, "customer_name": "a"})"), "customerName|not empty");
    shop::Tree tree;
    same("a type that holds itself", words(read_json(tree, R"({"name":"a","children":[{"name":"b","children":[{"name":"c"}]}]})")), "");
    same("a type that holds itself", jumper::write_json(tree), R"({"name":"a","children":[{"name":"b","children":[{"name":"c","children":[]}]}]})");
    std::string deep, end;
    for (int i = 0; i < 100000; ++i) { deep += "{\"children\":["; end += "]}"; }
    same("deep nesting is refused", read_json(tree, deep + end).empty() ? "accepted" : "refused", "refused");
    deep = "{\"new\":";
    deep.append(1000000, '[');
    same("deep nesting of an unknown field is refused", read_json(tree, deep).empty() ? "accepted" : "refused", "refused");
}

void settings() {
    const std::vector<jumper::setting> good{{"shop.id", "4", "file"}, {"shop.customer-name", "Ann", "file"}, {"shop.customer-name", "Ben", "environment"},
        {"shop.to.street", "Main", "file"}, {"shop.to.number", "7", "file"}, {"shop.lines[0].sku", "a", "file"}, {"shop.lines[1].sku", "b", "file"},
        {"shop.time-to-pay", "3m", "file"}, {"other.id", "x", "file"}};
    shop::Order order;
    same("settings", words(jumper::bind(order, "shop", good)), "");
    same("settings", jumper::write_json(order), R"({"id":4,"customerName":"Ben","discount":null,"to":{"street":"Main","number":7},"lines":[{"sku":"a","quantity":1},{"sku":"b","quantity":1}],"timeToPay":"3m","apiKey":"******","mass":0,"paid":false})");
    const std::vector<jumper::setting> bad{{"shop.id", "four", "app.yaml:2"}, {"shop.to.number", "0", "app.yaml:5"}, {"shop.time-to-pay", "5 parsecs", "environment"},
        {"shop.idd", "1", "app.yaml:9"}, {"shop.lines[0].quantity", "100", "command line"}};
    shop::Order wrong;
    same("every fault in one run", words(jumper::bind(wrong, "shop", bad)),
         "shop.id = 'four' from app.yaml:2: needs a value of type long long; shop.time-to-pay = '5 parsecs' from environment: needs a value of type duration; "
         "shop.idd = '' from app.yaml:9: needs a key that exists; shop.customer-name = '' from default: needs not empty; shop.to.street = '' from default: needs not empty; "
         "shop.to.number = '0' from app.yaml:5: needs at least 1; shop.lines[0].quantity = '100' from command line: needs at most 99; ");
}

struct Login { int pin = 0; };
constexpr auto describe(jumper::type<Login>) { return jumper::fields(jumper::field<&Login::pin>(jumper::secret, jumper::min(1000))); }
struct Open { int pin = 0; };  // Only the field that holds it is secret
constexpr auto describe(jumper::type<Open>) { return jumper::fields(jumper::field<&Open::pin>(jumper::min(1000))); }
struct Vault { Open one; std::vector<Open> all; std::optional<Open> maybe; };
constexpr auto describe(jumper::type<Vault>) {
    using namespace jumper;
    return fields(field<&Vault::one>(secret), field<&Vault::all>(secret), field<&Vault::maybe>(secret));
}
struct Limits { unsigned long long most = 0; unsigned short small = 0; double part = 0; std::vector<std::string> tags; std::chrono::milliseconds wait{}; };
constexpr auto describe(jumper::type<Limits>) {
    using namespace jumper;
    return fields(field<&Limits::most>(max(10)), field<&Limits::small>(), field<&Limits::part>(max(1)), field<&Limits::tags>(not_empty), field<&Limits::wait>());
}

void edges() {
    Login login;
    const std::vector<jumper::setting> wrong{{"login.pin", "hunter2", "file"}}, low{{"login.pin", "12", "file"}};
    same("a secret is not in a fault", words(jumper::bind(login, "login", wrong)), "login.pin = '******' from file: needs a value of type int; ");
    same("a secret is not in a broken rule", words(jumper::bind(login, "login", low)), "login.pin = '******' from file: needs at least 1000; ");
    same("a secret is not in a JSON fault", words(jumper::read_json(login, R"({"pin":"hunter2"})")).find("hunter2") == std::string::npos ? "hidden" : "shown", "hidden");
    Vault vault;
    const std::vector<jumper::setting> inside{{"v.one.pin", "hunter2", "f"}, {"v.all[0].pin", "hunter3", "f"}, {"v.maybe.pin", "77", "f"}};
    same("a secret covers what is inside it", words(jumper::bind(vault, "v", inside)),
         "v.one.pin = '******' from f: needs a value of type int; v.all[0].pin = '******' from f: needs a value of type int; v.maybe.pin = '******' from f: needs at least 1000; ");
    same("a secret covers what is inside it, in JSON", words(jumper::read_json(vault, R"({"one":{"pin":12},"all":[{"pin":13}],"maybe":{"pin":14}})")),
         "one.pin = '******' from body: needs at least 1000; all[0].pin = '******' from body: needs at least 1000; maybe.pin = '******' from body: needs at least 1000; ");
    Limits limits;
    const std::vector<jumper::setting> s{{"l.most", "18446744073709551615", "f"}, {"l.small", "65536", "f"}, {"l.part", "nan", "f"}, {"l.tags", "a, b", "f"}, {"l.wait", "9223372036854775807d", "f"}};
    same("edges", words(jumper::bind(limits, "l", s)), "l.small = '65536' from f: needs a value of type unsigned short; l.wait = '9223372036854775807d' from f: needs a value of type duration; "
         "l.most = '18446744073709551615' from f: needs at most 10; l.part = 'nan' from f: needs at most 1; ");
    same("a list from one value", jumper::write_json(limits).find(R"("tags":["a","b"])") == std::string::npos ? "missing" : "there", "there");
}

void rows() {
    const std::vector<jumper::column> columns{{"active", "bool"}, {"id", "int8"}, {"extra", "json"}, {"owner_name", "text"}, {"balance", "numeric"}};
    shop::Account account;
    same("a row", words(jumper::read_row(account, columns, {"t", "7", "{}", "Ann", "10.50"})), "");
    same("a row", jumper::write_json(account), R"({"id":7,"ownerName":"Ann","balance":10.5,"active":true})");
    same("null for an optional", words(jumper::read_row(account, columns, {"f", "7", "{}", "Ann", std::nullopt})), "");
    same("null for an optional", account.balance ? "a value" : "empty", "empty");
    same("null where none fits", words(jumper::read_row(account, columns, {"f", "7", "{}", std::nullopt, std::nullopt})),
         "column owner_name, field Account::owner_name = 'null' from text: needs a value. Use std::optional if the column can be null; ");
    const std::vector<jumper::column> wrong{{"id", "text"}, {"owner_name", "text"}, {"active", "bool"}};
    same("columns are checked without a row", words(jumper::check_columns<shop::Account>(wrong)),
         "column id, field Account::id = '' from text: needs a column that fits long long; column balance, field Account::balance = '' from query: needs a column with this name; ");
}
}  // namespace

int main() {
    if (&order_from_another_file() != &jumper::shape_of<shop::Order>()) { ++failed; std::puts("FAILED two files have two tables"); }
    json();
    settings();
    edges();
    rows();
    std::printf("%d failed\n", failed);
    return failed == 0 ? 0 : 1;
}
