// expect: there_is_no_placeholder_with_a_number
// What a user of std::format or of SLF4J's indexed form writes. The values come in the order of the placeholders.
#include <jumper/log/log.hpp>

void placed(jumper::Logger& log, long long id, const char* customer) {
    log.info("customer {1} placed order {0}", id, customer); // wrong
}
