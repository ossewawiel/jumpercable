// expect: every status is an answer, also 404 and 500
#include <jumper/test/test.hpp>

void warm_up(jumper::TestApplication& app) {
    app.get("/orders/7"); // wrong
}
