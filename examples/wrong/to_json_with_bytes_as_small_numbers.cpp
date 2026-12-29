// expect: jumper: to_json takes a struct with a field list, a bool, a number, a std::string, a duration, a std::chrono::system_clock::time_point, a std::vector<std::byte>
#include <jumper/json/json.hpp>

#include <string>
#include <vector>

std::string written(const std::vector<unsigned char>& picture) {
    return jumper::to_json(picture); // wrong
}
