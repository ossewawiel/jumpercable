// expect: Bytes of a fixed size are a std::vector<std::byte> with size(16, 16)
#include <jumper/config/config.hpp>

#include <array>
#include <cstddef>

struct Device {
    std::array<std::byte, 16> id{};
};
constexpr auto describe(jumper::type<Device>) { return jumper::fields(jumper::field<&Device::id>()); }

Device read(const jumper::Config& config) {
    return config.bind<Device>("device"); // wrong
}
