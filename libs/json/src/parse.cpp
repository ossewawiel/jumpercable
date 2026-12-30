#include "parse.hpp"

#include "base/src/text.hpp"

#include <limits>
#include <stdexcept>

namespace jumper::detail {
namespace {

// Four hexadecimal digits, which `parser::text` has checked.
std::uint32_t four_digits(std::string_view text, std::size_t at) {
    std::uint32_t out = 0;
    for (std::size_t digit = 0; digit < 4; ++digit) out = out << 4 | static_cast<std::uint32_t>(hex_digit(text[at + digit]));
    return out;
}
constexpr bool is_high(std::uint32_t code) noexcept { return code >= 0xD800 && code <= 0xDBFF; }
constexpr bool is_low(std::uint32_t code) noexcept { return code >= 0xDC00 && code <= 0xDFFF; }
void append_utf8(std::string& out, std::uint32_t code) {
    const auto put = [&out](std::uint32_t byte) { out += static_cast<char>(static_cast<unsigned char>(byte)); };
    if (code < 0x80) return put(code);
    if (code < 0x800) put(0xC0 | code >> 6);
    else if (code < 0x10000) put(0xE0 | code >> 12), put(0x80 | (code >> 6 & 0x3F));
    else put(0xF0 | code >> 18), put(0x80 | (code >> 12 & 0x3F)), put(0x80 | (code >> 6 & 0x3F));
    put(0x80 | (code & 0x3F));
}

// Reads with a loop and a stack of its own, so the nesting of the text costs no stack of the thread.
class parser {
public:
    parser(std::string_view text, std::size_t nesting, std::vector<json_token>& tokens) : text_(text), nesting_(nesting), tokens_(tokens) {}

