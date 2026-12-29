#include "parts.hpp"
#include "starters.hpp"
void starters::health_parts(jumper::Parts& it) { it.add<StoreCheck>(jumper::deps<Store>{}).when(jumper::present<Store>()); }
