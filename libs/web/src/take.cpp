// The values of a handler, read from what a stranger sent. A fault is kept, and never thrown.
#include "router.hpp"

#include "base/src/fields.hpp"

namespace jumper::detail {

std::string take_text(taking& in, std::size_t place) {
    std::string_view path = std::string_view(in.arrived->path).substr(1);
    for (const kept_route::part& part : in.route.parts) {
        const std::size_t end = path.find('/');
        if (part.is_parameter && place-- == 0) return std::string(path.substr(0, end));
        path.remove_prefix(end == std::string_view::npos ? path.size() : end + 1);
    }
    return {}; // Never: the compiler counted the parameters.
}

void take_body(taking& in, const shape& fields, list_mark mark, void* object) {
    const std::unique_ptr<Error> wrong = read_json(in.request.body(), in.limits, fields, mark, object);
    if (!wrong) return;
    in.refused = true;
    for (const Fault& fault : wrong->faults()) {
        const Fault::Detail* const field = fault.detail("field");
        const Fault::Detail* const rule = fault.detail("rule");
        if (field != nullptr && rule != nullptr) in.errors.push_back({field->value, rule->value});
    }
}

Request request_of(const taking& in) { return in.request; }
bool refused(const taking& in) noexcept { return in.refused; }
Response refusal(const taking& in) {
    return problem_answer({.status = 400, .title = std::string(reason_of(400)), .detail = "The request holds a value that is not allowed.", .type = {}, .errors = in.errors});
}
Response answer_json(const shape& fields, list_mark mark, const void* object) {
    auto made = std::make_shared<response_state>();
    made->body = write_json(fields, mark, object);
    made->headers.emplace_back("content-type", "application/json");
    return Response(std::move(made));
}
Response answer_missing() { return problem_answer(404, "There is nothing with this name."); }

} // namespace jumper::detail
