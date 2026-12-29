#include "parts.hpp"
#include "starters.hpp"
void orders(jumper::Registry& app) { app.add<Orders>(jumper::deps<Store, Mailer>{}); }
void own_store(jumper::Registry& app) { app.add<MemoryStore>().as<Store>(); }
