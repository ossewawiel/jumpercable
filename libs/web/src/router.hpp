// Which route answers a request, the middleware around it, and the answer for a failure. For the library's own sources
// only.
#pragma once

#include "container/src/rows.hpp"
#include "http/src/server.hpp"

#include <jumper/web/web.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace jumper::detail {

struct kept_route {
    route call;
    std::string_view method;
    struct part {
        std::string_view text; // Of a parameter: its name, without the braces.
        bool is_parameter = false;
    };
    std::vector<part> parts;
    std::size_t parameters = 0;
    std::size_t length = 0; // Of the path, where a parameter counts as one letter.
};

// One request on its way into a handler.
struct taking {
    const kept_route& route;
    std::shared_ptr<const request_state> arrived; // Its path is what the route matched.
    Request request;                              // What the last middleware gave: its headers, query and body.
    JsonLimits limits;
    bool refused = false;
    std::vector<problem_text::entry> errors;
};

class router final : public request_handler {
public:
    router(All<route_set> sets, All<Middleware> middlewares, const collected_objects& objects, const server_settings& settings, Logs& logs);
    void check() const; // On the start, when everything is built: no middleware was forgotten (JUMPER-WEB-0003).

    void prepare(request_state& request, context_state& context) override;
    Task<Response> answer(Request request) override;
    // The rest of the way, from the middleware with this place on.
    Task<Response> go_on(std::size_t place, std::shared_ptr<const request_state> arrived, Request request);

private:
    const kept_route* find(std::string_view method, std::string_view path) const;
    Task<Response> call(std::shared_ptr<const request_state> arrived, Request request);
    Response without_route(const request_state& request) const;
    Response failed(std::exception_ptr failure) const;
    void log_once(const Response& answer) const;

    std::vector<kept_route> routes_; // The one that wins first.
    std::vector<Middleware*> middlewares_;
    const collected_objects& objects_;
    const JsonLimits limits_;
    Logger& log_;
};

// What `jumper::Next` holds.
struct chain {
    router& of;
    std::size_t place;
    std::shared_ptr<const request_state> arrived;
    bool used = false;
};

// W3C Trace Context, level 1. Nothing: a header that is missing or not well formed. That is never an error.
std::optional<Trace> trace_of(const std::optional<std::string>& traceparent);

} // namespace jumper::detail
