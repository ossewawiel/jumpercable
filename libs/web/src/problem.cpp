#include "http/src/message.hpp"

#include <jumper/web/web.hpp>

#include <utility>

namespace jumper {

struct Problem::State {
    detail::problem_text text;
};

Problem::Problem(int status, std::string detail) {
    if (status < 400 || status > 599) detail::cannot_be_sent("status");
    auto made = std::make_shared<State>();
    made->text.status = status;
    made->text.title = detail::reason_of(status);
    made->text.detail = std::move(detail);
    state_ = std::move(made);
}
const char* Problem::what() const noexcept { return state_->text.title.c_str(); }
Response Problem::response() const { return detail::problem_answer(state_->text, std::make_exception_ptr(*this)); }

namespace detail {

Response answer_failure(std::exception_ptr failure) {
    const auto with = [&failure](int status, bool is_unexpected = false) {
        Response made = problem_answer({.status = status, .title = std::string(reason_of(status)), .detail = {}, .type = {}, .errors = {}}, failure);
        if (!is_unexpected) return made;
        auto marked = std::make_shared<response_state>(*made.state());
        marked->is_unexpected = true;
        return Response(std::move(marked));
    };
    try {
        std::rethrow_exception(failure);
    } catch (const Cancelled&) { throw; } catch (const Problem& problem) {
        return problem.response();
    } catch (const Error& error) {
        if (error.code() == codes::deadline_exceeded) return with(504);
        if (error.code() == codes::pool_full) return with(503);
        return with(500, true);
    } catch (...) { return with(500, true); }
}

} // namespace detail
} // namespace jumper
