#include "message.hpp"

#include "base/src/text.hpp"

#include <algorithm>

namespace jumper {
namespace detail {

bool is_token(std::string_view text) noexcept {
    return !text.empty() && std::all_of(text.begin(), text.end(), [](char letter) {
        return is_digit(letter) || (lowered(letter) >= 'a' && lowered(letter) <= 'z') || std::string_view("!#$%&'*+-.^_`|~").find(letter) != std::string_view::npos;
    });
}

std::optional<std::string> request_state::header(std::string_view name) const {
    std::optional<std::string> out;
    for (const line& one : lines) {
        if (!same_but_for_case(text(one.name), name)) continue;
        if (out) *out += ", ";
        else out.emplace();
        *out += text(one.value);
    }
    return out;
}

std::string_view reason_of(int status) noexcept {
    switch (status) {
    case 200: return "OK";
    case 201: return "Created";
    case 202: return "Accepted";
    case 204: return "No Content";
    case 205: return "Reset Content";
    case 206: return "Partial Content";
    case 301: return "Moved Permanently";
    case 302: return "Found";
    case 303: return "See Other";
    case 304: return "Not Modified";
    case 307: return "Temporary Redirect";
    case 308: return "Permanent Redirect";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 402: return "Payment Required";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 406: return "Not Acceptable";
    case 408: return "Request Timeout";
    case 409: return "Conflict";
    case 410: return "Gone";
    case 411: return "Length Required";
    case 412: return "Precondition Failed";
    case 413: return "Content Too Large";
    case 414: return "URI Too Long";
    case 415: return "Unsupported Media Type";
    case 416: return "Range Not Satisfiable";
    case 417: return "Expectation Failed";
    case 422: return "Unprocessable Content";
    case 423: return "Locked";
    case 428: return "Precondition Required";
    case 429: return "Too Many Requests";
    case 431: return "Request Header Fields Too Large";
    case 500: return "Internal Server Error";
    case 501: return "Not Implemented";
    case 502: return "Bad Gateway";
    case 503: return "Service Unavailable";
    case 504: return "Gateway Timeout";
    case 505: return "HTTP Version Not Supported";
    default: return {};
    }
}

std::string write_problem(const problem_text& problem, std::string_view instance) {
    std::string out;
    const auto add = [&out](std::string_view name, std::string_view value) {
        if (value.empty()) return;
        out += out.empty() ? "{\"" : ",\"";
        out += name;
        out += "\":";
        append_json_text(out, value);
    };
    add("type", problem.type);
    add("title", problem.title);
    out += out.empty() ? "{\"status\":" : ",\"status\":";
    append_number(out, std::int64_t{problem.status});
    add("detail", problem.detail);
    add("instance", instance);
    if (!problem.errors.empty()) {
        char before = '[';
        out += ",\"errors\":";
        for (const problem_text::entry& one : problem.errors) {
            out += before;
            before = ',';
            out += "{\"field\":";
            append_json_text(out, one.field);
            out += ",\"rule\":";
            append_json_text(out, one.rule);
            out += '}';
        }
        out += ']';
    }
    return out + "}";
}

Response problem_answer(problem_text problem, std::exception_ptr failure) {
    auto made = std::make_shared<response_state>();
    made->status = problem.status;
    made->problem = std::move(problem);
    made->headers.emplace_back("content-type", "application/problem+json");
    made->failure = std::move(failure);
    return Response(std::move(made));
}
Response problem_answer(int status, std::string detail) {
    return problem_answer({.status = status, .title = std::string(reason_of(status)), .detail = std::move(detail), .type = {}, .errors = {}});
}

void cannot_be_sent(const char* what, std::string_view name) {
    std::string reason = "this " + std::string(what) + " cannot be sent";
    std::vector<Fault::Detail> details = {{"what", what, {}}};
    if (!name.empty()) details.push_back({"name", std::string(name), {}});
    throw Error(codes::cannot_be_sent, reason, {{codes::cannot_be_sent, reason, {}, {}, std::move(details)}});
}
namespace {
void set_header(response_state& in, std::string_view name, std::string_view value) {
    if (!is_token(name)) cannot_be_sent("header", {}); // The name itself may be the attack, so nobody logs it.
    for (const std::string_view ours : {"content-length", "transfer-encoding", "connection", "host"})
        if (same_but_for_case(name, ours)) cannot_be_sent("header", name);
    for (const char letter : value)
        if ((static_cast<unsigned char>(letter) < 0x20 && letter != '\t') || letter == 0x7F) cannot_be_sent("header", name);
    std::erase_if(in.headers, [name](const auto& one) { return same_but_for_case(one.first, name); });
    in.headers.emplace_back(lowered(name), value);
}
} // namespace

} // namespace detail

std::string Request::method() const { return std::string(state_->text(state_->method)); }
std::string Request::path() const { return state_->path; }
std::optional<std::string> Request::header(std::string_view name) const { return state_->header(name); }
const std::string& Request::body() const& noexcept { return state_->body; }
std::string Request::body() && { return state_->body; }

Response::Response(int status) {
    if (status < 200 || status > 599) detail::cannot_be_sent("status", {});
    auto made = std::make_shared<detail::response_state>();
    made->status = status;
    state_ = std::move(made);
}
int Response::status() const noexcept { return state_->status; }
std::exception_ptr Response::failure() const noexcept { return state_->failure; }
Response Response::with_header(std::string_view name, std::string_view value) const {
    auto made = std::make_shared<detail::response_state>(*state_);
    detail::set_header(*made, name, value);
    return Response(std::move(made));
}
Response Response::with_body(std::string body, std::string_view content_type) const {
    auto made = std::make_shared<detail::response_state>(*state_);
    detail::set_header(*made, "content-type", content_type);
    made->body = std::move(body);
    made->problem.reset();
    return Response(std::move(made));
}

} // namespace jumper
