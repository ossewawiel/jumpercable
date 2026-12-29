// expect: jumper: write plain types here, without &, * or const
// `add` takes the class itself. The constructors of other components still take it as a reference.
#include "shop/shop.hpp"

#include <jumper/container/container.hpp>

void adding(jumper::Registry& app) {
    app.add<shop::Store&>(); // wrong
}
