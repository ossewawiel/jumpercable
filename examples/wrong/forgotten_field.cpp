// expect: jumper: the struct has a field that is not in its list
#include <jumper/base/base.hpp>

#include <string>

struct Line {
    std::string sku;
    int quantity = 1;
};
constexpr auto describe(jumper::type<Line>) {
    return jumper::fields(jumper::field<&Line::sku>()); // wrong
}
