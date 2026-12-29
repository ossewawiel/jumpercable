// expect: jumper: the settings come first
#include <jumper/test/test.hpp>

void orders(jumper::Registry& app);

bool the_application_starts() {
    jumper::TestApplication app{orders}; // wrong
    app.start();
    return app.running();
}
