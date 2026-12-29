// expect: a_message_uses_the_name_of_a_placeholder_once
#include <jumper/log/log.hpp>

void moved(jumper::Logger& log, long long from, long long to) {
    log.info("moved order {order} to order {order}", from, to); // wrong
}
