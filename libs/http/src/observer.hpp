// Whoever wants to hear of every request that the server hands to the application: jumper-telemetry. For the library's own
// sources only.
#pragma once

#include "base/src/context_state.hpp"
#include "message.hpp"

namespace jumper::detail {

enum class request_end : unsigned char { answered, out_of_time, stopped, client_gone };

struct request_observer {
    virtual ~request_observer() = default;
    // The route is found, and no middleware has run. It may change the trace and the span of the context.
    virtual void begins(const request_state& request, context_state& context) = 0;
    // The work has ended. `status` counts only for `answered`.
    virtual void ended(const Context& context, request_end how, int status) noexcept = 0;
};

} // namespace jumper::detail
