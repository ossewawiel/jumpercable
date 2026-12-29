// expect: jumper: the listed dependencies do not match a constructor of this component
// C++ would build a temporary Handle from the Store, and Report would keep a reference to it. The reference would dangle.
#include "shop/shop.hpp"

#include <jumper/container/container.hpp>

struct Handle {
    Handle(shop::Store& store) : store(&store) {}
    shop::Store* store;
};
class Report {
public:
    explicit Report(const Handle& handle) : handle_(handle) {}

private:
    const Handle& handle_;
};

void reports(jumper::Registry& app) {
    app.add<Report>(jumper::deps<shop::Store>{}); // wrong
}
