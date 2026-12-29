// expect: jumper: only a plain struct can be described
#include <jumper/base/base.hpp>

#include <string>

struct Line {
    explicit Line(std::string name) : sku(std::move(name)) {}
    std::string sku;
};
constexpr auto describe(jumper::type<Line>) {
    return jumper::fields(jumper::field<&Line::sku>()); // wrong
}
