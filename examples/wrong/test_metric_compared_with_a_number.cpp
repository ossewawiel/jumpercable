// expect: jumper: compare a count
#include <jumper/test/test.hpp>

bool two_orders_were_counted(jumper::TestApplication& app) {
    return app.metric("shop.orders.placed") == 2; // wrong
}
