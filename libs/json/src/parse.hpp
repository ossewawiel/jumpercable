// The reader of JSON text, by rules 1 and 2 of <jumper/json/json.hpp>. For the library's own sources only.
#pragma once

#include <jumper/json/json.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace jumper::detail {

enum class token_kind : unsigned char { null, truth, untruth, number, text, list, object };
// One value, or the name of a member. The tokens stand in the order of the text: a list is followed by its items, and an
// object by a name and a value for each member. So no value needs memory of its own, however deep it sits.
struct json_token {
    token_kind kind = token_kind::null;
    bool escaped = false;    // A text with a `\` in it.
    std::uint32_t begin = 0; // Of a text or a number, in the text that was read: without the quotes.
    std::uint32_t end = 0;
    std::uint32_t next = 0; // The token after this value and everything inside it.
};

struct parsed_json {
    std::string_view text;
    std::vector<json_token> tokens; // The first one is the outermost value.
    std::string_view letters(const json_token& of) const { return text.substr(of.begin, of.end - of.begin); }
    std::string words(const json_token& of) const; // A text, with its escapes read.
};
// The one fault that ends the reading, or nothing.
std::optional<Fault> parse_json(std::string_view text, const JsonLimits& limits, parsed_json& out);

} // namespace jumper::detail
