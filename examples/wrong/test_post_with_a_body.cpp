// expect: jumper: make a request and send it
#include <jumper/test/test.hpp>

void place(jumper::TestApplication& app) {
    app.post("/orders", R"({"customer":"ann"})"); // wrong
}
