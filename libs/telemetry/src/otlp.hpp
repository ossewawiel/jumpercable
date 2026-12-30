// Spans as the Protobuf message ExportTraceServiceRequest of OTLP 1.x. For the library's own sources only.
#pragma once

#include "recorder.hpp"

#include <string>

namespace jumper::detail {
// The schema of the names that the library gives itself (D-76).
inline constexpr std::string_view schema_url = "https://opentelemetry.io/schemas/1.46.0";
std::string write_spans(const telemetry_plan& plan, const telemetry_state::batch& spans);
} // namespace jumper::detail
