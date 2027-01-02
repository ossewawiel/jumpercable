// expect: omit_empty_needs_a_size_that_begins_at_0
#include <jumper/base/base.hpp>

#include <string>
#include <vector>

struct Fruit {
    std::vector<std::string> tags;
};
constexpr auto describe(jumper::type<Fruit>) {
    return jumper::fields(jumper::field<&Fruit::tags>(jumper::omit_empty, jumper::size(1, 30))); // wrong
}
