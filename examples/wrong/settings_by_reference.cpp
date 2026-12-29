// expect: jumper: the listed dependencies do not match a constructor of this component
// Settings are the same for every component, so nobody may change them. Take const shop::OrderSettings&.
#include "shop/shop_fields.hpp"

#include <jumper/container/container.hpp>

class Limits {
public:
    explicit Limits(shop::OrderSettings& settings);
};

void limits(jumper::Registry& app) {
    app.settings<shop::OrderSettings>("orders");
    app.add<Limits>(jumper::deps<shop::OrderSettings>{}); // wrong
}