    std::optional<Fault> run() {
        std::vector<std::uint32_t> open; // The lists and the objects around the place that is read.
        for (;;) {
            // A value begins here.
            if (open.size() > nesting_) return too_deep();
            space();
            if (at_ == text_.size()) return broken();
            const char first = text_[at_];
            if (first == '[' || first == '{') {
                ++at_;
                open.push_back(add(first == '[' ? token_kind::list : token_kind::object));
                space();
                if (at_ < text_.size() && text_[at_] == (first == '[' ? ']' : '}')) ++at_, close(open);
                else {
                    if (first == '{' && !name()) return broken();
                    continue;
                }
            } else if (!scalar(first)) return broken();
            // A value has ended here.
            for (;;) {
                space();
                if (open.empty()) return at_ == text_.size() ? std::nullopt : std::optional(broken());
                if (at_ == text_.size()) return broken();
                const bool in_list = tokens_[open.back()].kind == token_kind::list;
                const char after = text_[at_];
                if (after == ',') {
                    ++at_;
                    if (!in_list) {
                        space();
                        if (!name()) return broken();
                    }
                    break;
                }
                if (after != (in_list ? ']' : '}')) return broken();
                ++at_;
                close(open);
            }
        }
    }

private:
    Fault broken() const { return {codes::malformed_json, "the text is no JSON.", {}, {}, {{"at", std::to_string(at_), {}}}}; }
    Fault too_deep() const {
        return {codes::nested_too_deep, "a value sits inside more than " + std::to_string(nesting_) + " lists and objects.", {}, {}, {{"limit", std::to_string(nesting_), {}}}};
    }
    std::uint32_t add(token_kind kind) {
        const auto place = static_cast<std::uint32_t>(tokens_.size());
        tokens_.push_back({kind, false, static_cast<std::uint32_t>(at_), static_cast<std::uint32_t>(at_), place + 1});
        return place;
    }
    void close(std::vector<std::uint32_t>& open) {
        tokens_[open.back()].next = static_cast<std::uint32_t>(tokens_.size());
        open.pop_back();
    }
    void space() noexcept {
        while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == '\n' || text_[at_] == '\r' || text_[at_] == '\t')) ++at_;
    }
    bool name() {
        if (at_ == text_.size() || text_[at_] != '"' || !words()) return false;
        space();
        if (at_ == text_.size() || text_[at_] != ':') return false;
        ++at_;
        return true;
    }
    bool scalar(char first) {
        if (first == '"') return words();
        if (first == '-' || is_digit(first)) return number();
        for (const auto& [letters, kind] : {std::pair{std::string_view("null"), token_kind::null}, {std::string_view("true"), token_kind::truth},
                                            {std::string_view("false"), token_kind::untruth}}) {
            if (text_.substr(at_, letters.size()) != letters) continue;
            const std::uint32_t made = add(kind);
            at_ += letters.size();
            tokens_[made].end = static_cast<std::uint32_t>(at_);
            return true;
        }
        return false;
    }
    bool digits() noexcept { // One or more.
        const std::size_t from = at_;
        while (at_ < text_.size() && is_digit(text_[at_])) ++at_;
        return at_ != from;
    }
    bool number() {
        const std::uint32_t made = add(token_kind::number);
        if (text_[at_] == '-') ++at_;
        const std::size_t whole = at_;
        if (!digits()) return false;
        if (text_[whole] == '0' && at_ - whole > 1) {
            at_ = whole + 1;
            return false;
        }
        if (at_ < text_.size() && text_[at_] == '.') {
            ++at_;
            if (!digits()) return false;
        }
        if (at_ < text_.size() && (text_[at_] == 'e' || text_[at_] == 'E')) {
            ++at_;
            if (at_ < text_.size() && (text_[at_] == '+' || text_[at_] == '-')) ++at_;
            if (!digits()) return false;
        }
        tokens_[made].end = static_cast<std::uint32_t>(at_);
        return true;
    }
    bool words() {
        ++at_;
        const std::uint32_t made = add(token_kind::text);
        while (at_ < text_.size()) {
            const unsigned char letter = static_cast<unsigned char>(text_[at_]);
            if (letter == '"') {
                tokens_[made].end = static_cast<std::uint32_t>(at_++);
                return true;
            }
            if (letter < 0x20) return false;
            if (letter == '\\') {
                tokens_[made].escaped = true;
                if (!escape()) return false;
            } else if (letter < 0x80) ++at_;
            else {
                const std::size_t size = utf8_size(text_, at_);
                if (size == 0) return false;
                at_ += size;
            }
        }
        return false;
    }
    std::optional<std::uint32_t> code_at(std::size_t at) const noexcept { // `\uXXXX`
        if (at + 6 > text_.size() || text_[at] != '\\' || text_[at + 1] != 'u') return std::nullopt;
        for (std::size_t digit = 2; digit < 6; ++digit)
            if (hex_digit(text_[at + digit]) < 0) return std::nullopt;
        return four_digits(text_, at + 2);
    }
    bool escape() {
        if (at_ + 1 == text_.size()) return false;
        if (text_[at_ + 1] != 'u') {
            if (std::string_view("\"\\/bfnrt").find(text_[at_ + 1]) == std::string_view::npos) return false;
            at_ += 2;
            return true;
        }
        const auto code = code_at(at_);
        if (!code || *code == 0 || is_low(*code)) return false;
        if (is_high(*code)) {
            const auto low = code_at(at_ + 6);
            if (!low || !is_low(*low)) return false;
            at_ += 6;
        }
        at_ += 6;
        return true;
    }

    std::string_view text_;
    std::size_t nesting_;
    std::vector<json_token>& tokens_;
    std::size_t at_ = 0;
};

} // namespace

std::string parsed_json::words(const json_token& of) const {
    const std::string_view raw = letters(of);
    if (!of.escaped) return std::string(raw);
    std::string out;
    out.reserve(raw.size());
    for (std::size_t at = 0; at < raw.size();) {
        if (raw[at] != '\\') {
            out += raw[at++];
            continue;
        }
        const char kind = raw[at + 1];
        at += 2;
        switch (kind) {
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
            std::uint32_t code = four_digits(raw, at);
            at += 4;
            if (is_high(code)) {
                code = 0x10000 + ((code - 0xD800) << 10) + (four_digits(raw, at + 2) - 0xDC00);
                at += 6;
            }
            append_utf8(out, code);
            break;
        }
        default: out += kind; // A quote, a backslash or a slash.
        }
    }
    return out;
}

std::optional<Fault> parse_json(std::string_view text, const JsonLimits& limits, parsed_json& out) {
    if (text.size() >= std::numeric_limits<std::uint32_t>::max()) throw std::length_error("a JSON text of 4 GB or more");
    out.text = text;
    out.tokens.clear();
    return parser(text, limits.nesting, out.tokens).run();
}

} // namespace jumper::detail
