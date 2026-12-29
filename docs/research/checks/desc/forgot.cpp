#include "desc.hpp"
struct Order { int id = 0; std::string customer; std::vector<int> lines; };
constexpr auto t = d::fields<Order>(d::f("id", &Order::id), d::f("customer", &Order::customer));
int main() {}
