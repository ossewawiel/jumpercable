// write a condition here: jumper::property
#include <jumper/application.hpp>
struct Store {}; struct Orders {};
void mail(jumper::Parts& it) { it.add<Orders>().when("mail.host"); }
