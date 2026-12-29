// expect: jumper: settings are not read by key
// What a user of Spring's Environment.getProperty writes first.
#include <jumper/config/config.hpp>

std::string read(const jumper::Config& config) {
    return config.get("orders.max-lines"); // wrong
}
