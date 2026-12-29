// this component is not an I
#include <jumper/application.hpp>
struct Store {}; struct Orders {};
void mail(jumper::Parts& it) { it.add_default<Store, Orders>(); }
