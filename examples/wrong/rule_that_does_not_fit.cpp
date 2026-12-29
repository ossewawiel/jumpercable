// expect: jumper: this rule does not fit the type of the field
#include <jumper/base/base.hpp>

#include <string>

struct Line {
    std::string sku;
};
constexpr auto describe(jumper::type<Line>) {
    return jumper::fields(jumper::field<&Line::sku>(jumper::at_least(1))); // wrong
}
