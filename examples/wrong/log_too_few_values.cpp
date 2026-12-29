// expect: the_message_needs_one_placeholder_for_each_value
#include <jumper/log/log.hpp>

void placed(jumper::Logger& log, long long id) {
    log.info("placed order {} for {}", id); // wrong
}
