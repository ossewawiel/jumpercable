// write the plain type in missing<...>, without &, \* or const
#include <jumper/application.hpp>
struct Store {}; struct Orders {};
void mail(jumper::Parts& it) { it.when(jumper::missing<Store&>()); }
