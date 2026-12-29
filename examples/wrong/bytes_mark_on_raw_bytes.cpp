// expect: the word bytes marks a number that counts bytes
#include <jumper/base/base.hpp>

#include <cstddef>
#include <vector>

struct Picture {
    long long id = 0;
    std::vector<std::byte> data;
};
constexpr auto describe(jumper::type<Picture>) {
    return jumper::fields(jumper::field<&Picture::id>(), jumper::field<&Picture::data>(jumper::bytes)); // wrong
}
