#include "router.hpp"

#include "base/src/text.hpp"

#include <span>

namespace jumper::detail {
namespace {

// Two small digits for each byte. False for anything else, and when every byte is zero.
bool read_id(std::string_view text, std::span<unsigned char> out) {
    bool any = false;
    for (std::size_t at = 0; at < out.size(); ++at) {
        const char high = text[at * 2], low = text[at * 2 + 1];
        if (hex_digit(high) < 0 || hex_digit(low) < 0 || lowered(high) != high || lowered(low) != low) return false;
        out[at] = static_cast<unsigned char>(hex_digit(high) * 16 + hex_digit(low));
        any = any || out[at] != 0;
    }
    return any;
}

} // namespace

std::optional<Trace> trace_of(const std::optional<std::string>& traceparent) {
    // `00-4bf92f3577b34da6a3ce929d0e0e4736-00f067aa0ba902b7-01`. A later version may add parts at the end.
    if (traceparent && traceparent->size() >= 55) {
        const std::string_view text = *traceparent;
        Trace read;
        unsigned char version = 0, flags = 0;
        const bool is_first_version = text.starts_with("00-");
        const bool has_version = is_first_version || (read_id(text.substr(0, 2), {&version, 1}) && version != 0xFF);
        const bool has_flags = text.substr(53, 2) == "00" || read_id(text.substr(53, 2), {&flags, 1});
        const bool has_end = text.size() == 55 || (!is_first_version && text[55] == '-');
        if (has_version && has_flags && has_end && text[2] == '-' && text[35] == '-' && text[52] == '-' && read_id(text.substr(3, 32), read.trace_id) &&
            read_id(text.substr(36, 16), read.span_id)) {
            read.flags = flags;
            return read;
        }
    }
    return std::nullopt;
}

} // namespace jumper::detail
