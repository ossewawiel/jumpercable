#include "desc.hpp"
#include <cstdio>
#include <optional>
#include <chrono>
struct Address { std::string street; int number = 0; };
struct Order { int id = 0; std::string customer; std::optional<int> discount; Address to; std::vector<int> lines; std::chrono::seconds ttl{5};
    static constexpr auto describe() { return d::fields<Order>(d::f("id", &Order::id, "Order number"), d::f("customer", &Order::customer), d::f("discount", &Order::discount), d::f("to", &Order::to), d::f("lines", &Order::lines), d::f("ttl", &Order::ttl)); } };
int main() { int n = 0; std::apply([&](auto... x) { ((std::printf("%.*s ", (int)x.name.size(), x.name.data()), ++n), ...); }, Order::describe()); std::printf("= %d\n", n); return n == 6 ? 0 : 1; }
