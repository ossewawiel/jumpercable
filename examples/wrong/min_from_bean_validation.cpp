// expect: jumper: write at_least(1) for the smallest number
// What a user of Bean Validation writes first.
#include <jumper/base/base.hpp>

struct Line {
    int quantity = 1;
};
constexpr auto describe(jumper::type<Line>) {
    return jumper::fields(jumper::field<&Line::quantity>((jumper::min)(1))); // wrong
}
