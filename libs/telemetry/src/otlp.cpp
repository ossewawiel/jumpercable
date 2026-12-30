#include "otlp.hpp"

#include "base/src/text.hpp"

#include <bit>
#include <span>

// Protobuf: each field is its number and its wire type, and then the value. A message inside a message has its size before
// it. The size is known only when the message is written, so `message` leaves five bytes for it, which is a legal form of
// every size up to 2^35. The numbers of the fields are those of opentelemetry/proto/trace/v1/trace.proto and its neighbours.
namespace jumper::detail {
namespace {

enum wire : unsigned char { varint = 0, fixed64 = 1, sized = 2, fixed32 = 5 };

struct message_writer {
    std::string out;

    void number(std::uint64_t value) {
        for (; value >= 0x80; value >>= 7) out += static_cast<char>((value & 0x7F) | 0x80);
        out += static_cast<char>(value);
    }
    void key(unsigned field, wire type) { number(field << 3 | type); }
    void whole(unsigned field, std::uint64_t value) {
        key(field, varint);
        number(value);
    }
    void eight(unsigned field, std::uint64_t value) {
        key(field, fixed64);
        for (int at = 0; at < 8; ++at) out += static_cast<char>(value >> (8 * at) & 0xFF);
    }
    void bytes(unsigned field, std::span<const unsigned char> value) {
        key(field, sized);
        number(value.size());
        for (const unsigned char one : value) out += static_cast<char>(one);
    }
    // A collector refuses the whole batch for one text that is no UTF-8, so such a byte becomes U+FFFD.
    void text(unsigned field, std::string_view value) {
        key(field, sized);
        if (is_utf8(value)) {
            number(value.size());
            out += value;
            return;
        }
        std::string good;
        for (std::size_t at = 0; at < value.size();) {
            const std::size_t size = utf8_size(value, at);
            if (size == 0) good += "\xEF\xBF\xBD", ++at;
            else good += value.substr(at, size), at += size;
        }
        number(good.size());
        out += good;
    }
    template <class F> void message(unsigned field, const F& inside) {
        key(field, sized);
        const std::size_t at = out.size();
        out.append(5, '\0');
        inside();
        std::uint64_t size = out.size() - at - 5;
        for (std::size_t byte = 0; byte < 5; ++byte, size >>= 7) out[at + byte] = static_cast<char>((size & 0x7F) | (byte < 4 ? 0x80 : 0));
    }
    void fact(unsigned field, std::string_view name, const span_state::value& value) {
        message(field, [&] {
            text(1, name);
            message(2, [&] {
                if (const auto* const as_text = std::get_if<std::string>(&value)) text(1, *as_text);
                else if (const auto* const truth = std::get_if<bool>(&value)) whole(2, *truth ? 1 : 0);
                else if (const auto* const count = std::get_if<std::int64_t>(&value)) whole(3, static_cast<std::uint64_t>(*count));
                else eight(4, std::bit_cast<std::uint64_t>(std::get<double>(value)));
            });
        });
    }
    void span(unsigned field, const span_state& one) {
        message(field, [&] {
            bytes(1, one.trace.trace_id);
            bytes(2, one.trace.span_id);
            if (one.parent != std::array<unsigned char, 8>{}) bytes(4, one.parent);
            text(5, one.name);
            whole(6, static_cast<std::uint64_t>(one.kind));
            const auto began = std::chrono::duration_cast<std::chrono::nanoseconds>(one.began.time_since_epoch());
            eight(7, static_cast<std::uint64_t>(began.count()));
            eight(8, static_cast<std::uint64_t>((began + one.took).count()));
            for (const span_state::attribute& fact_ : one.attributes) fact(9, fact_.name, fact_.is);
            if (one.is_error) fact(9, "error.type", one.error_type);
            if (one.lost != 0) whole(10, one.lost);
            if (one.is_error) message(15, [&] { whole(3, 2); }); // STATUS_CODE_ERROR
            key(16, fixed32);
            out += static_cast<char>(one.trace.flags);
            out.append(3, '\0');
        });
    }
};

} // namespace

std::string write_spans(const telemetry_plan& plan, const telemetry_state::batch& spans) {
    message_writer to;
    to.out.reserve(512 + spans.size() * 384);
    to.message(1, [&] { // resource_spans
        to.message(1, [&] {
            for (const auto& [name, value] : plan.resource) to.fact(1, name, value);
        });
        to.message(2, [&] { // scope_spans
            to.message(1, [&] { to.text(1, "jumpercable"); });
            for (const auto& one : spans) to.span(2, *one);
            to.text(3, schema_url);
        });
        to.text(3, schema_url);
    });
    return std::move(to.out);
}

} // namespace jumper::detail
