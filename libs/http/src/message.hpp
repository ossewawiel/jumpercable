// What a request and a response are made from. For the library's own sources only.
#pragma once

#include <jumper/http/http.hpp>

#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace jumper::detail {

struct request_state {
    struct piece { // Of `head`. A place and no view, because `head` grows while it is read.
        std::uint32_t begin = 0, size = 0;
    };
    struct line {
        piece name, value;
    };
    std::string head;        // The first line and the header lines, as they came.
    std::vector<line> lines; // In the order in which they came.
    piece method, raw_path, raw_query;
    std::string path;           // Decoded.
    bool path_can_match = true; // False: a part of the path is `.`, `..` or empty.
    std::string body;
    const void* route = nullptr; // For the router alone.
    bool has_callers_trace = false; // The trace of its context came with it.

    std::string_view text(piece of) const noexcept { return std::string_view(head).substr(of.begin, of.size); }
    std::optional<std::string> header(std::string_view name) const;
};

// A problem that is not written yet: the server knows the path of the request, and the handler does not.
struct problem_text {
    struct entry {
        std::string field, rule;
    };
    int status = 500;
    std::string title, detail, type;
    std::vector<entry> errors;
};
std::string write_problem(const problem_text& problem, std::string_view instance);

struct response_state {
    int status = 200;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
    std::optional<problem_text> problem; // In place of `body`.
    std::exception_ptr failure;
    bool is_unexpected = false; // The failure is a fault of the program, and the router logs it.
};
[[noreturn]] void cannot_be_sent(const char* what, std::string_view name = {}); // Throws JUMPER-HTTP-0004.
Response problem_answer(problem_text problem, std::exception_ptr failure = nullptr);
Response problem_answer(int status, std::string detail = {}); // With the phrase of the status as its title.

std::string_view reason_of(int status) noexcept; // `Not Found`. Empty for a status that has none.
bool is_token(std::string_view text) noexcept;   // RFC 9110, 5.6.2.
constexpr std::string_view trimmed(std::string_view text) noexcept {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
    return text;
}
// Calls `each` with every entry of a list such as `a, b`, trimmed, also with an empty one.
template <class F> void each_entry(std::string_view list, const F& each) {
    for (;;) {
        const std::size_t comma = list.find(',');
        each(trimmed(list.substr(0, comma)));
        if (comma == std::string_view::npos) return;
        list.remove_prefix(comma + 1);
    }
}

} // namespace jumper::detail
