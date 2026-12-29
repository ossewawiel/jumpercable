// jumper: every field in one list must belong to the same struct
#include <jumper/readers.hpp>
struct Order { int id = 0; int size = 0; };
struct Other { int size = 0; };
constexpr auto describe(jumper::type<Order>) { return jumper::fields( jumper::field<&Order::id>(), jumper::field<&Other::size>()); }
