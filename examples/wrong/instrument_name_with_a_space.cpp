// expect: the_name_of_an_instrument_starts_with_a_letter_and_has_letters_digits_and_the_marks_underscore_dot_dash_and_slash
#include <jumper/telemetry/telemetry.hpp>

jumper::Counter& placed(jumper::Telemetry& telemetry) {
    return telemetry.counter("orders placed"); // wrong
}
