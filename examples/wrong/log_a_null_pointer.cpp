// expect: jumper: a log value is a number, a bool, a text, a std::chrono duration or an exception
// A null pointer is no text. Log the word that you mean.
#include <jumper/log/log.hpp>

void placed(jumper::Logger& log) {
    log.info("placed order for {customer}", nullptr); // wrong
}
