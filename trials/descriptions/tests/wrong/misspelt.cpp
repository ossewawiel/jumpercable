// 'idd'
#include <jumper/readers.hpp>
struct Order { int id = 0; std::string customer; std::vector<int> lines; };
constexpr auto describe(jumper::type<Order>) { return jumper::fields(
    jumper::field<&Order::idd>(), jumper::field<&Order::customer>(), jumper::field<&Order::lines>()); }
