#include "text.hpp"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

namespace jumper::detail {

std::size_t utf8_size(std::string_view text, std::size_t at) noexcept {
    const auto byte = [&](std::size_t place) -> unsigned {
        return place < text.size() ? static_cast<unsigned char>(text[place]) : 0u;
    };
    const unsigned first = byte(at);
    if (at >= text.size()) return 0;
    if (first < 0x80) return 1;
    if (first < 0xC2 || first > 0xF4) return 0;
    const auto follows = [&](std::size_t place) { return (byte(place) & 0xC0u) == 0x80u; };
    if (first < 0xE0) return follows(at + 1) ? 2 : 0;
    const unsigned second = byte(at + 1);
    const unsigned low = first == 0xE0 ? 0xA0 : first == 0xF0 ? 0x90 : 0x80;
    const unsigned high = first == 0xED ? 0x9F : first == 0xF4 ? 0x8F : 0xBF;
    if (second < low || second > high || !follows(at + 2)) return 0;
    if (first < 0xF0) return 3;
    return follows(at + 3) ? 4 : 0;
}

bool is_utf8(std::string_view text) noexcept {
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t size = utf8_size(text, at);
        if (size == 0) return false;
        at += size;
    }
    return true;
}

void append_json_text(std::string& out, std::string_view text) {
    static constexpr char digits[] = "0123456789abcdef";
    out += '"';
    std::size_t copied = 0; // Everything before this place is in `out`.
    for (std::size_t at = 0; at < text.size();) {
        const unsigned char letter = static_cast<unsigned char>(text[at]);
        if (letter >= 0x20 && letter < 0x80 && letter != '"' && letter != '\\') {
            ++at;
            continue;
        }
        const std::size_t size = letter < 0x80 ? 0 : utf8_size(text, at);
        if (size != 0) {
            at += size;
            continue;
        }
        out.append(text, copied, at - copied);
        switch (letter) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        default:
            if (letter < 0x20) {
                out += "\\u00";
                out += digits[letter >> 4];
                out += digits[letter & 15];
            } else {
                out += "\xEF\xBF\xBD";
            }
        }
        copied = ++at;
    }
    out.append(text, copied, text.size() - copied);
    out += '"';
}

void append_number(std::string& out, std::int64_t number) {
    char digits[24];
    out.append(digits, std::to_chars(digits, digits + sizeof digits, number).ptr);
}
void append_number(std::string& out, std::uint64_t number) {
    char digits[24];
    out.append(digits, std::to_chars(digits, digits + sizeof digits, number).ptr);
}
namespace {
template <class R> bool append_real(std::string& out, R number) {
    if (!std::isfinite(number)) return false;
    char digits[40];
    const char* const end = std::to_chars(digits, digits + sizeof digits, number).ptr;
    const std::string_view written(digits, static_cast<std::size_t>(end - digits));
    out += written;
    if (written.find_first_of(".e") == std::string_view::npos) out += ".0";
    return true;
}
} // namespace
bool append_number(std::string& out, double number) { return append_real(out, number); }
bool append_number(std::string& out, float number) { return append_real(out, number); }

std::string lowered(std::string_view text) {
    std::string out(text);
    for (char& letter : out) letter = lowered(letter);
    return out;
}
bool same_but_for_case(std::string_view one, std::string_view other) noexcept {
    return std::equal(one.begin(), one.end(), other.begin(), other.end(),
                      [](char left, char right) { return lowered(left) == lowered(right); });
}
int hex_digit(char letter) noexcept {
    if (is_digit(letter)) return letter - '0';
    const char small = lowered(letter);
    return small >= 'a' && small <= 'f' ? small - 'a' + 10 : -1;
}

