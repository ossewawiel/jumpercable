// Text that several modules read or write the same way. For the library's own sources only.
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace jumper::detail {

// How many bytes the character at `at` takes, or 0 when the bytes there are no UTF-8 (RFC 3629).
std::size_t utf8_size(std::string_view text, std::size_t at) noexcept;
bool is_utf8(std::string_view text) noexcept;

// The text as a JSON string with its quotes. A byte that is no UTF-8 becomes U+FFFD, so the output is always JSON.
void append_json_text(std::string& out, std::string_view text);
void append_number(std::string& out, std::int64_t number);
void append_number(std::string& out, std::uint64_t number);
// The shortest form that reads back as the same value, always with a fraction or an exponent.
// Nothing for not-a-number and infinity.
bool append_number(std::string& out, double number);
bool append_number(std::string& out, float number);

constexpr char lowered(char letter) noexcept {
    return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
}
std::string lowered(std::string_view text);
bool same_but_for_case(std::string_view one, std::string_view other) noexcept;
constexpr bool is_digit(char letter) noexcept { return letter >= '0' && letter <= '9'; }
int hex_digit(char letter) noexcept; // -1 for no digit.

// `2s`, `250ms`, `1500us`: the largest unit that shows the whole time.
std::string duration_text(std::chrono::nanoseconds time);
// `200ms`, `5s`, `2m`, `1h`, `1d`, `PT1M30S`, and a bare number is milliseconds.
std::optional<std::chrono::nanoseconds> read_duration(std::string_view text) noexcept;
std::optional<bool> read_bool(std::string_view text) noexcept; // true, on, yes, 1, false, off, no, 0
// Digits, with `-` before them for a negative one, and nothing else.
struct whole {
    bool negative = false;
    std::uint64_t size = 0;
};
std::optional<whole> read_whole(std::string_view text) noexcept;
std::optional<double> read_real(std::string_view text) noexcept;
std::optional<whole> read_byte_count(std::string_view text) noexcept; // `512KB`, `10MB`, in steps of 1024

// `2026-12-29T10:15:30.250Z`, always with three digits of a second.
void append_time(std::string& out, std::chrono::system_clock::time_point time);

// The name of this thread in the log: `loop-0`. A thread without a name gives a number.
void name_this_thread(std::string_view name) noexcept;
std::string_view this_thread_name() noexcept;

// How many letters must change to turn one text into the other.
std::size_t letters_apart(std::string_view one, std::string_view other);

} // namespace jumper::detail
