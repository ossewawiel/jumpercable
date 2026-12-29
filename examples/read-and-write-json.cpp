// Task: read and write JSON yourself (WEB-04, WEB-11).
//
// A handler seldom needs this: it takes a struct and returns one. Use these calls for a text from a file, a queue or
// another service, and for a body whose form no struct can give.
#include <jumper/base/base.hpp>
#include <jumper/json/json.hpp>

#include <cstdio>
#include <string>
#include <vector>

#include "shop/shop_fields.hpp"

// A struct becomes an object, with the names of its fields in camelCase.
//     {"id":7,"customer":"ann","lines":[{"sku":"a-1","quantity":2}]}
std::string written() { return jumper::to_json(shop::Order{7, "ann", {{"a-1", 2}}}); }

// Reading gives a Result: the struct, or every field that is wrong. Nothing is thrown for a wrong text.
bool every_wrong_field_is_named() {
    const jumper::Result<shop::Order> order = jumper::from_json<shop::Order>(R"({"id":"seven","customer":"","lines":[{"sku":"a-1","quantity":0}]})");
    if (order) return false;
    // Three faults, in the order of the field list:
    //     JUMPER-JSON-0002  field `id`,                rule `whole_number`
    //     JUMPER-JSON-0003  field `customer`,          rule `not_empty`
    //     JUMPER-JSON-0003  field `lines[0].quantity`, rule `at_least(1)`
    // A fault holds the field and the rule, and never the value that was sent.
    const std::vector<jumper::Fault>& faults = order.error().faults();
    return order.error().code() == jumper::codes::json_refused && faults.size() == 3 && faults[0].code == jumper::codes::wrong_kind &&
           faults[2].detail("field")->value == "lines[0].quantity" && faults[2].detail("rule")->value == "at_least(1)";
}

// A text that is no JSON is one fault, and so is a text that is nested deeper than the limit.
bool a_deep_text_is_refused() {
    const std::string deep = std::string(1001, '[') + std::string(1001, ']');
    const jumper::Result<jumper::Json> value = jumper::Json::parse(deep); // the limit is 1000
    return !value && value.error().faults().front().code == jumper::codes::nested_too_deep;
}

// A body that is a list of anything: each item gets a verdict of its own, so no struct fits. `Json` reads it.
// A member that is absent reads as null, so `as_text()` gives nothing for it, and no call here throws.
std::vector<std::string> verdicts(const std::string& body) {
    std::vector<std::string> said;
    const jumper::Result<jumper::Json> events = jumper::Json::parse(body);
    if (!events || events->kind() != jumper::Json::Kind::list) return {"the body must be a JSON array"};
    for (std::size_t at = 0; at < events->size(); ++at) {
        const jumper::Json event = (*events)[at];
        if (event.kind() != jumper::Json::Kind::object) said.push_back("event must be a JSON object");
        else if (!event["event_id"].as_text()) said.push_back("event_id is required"); // the name as it stands in the text
        else said.push_back("accepted");
    }
    return said;
}

int main() {
    int failed = 0;
    if (written().empty()) ++failed, std::puts("nothing is written");
    if (!every_wrong_field_is_named()) ++failed, std::puts("not every wrong field is named");
    if (!a_deep_text_is_refused()) ++failed, std::puts("a deep text is not refused");
    if (verdicts(R"([{"event_id":"e-1"},7,{}])").size() != 3) ++failed, std::puts("not every event has a verdict");
    return failed;
}
