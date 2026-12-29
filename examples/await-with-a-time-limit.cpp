// Task: wait for two slow services together, with a time limit, and handle the limit (CTX-01, CTX-04, CTX-05, D-30).
//
// Write plain code. Use co_await only for an endpoint that holds many connections open or waits on slow services.
// This is such a case: both calls wait at the same time, on one event loop, and no thread waits with them.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>

#include <chrono>
#include <iostream>
#include <string>

struct Quote {
    std::string sku;
    int in_stock = 0;
    long long cents = 0;
};

// Two clients of slow services. An awaiting function takes its parameters by value: `std::string sku`.
class Stock {
public:
    jumper::Task<int> count(std::string sku);
};
class Prices {
public:
    jumper::Task<long long> cents(std::string sku);
};

inline constexpr jumper::Code quote_late{"SHOP-QUO-0001"};

class Quotes {
public:
    Quotes(Stock& stock, Prices& prices, jumper::EventLoops& loops) : stock_(stock), prices_(prices), loops_(loops) {}

    // The awaiting form. `all` runs both tasks together, and both have ended before the line after it runs. When
    // one fails, the other is asked to end, and `all` throws the failure of the first.
    jumper::Task<jumper::Result<Quote>> quote(std::string sku) {
        try {
            auto [in_stock, cents] = co_await jumper::with_timeout(std::chrono::seconds{2}, jumper::all(stock_.count(sku), prices_.cents(sku)));
            co_return Quote{sku, in_stock, cents};
        } catch (const jumper::DeadlineExceeded& late) {
            // The failure: two seconds are over. Both calls were asked to end, and both have ended. The error says
            //
            //     JUMPER-BASE-0004  the work ran out of time. Its limit was 2s.
            //
            // and carries the limit as the detail `limit`. The caller is expected to decide, so this returns (D-06).
            co_return jumper::Error{quote_late, "no quote for " + sku + " within " + late.faults().front().detail("limit")->value};
        }
        // A client that went away, or a stop, is no DeadlineExceeded. It ends this function with jumper::Cancelled.
    }

    // The plain form, for plain code: an event loop does the work, and this thread waits. The request of the caller
    // stays the same: who asks, the trace, the time that is left, and the cancellation.
    jumper::Result<Quote> quote_now(std::string sku) { return loops_.wait(quote(std::move(sku))); }

private:
    Stock& stock_;
    Prices& prices_;
    jumper::EventLoops& loops_;
};

void quoting(jumper::Registry& app) {
    app.add<Stock>();
    app.add<Prices>();
    app.add<Quotes>(jumper::deps<Stock, Prices, jumper::EventLoops>{});
}

int main(int argc, char** argv) {
    jumper::Application app{jumper::Config::load(argc, argv), jumper::starters::async, quoting};
    app.start();
    const jumper::Result<Quote> quote = app.component<Quotes>().quote_now("sku-1");
    if (quote) std::cout << quote->in_stock << " in stock, at " << quote->cents << " cents\n";
    else std::cout << quote.error().report();
    app.stop();
    return quote ? 0 : 1;
}