namespace {

struct unit {
    std::string_view name;
    std::int64_t nanoseconds;
};
constexpr unit units[] = {{"ns", 1},
                          {"us", 1'000},
                          {"ms", 1'000'000},
                          {"s", 1'000'000'000},
                          {"m", 60'000'000'000},
                          {"h", 3'600'000'000'000},
                          {"d", 86'400'000'000'000}};

// `count` times `each`, or nothing when it does not fit.
std::optional<std::uint64_t> times(std::uint64_t count, std::uint64_t each) noexcept {
    if (each != 0 && count > std::numeric_limits<std::uint64_t>::max() / each) return std::nullopt;
    return count * each;
}
std::optional<std::chrono::nanoseconds> as_time(bool negative, std::uint64_t nanoseconds) noexcept {
    if (nanoseconds > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) return std::nullopt;
    const auto count = static_cast<std::int64_t>(nanoseconds);
    return std::chrono::nanoseconds{negative ? -count : count};
}

// PnDTnHnMn.nS, with at least one part.
std::optional<std::chrono::nanoseconds> read_iso_duration(std::string_view text) noexcept {
    const bool negative = text.starts_with('-');
    if (negative) text.remove_prefix(1);
    if (text.empty() || lowered(text.front()) != 'p') return std::nullopt;
    text.remove_prefix(1);
    std::uint64_t total = 0;
    bool in_time = false, any = false;
    int last = 0; // The rank of the last unit: each unit comes once, and in order.
    while (!text.empty()) {
        if (lowered(text.front()) == 't') {
            if (in_time) return std::nullopt;
            in_time = true;
            any = false; // A `T` must be followed by a part.
            text.remove_prefix(1);
            continue;
        }
        std::uint64_t count = 0;
        const char* const end = text.data() + text.size();
        const auto [stop, fault] = std::from_chars(text.data(), end, count);
        if (fault != std::errc{} || stop == end) return std::nullopt;
        text.remove_prefix(static_cast<std::size_t>(stop - text.data()));
        std::uint64_t part = 0; // Digits after the point, as nanoseconds of a second.
        bool has_part = false;
        if (text.front() == '.') {
            text.remove_prefix(1);
            std::uint64_t place = 100'000'000;
            while (!text.empty() && is_digit(text.front())) {
                if (place == 0) return std::nullopt;
                part += static_cast<std::uint64_t>(text.front() - '0') * place;
                place /= 10;
                has_part = true;
                text.remove_prefix(1);
            }
            if (!has_part || text.empty()) return std::nullopt;
        }
        const char letter = lowered(text.front());
        text.remove_prefix(1);
        const int rank = letter == 'd' ? 1 : letter == 'h' ? 2 : letter == 'm' ? 3 : letter == 's' ? 4 : 0;
        if (rank <= last || (rank == 1) == in_time || (has_part && rank != 4)) return std::nullopt;
        last = rank;
        any = true;
        const std::uint64_t each = rank == 1   ? 86'400'000'000'000u
                                   : rank == 2 ? 3'600'000'000'000u
                                   : rank == 3 ? 60'000'000'000u
                                               : 1'000'000'000u;
        const std::optional<std::uint64_t> more = times(count, each);
        if (!more || *more > std::numeric_limits<std::uint64_t>::max() / 2 || total > std::numeric_limits<std::uint64_t>::max() / 2)
            return std::nullopt;
        total += *more + part;
    }
    return any ? as_time(negative, total) : std::nullopt;
}

} // namespace

std::string duration_text(std::chrono::nanoseconds time) {
    const std::int64_t count = time.count();
    std::int64_t each = 1;
    std::string_view name = "ns";
    for (const unit& one : units) // Hours and days stay out: `90m` and `36h` read worse than what was written.
        if (one.nanoseconds <= 1'000'000'000 && count % one.nanoseconds == 0) each = one.nanoseconds, name = one.name;
    std::string out;
    append_number(out, count / each);
    out += name;
    return out;
}

std::optional<std::chrono::nanoseconds> read_duration(std::string_view text) noexcept {
    std::string_view digits = text;
    const bool negative = digits.starts_with('-');
    if (negative) digits.remove_prefix(1);
    if (digits.empty()) return std::nullopt;
    if (!is_digit(digits.front())) return read_iso_duration(text);
    std::uint64_t count = 0;
    const char* const end = digits.data() + digits.size();
    const auto [stop, fault] = std::from_chars(digits.data(), end, count);
    if (fault != std::errc{}) return std::nullopt;
    const std::string_view name(stop, static_cast<std::size_t>(end - stop));
    for (const unit& one : units) {
        if (!same_but_for_case(name.empty() ? "ms" : name, one.name)) continue;
        const std::optional<std::uint64_t> total = times(count, static_cast<std::uint64_t>(one.nanoseconds));
        return total ? as_time(negative, *total) : std::nullopt;
    }
    return std::nullopt;
}

std::optional<bool> read_bool(std::string_view text) noexcept {
    for (const std::string_view word : {"true", "on", "yes", "1"})
        if (same_but_for_case(text, word)) return true;
    for (const std::string_view word : {"false", "off", "no", "0"})
        if (same_but_for_case(text, word)) return false;
    return std::nullopt;
}

std::optional<whole> read_whole(std::string_view text) noexcept {
    whole out;
    out.negative = text.starts_with('-');
    if (out.negative) text.remove_prefix(1);
    if (text.empty() || !is_digit(text.front())) return std::nullopt;
    const char* const end = text.data() + text.size();
    const auto [stop, fault] = std::from_chars(text.data(), end, out.size);
    if (fault != std::errc{} || stop != end) return std::nullopt;
    return out;
}

std::optional<double> read_real(std::string_view text) noexcept {
    if (text.empty() || !(is_digit(text.front()) || text.front() == '-' || text.front() == '.')) return std::nullopt;
    double out = 0;
    const char* const end = text.data() + text.size();
    const auto [stop, fault] = std::from_chars(text.data(), end, out);
    if (fault != std::errc{} || stop != end || !std::isfinite(out)) return std::nullopt;
    return out;
}

std::optional<whole> read_byte_count(std::string_view text) noexcept {
    std::uint64_t each = 1;
    if (!text.empty() && lowered(text.back()) == 'b') {
        text.remove_suffix(1);
        constexpr std::string_view steps = "kmgt";
        const std::size_t step = text.empty() ? std::string_view::npos : steps.find(lowered(text.back()));
        if (step != std::string_view::npos) {
            text.remove_suffix(1);
            for (std::size_t at = 0; at <= step; ++at) each *= 1024;
        }
    }
    std::optional<whole> count = read_whole(text);
    if (!count) return std::nullopt;
    const std::optional<std::uint64_t> total = times(count->size, each);
    if (!total) return std::nullopt;
    count->size = *total;
    return count;
}

void append_time(std::string& out, std::chrono::system_clock::time_point time) {
    using namespace std::chrono;
    const auto whole = floor<milliseconds>(time);
    const auto day = floor<days>(whole);
    const year_month_day date(day);
    const hh_mm_ss of_day(whole - day);
    char text[40];
    std::snprintf(text, sizeof text, "%04d-%02u-%02uT%02d:%02d:%02d.%03dZ", static_cast<int>(date.year()), static_cast<unsigned>(date.month()),
                  static_cast<unsigned>(date.day()), static_cast<int>(of_day.hours().count()), static_cast<int>(of_day.minutes().count()),
                  static_cast<int>(of_day.seconds().count()), static_cast<int>(of_day.subseconds().count()));
    out += text;
}

namespace {
struct short_name {
    char letters[24]{};
    std::size_t size = 0;
};
thread_local constinit short_name thread_name;
} // namespace
void name_this_thread(std::string_view name) noexcept {
    thread_name.size = std::min(name.size(), sizeof thread_name.letters);
    std::copy_n(name.data(), thread_name.size, thread_name.letters);
}
std::string_view this_thread_name() noexcept {
    if (thread_name.size == 0) {
        static std::atomic<unsigned> next{1};
        char* const start = thread_name.letters;
        thread_name.size = static_cast<std::size_t>(std::to_chars(start, start + sizeof thread_name.letters, next.fetch_add(1)).ptr - start);
    }
    return {thread_name.letters, thread_name.size};
}

std::size_t letters_apart(std::string_view one, std::string_view other) {
    std::vector<std::size_t> row(other.size() + 1);
    for (std::size_t at = 0; at < row.size(); ++at) row[at] = at;
    for (std::size_t line = 1; line <= one.size(); ++line) {
        std::size_t before = row[0];
        row[0] = line;
        for (std::size_t at = 1; at < row.size(); ++at) {
            const std::size_t above = row[at];
            row[at] = std::min({row[at] + 1, row[at - 1] + 1, before + (one[line - 1] == other[at - 1] ? 0u : 1u)});
            before = above;
        }
    }
    return row.back();
}

} // namespace jumper::detail
