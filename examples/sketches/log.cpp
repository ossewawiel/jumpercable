// Sketches for jumper-log (AG-01).
#include "clinic.hpp"
#include "shop/shop.hpp"

#include <jumper/container/container.hpp>
#include <jumper/log/log.hpp>

#include <exception>
#include <string>

namespace log_sketches { // Each sketch has a namespace of its own, so that one file holds them all.

// 1. A component asks for a logger like for any other dependency. It gets its own, named after its class: "s01.Billing".
namespace s01 {
class Billing {
public:
    Billing(shop::Store& store, jumper::Logger& log) : store_(store), log_(log) {}
    void bill(long long id) {
        log_.info("billing order {}", id);
        static_cast<void>(store_.find(id));
    }

private:
    shop::Store& store_;
    jumper::Logger& log_;
};
void billing(jumper::Registry& app) { app.add<Billing>(jumper::deps<shop::Store, jumper::Logger>{}); }
} // namespace s01

// 2. A named placeholder is also a field of the line. The JSON line gets "order": 7 and "lines": 3 beside the text.
namespace s02 {
void placed(jumper::Logger& log, const shop::Order& order) {
    log.info("placed order {order} with {lines} lines", order.id, order.lines.size());
}
} // namespace s02

// 3. The five levels.
namespace s03 {
void all(jumper::Logger& log, const std::string& customer) {
    log.trace("looking up {}", customer);
    log.debug("found {} in the cache", customer);
    log.info("customer {} logged in", customer);
    log.warn("customer {} has {} unpaid orders", customer, 3);
    log.error("cannot reach the payment service");
}
} // namespace s03

// 4. A failure, with what the exception says.
namespace s04 {
void failed(jumper::Logger& log, long long id, const std::exception& failure) {
    log.error("order {order} was not saved: {}", id, failure);
}
} // namespace s04

// 5. Work that is only worth doing when the line is written.
namespace s05 {
std::string dump(const shop::Order& order);
void detail(jumper::Logger& log, const shop::Order& order) {
    if (log.enabled(jumper::Level::debug)) log.debug("order in full: {}", dump(order));
}
} // namespace s05

// 6. Code that is no component takes the application's Logs and names its logger itself.
namespace s06 {
class Importer {
public:
    explicit Importer(jumper::Logs& logs) : log_(logs.logger("shop.import")) {}
    void run() { log_.info("import started"); }

private:
    jumper::Logger& log_;
};
void importing(jumper::Registry& app) { app.add<Importer>(jumper::deps<jumper::Logs>{}); }
} // namespace s06

// 7. Change a level while the program runs. Every logger below "shop" follows (OPS-05).
namespace s07 {
void louder(jumper::Logs& logs) { logs.set_level("shop", jumper::Level::debug); }
} // namespace s07

// 8. Take the change back. The logger follows its parent again.
namespace s08 {
void as_configured(jumper::Logs& logs) { logs.set_level("shop", std::nullopt); }
} // namespace s08

// 9. Read the level of one logger: the one that was set on it, if any, and the one that it uses.
namespace s09 {
bool writes_debug(const jumper::Logs& logs) {
    const std::optional<jumper::LoggerLevels> levels = logs.levels("shop.import");
    return levels && levels->effective <= jumper::Level::debug;
}
} // namespace s09

// 10. A unit test builds the class by hand, and gives it the logger that writes nothing.
namespace s10 {
bool bills_without_an_application(shop::MemoryStore& store) {
    s01::Billing billing{store, jumper::Logger::none()};
    billing.bill(7);
    return true;
}
} // namespace s10

// 11. PetClinic: a service that warns about an owner that does not exist.
namespace s11 {
class OwnerPages {
public:
    OwnerPages(clinic::Owners& owners, jumper::Logger& log) : owners_(owners), log_(log) {}
    bool show(int id) {
        if (owners_.find(id)) return true;
        log_.warn("no owner {owner}", id);
        return false;
    }

private:
    clinic::Owners& owners_;
    jumper::Logger& log_;
};
void pages(jumper::Registry& app) { app.add<OwnerPages>(jumper::deps<clinic::Owners, jumper::Logger>{}); }
} // namespace s11

// 12. A duration and an exception are values as they are. The line says "took 250ms" and what the exception says.
namespace s12 {
void slow(jumper::Logger& log, std::chrono::milliseconds took, const std::exception& failure) {
    log.warn("the payment took {took}", took);
    log.error("the payment failed: {}", failure);
}
} // namespace s12

} // namespace log_sketches
