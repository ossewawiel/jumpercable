// expect: this_name_belongs_to_the_log_line_itself
#include <jumper/log/log.hpp>

void changed(jumper::Logger& log, int level) {
    log.info("the stock is at {level}", level); // wrong
}
