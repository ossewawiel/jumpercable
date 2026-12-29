// expect: jumper: include the header of the class in the brackets
#include <jumper/app/app.hpp>

class Legacy; // its header is not included

void host(jumper::Application& app, Legacy& legacy) {
    app.provide<Legacy>(legacy); // wrong
}
