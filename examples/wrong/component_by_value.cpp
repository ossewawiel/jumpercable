// expect: jumper: the listed dependencies do not match a constructor of this component
// The report would get a copy of the store, and the copy would not see what the application saves later.
#include "shop/shop.hpp"

#include <jumper/container/container.hpp>

class Report {
public:
    explicit Report(shop::MemoryStore store);
};

void reports(jumper::Registry& app) {
    app.add<shop::MemoryStore>();
    app.add<Report>(jumper::deps<shop::MemoryStore>{}); // wrong
}
