// expect: jumper: a jumper::Task is no answer yet
#include <jumper/web/web.hpp>

class Quiet final : public jumper::Middleware {
public:
    jumper::Task<jumper::Response> handle(jumper::Request request, jumper::Next next) override { co_return next(std::move(request)); } // wrong
};
