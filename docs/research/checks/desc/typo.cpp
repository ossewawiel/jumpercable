#include "desc.hpp"
struct Order { int id = 0; };
constexpr auto t = d::fields<Order>(d::f("id", &Order::idd));
int main() {}
