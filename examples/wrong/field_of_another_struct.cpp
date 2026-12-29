// expect: jumper: every field in one list must belong to the same struct
#include <jumper/base/base.hpp>

struct Line {
    int quantity = 1;
};
struct Other {
    int count = 0;
};
constexpr auto describe(jumper::type<Line>) {
    return jumper::fields(jumper::field<&Line::quantity>(), jumper::field<&Other::count>()); // wrong
}
