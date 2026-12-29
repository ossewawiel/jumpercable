// Sketches for jumper-telemetry (AG-01). Each one is a use that the header must carry. They are short on purpose: the
// files one level up are the examples to start from. Sketches 1 and 2 are the two counters of timewarp, the first judge.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/telemetry/telemetry.hpp>
#include <jumper/web/web.hpp>

#include <chrono>
#include <cstddef>
#include <string>
#include <string_view>

// 1. A counter without attributes, made once in the constructor.
namespace telemetry_sketch1 {
class Ingest {
public:
    explicit Ingest(jumper::Telemetry& telemetry) : received_(telemetry.counter("timewarp.events.received")) {}
    void take() { received_.add(); }

private:
    jumper::Counter& received_;
};
} // namespace telemetry_sketch1

// 2. A counter with one attribute that has three values.
namespace telemetry_sketch2 {
enum class Verdict { stored, byte_identical, rejected };
class Ingest {
public:
    explicit Ingest(jumper::Telemetry& telemetry) : verdicts_(telemetry.counter("timewarp.events.verdict")) {}
    void count(Verdict verdict) {
        const std::string_view word = verdict == Verdict::stored ? "STORED" : verdict == Verdict::rejected ? "REJECTED" : "BYTE_IDENTICAL";
        verdicts_.add(1, {{"verdict", word}});
    }

private:
    jumper::Counter& verdicts_;
};
} // namespace telemetry_sketch2

// 3. A histogram of sizes, and a counter of bytes.
namespace telemetry_sketch3 {
class Uploads {
public:
    explicit Uploads(jumper::Telemetry& telemetry) : sizes_(telemetry.histogram("shop.upload.size", "By")), bytes_(telemetry.counter("shop.upload.bytes", "By")) {}
    void took(std::size_t bytes, bool compressed) {
        sizes_.record(static_cast<double>(bytes), {{"shop.compressed", compressed}});
        sizes_.record(static_cast<double>(bytes), {"shop.compressed", compressed}); // one attribute, with one pair of braces
        bytes_.add(bytes);
        bytes_.add(bytes, {"shop.compressed", compressed});
        bytes_.add({{"shop.compressed", compressed}}); // adds 1
        const int signed_count = compressed ? 2 : -1;  // a number below zero adds nothing
        bytes_.add(signed_count);
    }

private:
    jumper::Histogram& sizes_;
    jumper::Counter& bytes_;
};
} // namespace telemetry_sketch3

// 4. A duration with an attribute.
namespace telemetry_sketch4 {
class Reports {
public:
    explicit Reports(jumper::Telemetry& telemetry) : building_(telemetry.histogram("shop.report.duration", "s")) {}
    void build(const std::string& kind) {
        const auto began = std::chrono::steady_clock::now();
        // ...
        building_.record(std::chrono::steady_clock::now() - began, {{"shop.report.kind", kind}});
        building_.record(std::chrono::milliseconds{12});
    }

private:
    jumper::Histogram& building_;
};
} // namespace telemetry_sketch4

// 5. A span around plain code that returns a value, and one around code that returns nothing.
namespace telemetry_sketch5 {
int price(int lines);
void archive();
int work(jumper::Telemetry& telemetry) {
    telemetry.span("archive", [] { archive(); });
    return telemetry.span("price order", [] { return price(3); });
}
} // namespace telemetry_sketch5

// 6. A span around a task, and one inside a call that blocks. The task gives a type that only this file knows:
//    the body of that span is in the header, so the compiler finds it here.
namespace telemetry_sketch6 {
namespace {
struct Reserved {
    int pieces = 0;
};
} // namespace
jumper::Task<Reserved> reserve(int order) { co_return Reserved{order}; }
jumper::Task<> tell(int order);
void write_invoice(int order);
jumper::Task<int> work(jumper::Telemetry& telemetry, int order) {
    const Reserved reserved = co_await telemetry.span("reserve stock", reserve(order));
    co_await telemetry.span("tell the customer", tell(order));
    co_await jumper::blocking([&telemetry, order] { telemetry.span("write invoice", [order] { write_invoice(order); }); });
    co_return reserved.pieces;
}
} // namespace telemetry_sketch6

// 7. Facts of the span that runs: numbers, a bool, texts. And a failure of the program's own kind.
namespace telemetry_sketch7 {
void work(const std::string& customer_kind, std::size_t lines, bool express) {
    jumper::Span::current().set("shop.lines", lines).set("shop.express", express).set("shop.customer.kind", customer_kind).set("shop.weight", 2.5);
    if (lines == 0) jumper::Span::current().fail("empty_basket");
}
} // namespace telemetry_sketch7

// 8. A span inside a span. The inner one is the child, and a log line inside it has its span id.
namespace telemetry_sketch8 {
void work(jumper::Telemetry& telemetry, jumper::Logger& log) {
    telemetry.span("import", [&] {
        for (int file = 0; file < 3; ++file)
            telemetry.span("import file", [&] {
                jumper::Span::current().set("shop.file.number", file);
                log.info("imported file {file}", file);
            });
    });
}
} // namespace telemetry_sketch8

// 9. A class that a unit test builds by hand, with no application.
namespace telemetry_sketch9 {
int by_hand() {
    telemetry_sketch1::Ingest ingest{jumper::Telemetry::none()};
    ingest.take();
    return 0;
}
} // namespace telemetry_sketch9

// 10. The trace of the work that runs, for a message that leaves by another way than HTTP.
namespace telemetry_sketch10 {
bool is_traced() {
    const jumper::Trace trace = jumper::Context::current().trace();
    return static_cast<bool>(trace) && (trace.flags & 1) != 0;
}
} // namespace telemetry_sketch10

// 11. What was lost, for a line in the log or a check of the program's own.
namespace telemetry_sketch11 {
class Watch {
public:
    Watch(jumper::Telemetry& telemetry, jumper::Logger& log) : telemetry_(telemetry), log_(log) {}
    void look() {
        if (telemetry_.dropped_spans() > 0) log_.warn("{spans} spans never reached the collector", telemetry_.dropped_spans());
    }

private:
    jumper::Telemetry& telemetry_;
    jumper::Logger& log_;
};
} // namespace telemetry_sketch11

// 12. The wiring: the starter in main, and the component as a dependency.
namespace telemetry_sketch12 {
void ingest(jumper::Registry& app) {
    app.add<telemetry_sketch1::Ingest>(jumper::deps<jumper::Telemetry>{});
    app.add<telemetry_sketch11::Watch>(jumper::deps<jumper::Telemetry, jumper::Logger>{});
}
int program(int argc, char** argv) { return jumper::run(argc, argv, jumper::starters::async, jumper::starters::web, jumper::starters::telemetry, ingest); }
} // namespace telemetry_sketch12
