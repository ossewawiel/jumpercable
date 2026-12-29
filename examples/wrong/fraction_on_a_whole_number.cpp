// expect: jumper: this rule does not fit the type of the field
// The bound would be cut to 0. A fraction needs a field that is a float or a double.
#include <jumper/base/base.hpp>

struct Discount {
    int percent = 0;
};
constexpr auto describe(jumper::type<Discount>) {
    return jumper::fields(jumper::field<&Discount::percent>(jumper::at_least(0.5))); // wrong
}
