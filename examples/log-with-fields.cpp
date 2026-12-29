// Task: write log lines with fields, and set levels (OPS-04, OPS-05).
//
// A component takes a jumper::Logger& like any other dependency. It gets a logger of its own, named after its class.
// The compiler counts the placeholders against the values. A named placeholder is also a field of the JSON line.
#include "shop/shop.hpp"

#include <jumper/jumper.hpp>

#include <exception>

namespace shop {

class Billing {
public:
    Billing(Store& store, jumper::Logger& log) : store_(store), log_(log) {}

    void bill(long long id) {
        log_.debug("looking up order {order}", id);
        try {
            const auto order = store_.find(id);
            if (!order) {
                log_.warn("order {order} is not there", id);
                return;
            }
            log_.info("billed order {order} of {customer} with {lines} lines", id, order->customer, order->lines.size());
        } catch (const std::exception& failure) {
            log_.error("order {order} was not billed: {}", id, failure);
            throw;
        }
    }

private:
    Store& store_;
    jumper::Logger& log_;
};

} // namespace shop

void billing(jumper::Registry& app) {
    app.add<shop::MemoryStore>().as<shop::Store>();
    app.add<shop::Billing>(jumper::deps<shop::Store, jumper::Logger>{}); // the logger is named "shop.Billing"
}

// The levels come from the settings, by logger name and by every part of the name before it:
//
//     logging.level.root=warn
//     logging.level.shop=info
//     logging.level.shop.Billing=debug
//
// A JSON line carries the named values as fields beside the message. Its other fields are decided with jumper-telemetry:
//
//     {"level":"info","logger":"shop.Billing","message":"billed order 7 of ann with 2 lines","order":7,"customer":"ann","lines":2}
int main(int argc, char** argv) { return jumper::run(argc, argv, billing); }
