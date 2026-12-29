// expect: jumper: derive from jumper::Middleware once, and as a public base class
#include <jumper/web/web.hpp>

class Login : jumper::Middleware { // a class derives privately when nothing says `public`
public:
    jumper::Task<jumper::Response> handle(jumper::Request request, jumper::Next next) override { co_return co_await next(std::move(request)); }
};

void api(jumper::Registry& app) {
    app.add<Login>(); // wrong
}
