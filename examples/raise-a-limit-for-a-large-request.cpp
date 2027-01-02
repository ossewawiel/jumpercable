// Task: raise a limit for a large request, and know what a client gets at each limit (WEB-07, D-87). The common case, a failure and a test.
//
// Every limit of the server is on with no code, and none can be switched off. Three of them count what a body takes:
//
//     server:
//       max-request-body-size: 1MB            # one body. One byte more: 413
//       max-total-request-body-size: 8MB      # every body that the server holds at one moment, together. A body that does not fit: 503
//       max-json-list-items: 10000            # the items of all lists in one body, together. One more: 400
//
// The first two count bytes before any code of the application runs. The third holds when the library reads the body
// for a handler. A rule of the field list, such as `size(1, 500)`, is checked after the reading: it says what the
// application accepts, and it does not keep a long list out of memory.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/test/test.hpp>
#include <jumper/web/web.hpp>

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "shop/shop_fields.hpp"

struct Import {
    std::string customer;
    std::vector<shop::Line> lines;
};
constexpr auto describe(jumper::type<Import>) {
    using namespace jumper;
    return fields(field<&Import::customer>(not_blank), field<&Import::lines>(not_empty));
}

// 1. The common case: a route that takes a long list. The handler needs no code for a limit. This service expects up to
// 50,000 lines in one import, so its `application.yaml` says:
//
//     server:
//       max-json-list-items: 50000
//       max-request-body-size: 4MB
//       max-total-request-body-size: 32MB     # never smaller than one body: the start refuses that
class ImportApi {
public:
    explicit ImportApi(shop::Orders& orders) : orders_(orders) {}
    jumper::Response take(Import import) {
        const long long id = orders_.place(import.customer, std::move(import.lines));
        return jumper::Response{201}.with_header("location", "/orders/" + std::to_string(id));
    }

private:
    shop::Orders& orders_;
};

// 2. A failure: what a client gets, and what the log says.
//
// One item too many, in the body of one request. The answer names the limit and no value:
//     400 {"status":400,"title":"Bad Request","detail":"...","instance":"/imports"}
//
// All bodies together are over `server.max-total-request-body-size`. The request is sound, and the server is full, so the
// answer is 503 with the header `retry-after: 1`, and the client may send the request again:
//     503 {"status":503,"title":"Service Unavailable","instance":"/imports"}
// The log has one warning when the refusing begins, and then at most one every ten seconds, with the count since the last one:
//     WARN JUMPER-HTTP-0005: the request bodies together are over server.max-total-request-body-size  limit=8388608 held=8126464 refused=17

// A handler that reads a text itself gives its own limits, and gets a fault, not an answer:
bool a_long_list_is_refused_by_the_reader() {
    const jumper::Result<Import> import = jumper::from_json<Import>(R"({"customer":"ann","lines":[{},{},{}]})", jumper::JsonLimits{.list_items = 2});
    if (import) return false;
    const jumper::Fault& fault = import.error().faults().front(); // one fault: the reader stops at the third item
    return fault.code == jumper::codes::too_many_items && fault.detail("limit")->value == "2";
}

// 3. A test: the limit of the server, over HTTP. The test sets the limit to 3, so it needs no long body.
void imports(jumper::Registry& app) {
    app.settings<shop::OrderSettings>("orders");
    app.add<shop::SystemClock>().as<shop::Clock>();
    app.add<shop::MemoryStore>().as<shop::Store>();
    app.add<shop::Orders>(jumper::deps<shop::Store, shop::OrderSettings>{});
    app.add<ImportApi>(jumper::deps<shop::Orders>{});
    jumper::routes(app, [](jumper::Routes<ImportApi>& r) { r.route<"POST /imports">(&ImportApi::take); });
}
bool one_item_over_the_limit_is_refused() {
    jumper::TestApplication app{jumper::Config::of({{"orders.api-key", "test"}, {"server.max-json-list-items", "3"}}), jumper::starters::async,
                                jumper::starters::web, imports};
    app.start();
    const jumper::Response fits = app.send(app.request("POST", "/imports").with_json(Import{"ann", {{"a-1", 1}, {"a-2", 1}, {"a-3", 1}}}));
    const jumper::Response over = app.send(app.request("POST", "/imports").with_json(Import{"ann", {{"a-1", 1}, {"a-2", 1}, {"a-3", 1}, {"a-4", 1}}}));
    return fits.status() == 201 && over.status() == 400;
}

int main() {
    int failed = 0;
    if (!a_long_list_is_refused_by_the_reader()) ++failed, std::puts("the reader takes a long list");
    if (!one_item_over_the_limit_is_refused()) ++failed, std::puts("the server takes a long list");
    return failed;
}
