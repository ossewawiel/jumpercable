#include "parts.hpp"
#include "starters.hpp"
// web asks about metrics, and metrics asks about web. That is no circle, because each component is decided on its own.
void starters::web_parts(jumper::Parts& it) {
    it.add_default<Server>();
    it.add<Timing>(jumper::deps<Server, Metrics>{}).when(jumper::present<Metrics>());
}
