// expect: jumper: bytes are a std::vector<std::byte>
#include <jumper/base/base.hpp>

#include <vector>

struct Picture {
    long long id = 0;
    std::vector<char8_t> data;
};
constexpr auto describe(jumper::type<Picture>) {
    return jumper::fields(jumper::field<&Picture::id>(), jumper::field<&Picture::data>()); // wrong
}
