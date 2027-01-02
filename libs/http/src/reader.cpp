#include "reader.hpp"

#include "base/src/text.hpp"

#include <algorithm>
#include <limits>

namespace jumper::detail {
namespace {

constexpr const char* bad_line = "The first line is no request line.";
constexpr const char* bad_target = "The target of the request is not allowed.";
constexpr const char* bad_header = "A header line is not allowed.";
constexpr const char* bad_length = "The length of the body is not clear.";
constexpr const char* bad_chunk = "A chunk of the body is not well formed.";
constexpr const char* long_header = "The header lines are too long.";
constexpr const char* long_body = "The body is too large.";

bool is_letter(char letter) noexcept { return lowered(letter) >= 'a' && lowered(letter) <= 'z'; }
bool is_unreserved(char letter) noexcept { return is_letter(letter) || is_digit(letter) || letter == '-' || letter == '.' || letter == '_' || letter == '~'; }
bool is_sub_delimiter(char letter) noexcept { return std::string_view("!$&'()*+,;=").find(letter) != std::string_view::npos; }

// Decodes each `%XX` once. False: a `%` without two digits, a control character, or bytes that are no UTF-8.
bool decode(std::string_view text, std::string& out) {
    out.reserve(text.size());
    for (std::size_t at = 0; at < text.size(); ++at) {
        char letter = text[at];
        if (letter == '%') {
            if (at + 2 >= text.size()) return false;
            const int high = hex_digit(text[at + 1]), low = hex_digit(text[at + 2]);
            if (high < 0 || low < 0) return false;
            letter = static_cast<char>(static_cast<unsigned char>(high * 16 + low));
            at += 2;
        }
        if (static_cast<unsigned char>(letter) < 0x20 || letter == 0x7F) return false;
        out += letter;
    }
    return is_utf8(out);
}
bool is_port(std::string_view text) noexcept {
    std::uint32_t port = 0;
    for (const char letter : text) {
        if (!is_digit(letter)) return false;
        port = std::min<std::uint32_t>(port * 10 + static_cast<std::uint32_t>(letter - '0'), 65536);
    }
    return port <= 65535;
}
bool is_host(std::string_view text) noexcept {
    std::size_t end = 0;
    if (!text.empty() && text.front() == '[') { // `[2001:db8::1]`
        end = text.find(']');
        if (end == std::string_view::npos || end < 3) return false;
        for (const char letter : text.substr(1, end - 1))
            if (hex_digit(letter) < 0 && letter != ':' && letter != '.') return false;
        ++end;
    } else {
        for (; end < text.size() && text[end] != ':'; ++end) {
            if (text[end] == '%') {
                if (end + 2 >= text.size() || hex_digit(text[end + 1]) < 0 || hex_digit(text[end + 2]) < 0) return false;
            } else if (!is_unreserved(text[end]) && !is_sub_delimiter(text[end])) return false;
        }
        if (end == 0) return false;
    }
    return end == text.size() || (text[end] == ':' && is_port(text.substr(end + 1)));
}

} // namespace

request_state::piece request_reader::piece_of(std::string_view of) const noexcept {
    return {static_cast<std::uint32_t>(of.data() - made_->head.data()), static_cast<std::uint32_t>(of.size())};
}

std::size_t request_reader::feed(std::string_view given) {
    if (!made_) made_ = std::make_shared<request_state>();
    std::size_t used = 0;
    while (used < given.size() && !done()) {
        const std::string_view rest = given.substr(used);
        switch (part_) {
        case part::lines: used += feed_line(rest, made_->head); break;
        case part::trailers: used += feed_line(rest, small_); break;
        case part::length:
        case part::chunk: used += feed_data(rest); break;
        case part::chunk_size: used += feed_size(rest); break;
        case part::chunk_end: used += feed_chunk_end(rest); break;
        case part::complete: break;
        }
    }
    return used;
}

// ---- S1 and S2: lines that end with CR LF, and L1.

// Takes up to the end of one line. The rule that a request breaks first, counted in bytes, is the one that refuses it:
// so nothing here looks at a byte behind the first one that is over the limit.
std::size_t request_reader::feed_line(std::string_view given, std::string& into) {
    const std::size_t counted = counted_before_ + into.size();
    const std::size_t room = counted > limits_.header ? 1 : limits_.header + 1 - counted;
    std::string_view piece = given.substr(0, room);
    const std::size_t end = piece.find('\n');
    if (end != std::string_view::npos) piece = piece.substr(0, end + 1);
    const bool is_first = line_begin_ == 0 && part_ == part::lines;

    std::size_t at = 0;
    bool after_cr = into.size() > line_begin_ && into.back() == '\r';
    for (; at < piece.size(); ++at) {
        const char letter = piece[at];
        if (letter == '\0' || (letter == '\n') != after_cr) break; // A NUL, a lone CR or a lone LF.
        after_cr = letter == '\r';
    }
    const bool broken = at < piece.size();
    into.append(piece.substr(0, at));
    const std::string_view line = std::string_view(into).substr(line_begin_);
    // The empty line that ends the header lines is none of them.
    const std::size_t size = counted_before_ + line_begin_ + (line == "\r" || line == "\r\n" ? 0 : line.size());
    if (size > limits_.header) {
        if (is_first) refuse(414, "The first line is too long.");
        else refuse(400, long_header);
        begun_ = true;
        return at;
    }
    if (broken) {
        refuse(400, is_first ? bad_line : bad_header);
        begun_ = true;
        return at;
    }
    if (is_first && !line.empty() && line.front() != '\r') begun_ = true;
    if (line.ends_with('\n')) line_ended(into);
    return at;
}

void request_reader::line_ended(std::string& in) {
    const std::string_view line = std::string_view(in).substr(line_begin_, in.size() - line_begin_ - 2);
    const bool is_first = line_begin_ == 0 && part_ == part::lines;
    if (is_first && line.empty()) {
        if (skipped_) refuse(400, bad_line), begun_ = true;
        skipped_ = true;
        in.clear();
        return;
    }
    if (is_first) first_line(line);
    else if (!line.empty()) header_line(line, part_ == part::lines);
    else if (part_ == part::lines) head_ended();
    else part_ = part::complete;
    line_begin_ = in.size();
}

void request_reader::first_line(std::string_view line) {
    const std::size_t one = line.find(' '), two = one == std::string_view::npos ? one : line.find(' ', one + 1);
    if (two == std::string_view::npos) return refuse(400, bad_line);
    const std::string_view method = line.substr(0, one), wanted = line.substr(one + 1, two - one - 1), version = line.substr(two + 1);
    if (!is_token(method) || version.size() != 8 || !version.starts_with("HTTP/") || !is_digit(version[5]) || version[6] != '.' || !is_digit(version[7])) return refuse(400, bad_line);
    made_->method = piece_of(method);
    target(wanted);
    if (refused()) return;
    if (version != "HTTP/1.1" && version != "HTTP/1.0") return refuse(505, "");
    old_version_ = version == "HTTP/1.0";
}

// S5 and S6.
void request_reader::target(std::string_view text) {
    if (!text.starts_with('/')) return refuse(400, bad_target);
    const std::size_t mark = text.find('?');
    const std::string_view path = text.substr(0, mark), query = mark == std::string_view::npos ? std::string_view{} : text.substr(mark + 1);
    const auto fits = [](std::string_view of, bool in_path) {
        return std::all_of(of.begin(), of.end(), [in_path](char letter) {
            if (letter == ';') return !in_path;
            return is_unreserved(letter) || is_sub_delimiter(letter) || letter == '%' || letter == ':' || letter == '@' || letter == '/' || (letter == '?' && !in_path);
        });
    };
    std::string ignored;
    if (!fits(path, true) || !fits(query, false) || !decode(path, made_->path) || !decode(query, ignored)) return refuse(400, bad_target);
    for (std::size_t at = path.find('%'); at != std::string_view::npos; at = path.find('%', at + 1)) {
        const char high = path[at + 1], low = lowered(path[at + 2]);
        if ((high == '2' && low == 'f') || (high == '5' && low == 'c')) return refuse(400, bad_target); // A slash and a backslash.
    }
    made_->raw_path = piece_of(path);
    made_->raw_query = mark == std::string_view::npos ? request_state::piece{} : piece_of(query);
    target_is_good_ = true;
    for (std::size_t from = 1; made_->path.size() > 1 && from <= made_->path.size();) {
        const std::size_t end = std::min(made_->path.find('/', from), made_->path.size());
        const std::string_view segment = std::string_view(made_->path).substr(from, end - from);
        if (segment.empty() || segment == "." || segment == "..") made_->path_can_match = false;
        from = end + 1;
    }
}

void request_reader::header_line(std::string_view line, bool keeps) {
    const std::size_t colon = line.find(':');
    if (colon == std::string_view::npos || !is_token(line.substr(0, colon))) return refuse(400, bad_header); // Also a space before the colon, and a folded line.
    const std::string_view name = line.substr(0, colon), value = trimmed(line.substr(colon + 1));
    for (const char letter : value)
        if ((static_cast<unsigned char>(letter) < 0x20 && letter != '\t') || letter == 0x7F) return refuse(400, bad_header);
    if (!keeps) return; // After the last chunk.
    made_->lines.push_back({piece_of(name), piece_of(value)});
    const auto count = [](std::uint8_t& lines) { lines = static_cast<std::uint8_t>(std::min(lines + 1, 2)); };
    if (same_but_for_case(name, "host")) {
        count(hosts_);
        host_is_good_ = is_host(value);
    } else if (same_but_for_case(name, "content-length")) {
        count(lengths_);
        wrong_length_ = value.empty();
        left_ = 0;
        for (const char letter : value) {
            if (!is_digit(letter)) wrong_length_ = true;
            const std::uint64_t digit = static_cast<std::uint64_t>(letter - '0'), most = std::numeric_limits<std::uint64_t>::max();
            if (left_ > (most - digit % 10) / 10) too_long_ = true;
            left_ = left_ * 10 + digit;
        }
    } else if (same_but_for_case(name, "transfer-encoding")) {
        count(codings_);
        each_entry(value, [this](std::string_view coding) {
            chunked_twice_ = chunked_twice_ || last_is_chunked_;
            last_is_chunked_ = same_but_for_case(coding, "chunked");
            if (!last_is_chunked_) other_coding_ = true;
        });
    } else if (same_but_for_case(name, "connection")) {
        each_entry(value, [this](std::string_view option) {
            if (same_but_for_case(option, "close")) asked_to_close_ = true;
            if (same_but_for_case(option, "keep-alive")) asked_to_keep_ = true;
        });
    } else if (same_but_for_case(name, "expect")) {
        if (same_but_for_case(value, "100-continue")) wants_continue_ = true;
        else wrong_expect_ = true;
    }
}

// S2, S3 and S7, for the header lines together.
void request_reader::head_ended() {
    if (hosts_ > 1 || (hosts_ == 1 && !host_is_good_) || (hosts_ == 0 && !old_version_)) return refuse(400, "The host header is missing or not allowed.");
    if (codings_ != 0 && (lengths_ != 0 || codings_ > 1 || old_version_ || !last_is_chunked_ || chunked_twice_)) return refuse(400, bad_length);
    if (codings_ != 0 && other_coding_) return refuse(501, "");
    if (lengths_ > 1 || wrong_length_) return refuse(400, bad_length);
    if (too_long_ || left_ > limits_.body) return refuse(413, long_body);
    if (!old_version_ && wrong_expect_) return refuse(417, "");
    if (share_ != nullptr && !share_->would_fit(left_)) return refuse_full(); // Without a length `left_` is 0, which always fits.
    keep_ = !asked_to_close_ && (!old_version_ || asked_to_keep_);
    continue_ = wants_continue_ && !old_version_;
    counted_before_ = line_begin_;
    if (codings_ != 0) part_ = part::chunk_size;
    else part_ = left_ != 0 ? part::length : part::complete;
    made_->body.reserve(static_cast<std::size_t>(std::min<std::uint64_t>(left_, 65536))); // No more before it arrives.
}

// ---- S4, L2 and L8: the body.

std::size_t request_reader::feed_data(std::string_view given) {
    const auto taken = static_cast<std::size_t>(std::min<std::uint64_t>(left_, given.size()));
    if (share_ != nullptr && !share_->take(taken)) {
        refuse_full();
        return 0;
    }
    made_->body.append(given.substr(0, taken));
    left_ -= taken;
    if (left_ == 0) part_ = part_ == part::length ? part::complete : part::chunk_end;
    return taken;
}
std::size_t request_reader::feed_size(std::string_view given) {
    const char letter = given.front();
    const bool after_cr = small_.ends_with('\r');
    const bool fits = after_cr ? letter == '\n' : letter == '\r' ? !small_.empty() : hex_digit(letter) >= 0 && small_.size() < 16;
    if (!fits) {
        refuse(400, bad_chunk);
        return 0;
    }
    small_ += letter;
    if (!after_cr) return 1;
    left_ = 0;
    for (const char digit : std::string_view(small_).substr(0, small_.size() - 2)) left_ = left_ << 4 | static_cast<std::uint64_t>(hex_digit(digit));
    small_.clear();
    line_begin_ = 0;
    if (left_ == 0) part_ = part::trailers;
    else if (left_ > limits_.body - made_->body.size()) refuse(413, long_body);
    else part_ = part::chunk;
    return 1;
}
std::size_t request_reader::feed_chunk_end(std::string_view given) {
    if (given.front() != (small_.empty() ? '\r' : '\n')) {
        refuse(400, bad_chunk);
        return 0;
    }
    small_ += given.front();
    if (small_.size() == 2) small_.clear(), part_ = part::chunk_size;
    return 1;
}

} // namespace jumper::detail
