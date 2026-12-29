// expect: jumper: send a jumper::Request
#include <jumper/test/test.hpp>

void place(jumper::TestApplication& app) {
    app.post("/orders", R"({"customer":"ann"})"); // wrong
}
