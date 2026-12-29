// expect: jumper: write plain types here, without &, * or const
#include "shop/shop_fields.hpp"

#include <jumper/container/container.hpp>

void orders(jumper::Registry& app) {
    app.add<shop::Orders>(jumper::deps<shop::Store&, const shop::OrderSettings&>{}); // wrong
}
