#include "modules.hpp"

struct Mailer {};
void mail(jumper::Registry& app) { app.add<Mailer>(); }
