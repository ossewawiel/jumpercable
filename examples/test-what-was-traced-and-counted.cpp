// Task: test what a request left behind: its span, its duration and a counter of the program's own (OPS-02, OPS-03, CTX-05). A test.
//
// A jumper::TestApplication sends nothing to a collector. It keeps the spans and the sums, and the test reads them.
// The last test here is the failure: a collector that is not there. No request waits for it, and what is lost is counted.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/telemetry/telemetry.hpp>
#include <jumper/test/test.hpp>
#include <jumper/web/web.hpp>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

class Events {
public:
    explicit Events(jumper::Telemetry& telemetry) : verdicts_(telemetry.counter("shop.events.verdict", "{event}")) {}
    jumper::Response take(std::string id) {
        const bool stored = id != "twice";
        verdicts_.add(1, {{"verdict", stored ? "STORED" : "REJECTED"}});
        return jumper::Response{stored ? 202 : 409};
    }

private:
    jumper::Counter& verdicts_;
};
void events(jumper::Registry& app) {
    app.add<Events>(jumper::deps<jumper::Telemetry>{});
    jumper::routes(app, [](jumper::Routes<Events>& r) { r.route<"PUT /events/{id}">(&Events::take); });
}

// OPS-02: a request has a span with OpenTelemetry's names, and a point in the duration of the server. No line of `events` asks for it.
bool a_request_has_a_span_and_a_duration() {
    jumper::TestApplication app{jumper::Config::of({}), jumper::starters::async, jumper::starters::web, jumper::starters::telemetry, events};
    app.start();
    if (app.send(jumper::Request{"PUT", "/events/e-1"}).status() != 202) return false;
    if (app.send(jumper::Request{"PUT", "/events/twice"}).status() != 409) return false;

    const std::vector<jumper::RecordedSpan> spans = app.spans();
    const auto first = std::ranges::find(spans, "PUT /events/{id}", &jumper::RecordedSpan::name);
    const jumper::RecordedMetric duration = app.metric("http.server.request.duration");
    return spans.size() == 2 && first != spans.end() && first->kind == jumper::RecordedSpan::Kind::server && !first->failed &&
           first->attribute("http.route") == "/events/{id}" && first->attribute("url.path") == "/events/e-1" &&
           first->attribute("http.response.status_code") == "202" && duration.unit == "s" && duration.count() == 2 &&
           duration.count({{"http.route", "/events/{id}"}, {"http.response.status_code", "409"}}) == 1 &&
           app.metric("shop.events.verdict").count({{"verdict", "STORED"}}) == 1;
}

// CTX-05: a caller's trace goes on. The test's own client sends no trace, so the test writes the header.
bool the_trace_of_the_caller_goes_on() {
    jumper::TestApplication app{jumper::Config::of({}), jumper::starters::async, jumper::starters::web, jumper::starters::telemetry, events};
    app.start();
    const jumper::Request traced =
        jumper::Request{"PUT", "/events/e-2"}.with_header("traceparent", "00-4bf92f3577b34da6a3ce929d0e0e4736-00f067aa0ba902b7-01");
    if (app.send(traced).status() != 202) return false;
    if (app.send(jumper::Request{"PUT", "/events/e-3"}.with_header("traceparent", "not a trace")).status() != 202) return false; // never a fault

    const std::vector<jumper::RecordedSpan> spans = app.spans();
    return spans.size() == 2 && spans[0].trace_id == "4bf92f3577b34da6a3ce929d0e0e4736" && spans[0].parent_span_id == "00f067aa0ba902b7" &&
           spans[1].trace_id != spans[0].trace_id && spans[1].parent_span_id.empty();
}

// OPS-03, the failure: nothing listens where the spans should go, and the queue holds four. Every request is answered,
// and the spans that found the queue full are counted at once.
bool a_dead_collector_costs_spans_and_no_request() {
    jumper::TestClock clock; // it stands still, so no batch leaves by time
    jumper::TestApplication app{jumper::Config::of({{"otel.traces.exporter", "otlp"},
                                                    {"otel.exporter.otlp.endpoint", "http://127.0.0.1:9"},
                                                    {"otel.bsp.max.queue.size", "4"},
                                                    {"otel.bsp.max.export.batch.size", "4"}}),
                                jumper::starters::async, jumper::starters::web, jumper::starters::telemetry, events};
    app.replace<jumper::Clock>(clock);
    app.start();
    for (int number = 0; number < 20; ++number)
        if (app.send(jumper::Request{"PUT", "/events/e-" + std::to_string(number)}).status() != 202) return false;
    return app.spans().size() == 20 && app.component<jumper::Telemetry>().dropped_spans() >= 12; // at most two batches of four found room
}

int main() {
    int failed = 0;
    if (!a_request_has_a_span_and_a_duration()) ++failed, std::puts("a request has no span and no duration");
    if (!the_trace_of_the_caller_goes_on()) ++failed, std::puts("the trace of the caller does not go on");
    if (!a_dead_collector_costs_spans_and_no_request()) ++failed, std::puts("a dead collector costs a request");
    return failed;
}
