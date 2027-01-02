#include "parse.hpp"

#include "base/src/text.hpp"

#include <algorithm>
#include <utility>

namespace jumper {
namespace detail {

// One value of a `jumper::Json`. The items of a list and the members of an object stand side by side, in the order of the
// text, so an index finds its item at once.
struct json_node {
    const std::string* text = nullptr; // Of the whole document.
    token_kind kind = token_kind::null;
    std::uint32_t begin = 0, size = 0;           // Of a text or a number, in that text.
    std::uint32_t name_begin = 0, name_size = 0; // Of a member.
    const json_node* inside = nullptr;           // The first of them.
    std::uint32_t count = 0;

    std::string_view letters() const noexcept { return std::string_view(*text).substr(begin, size); }
    std::string_view name() const noexcept { return std::string_view(*text).substr(name_begin, name_size); }
};

namespace {
struct json_document {
    std::string text; // Where a text had an escape, its letters stand in the same place: they are never longer.
    std::vector<json_node> nodes;
};
} // namespace
} // namespace detail

Result<Json> Json::parse(std::string_view text, JsonLimits limits) {
    using namespace detail;
    const auto made = std::make_shared<json_document>();
    made->text = text;
    parsed_json parsed;
    if (auto fault = parse_json(made->text, limits, nullptr, parsed)) return Error(codes::json_refused, "the JSON text was refused.", {std::move(*fault)});

    const auto letters = [&](const json_token& of) -> std::uint32_t { // Reads its escapes, and gives its size.
        if (!of.escaped) return of.end - of.begin;
        const std::string words = parsed.words(of);
        std::copy(words.begin(), words.end(), made->text.begin() + static_cast<std::ptrdiff_t>(of.begin));
        return static_cast<std::uint32_t>(words.size());
    };
    std::vector<std::uint32_t> from; // The token of each node.
    const auto add = [&](std::uint32_t place, const json_token* name) {
        const json_token& token = parsed.tokens[place];
        json_node node;
        node.text = &made->text;
        node.kind = token.kind;
        node.begin = token.begin;
        node.size = letters(token);
        if (name != nullptr) node.name_begin = name->begin, node.name_size = letters(*name);
        made->nodes.push_back(node);
        from.push_back(place);
    };
    made->nodes.reserve(parsed.tokens.size()); // So no node ever moves.
    add(0, nullptr);
    // A loop and no recursion, so a deep text costs no stack: what sits inside a node comes behind every node so far.
    for (std::size_t at = 0; at < made->nodes.size(); ++at) {
        const token_kind kind = made->nodes[at].kind;
        if (kind != token_kind::list && kind != token_kind::object) continue;
        const std::size_t first = made->nodes.size();
        const std::uint32_t end = from[at] + parsed.tokens[from[at]].size;
        for (std::uint32_t place = from[at] + 1; place < end; place += parsed.tokens[place].size) {
            const json_token* const name = kind == token_kind::object ? &parsed.tokens[place++] : nullptr;
            add(place, name);
        }
        made->nodes[at].inside = made->nodes.data() + first;
        made->nodes[at].count = static_cast<std::uint32_t>(made->nodes.size() - first);
    }
    Json out;
    out.node_ = std::shared_ptr<const json_node>(made, made->nodes.data());
    return out;
}

Json::Kind Json::kind() const noexcept {
    if (!node_) return Kind::null;
    switch (node_->kind) {
    case detail::token_kind::null: break;
    case detail::token_kind::truth:
    case detail::token_kind::untruth: return Kind::boolean;
    case detail::token_kind::number: return Kind::number;
    case detail::token_kind::text: return Kind::text;
    case detail::token_kind::list: return Kind::list;
    case detail::token_kind::object: return Kind::object;
    }
    return Kind::null;
}
std::size_t Json::size() const noexcept { return node_ ? node_->count : 0; }
Json Json::operator[](std::size_t index) const noexcept {
    Json out;
    if (kind() == Kind::list && index < size()) out.node_ = {node_, node_->inside + index};
    return out;
}
Json Json::operator[](std::string_view name) const noexcept {
    Json out;
    if (kind() != Kind::object) return out;
    for (std::size_t at = size(); at-- > 0;) {
        if (node_->inside[at].name() != name) continue;
        out.node_ = {node_, node_->inside + at};
        break;
    }
    return out;
}
std::optional<bool> Json::as_bool() const noexcept {
    if (kind() != Kind::boolean) return std::nullopt;
    return node_->kind == detail::token_kind::truth;
}
std::optional<double> Json::as_number() const noexcept {
    if (kind() != Kind::number) return std::nullopt;
    return detail::read_real(node_->letters());
}
std::optional<std::string> Json::as_text() const {
    if (kind() != Kind::text) return std::nullopt;
    return std::string(node_->letters());
}

} // namespace jumper
