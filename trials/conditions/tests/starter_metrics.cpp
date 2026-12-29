#include "parts.hpp"
#include "starters.hpp"
void starters::metrics_parts(jumper::Parts& it) {
    it.when(jumper::property("metrics.enabled").is("true").or_unset());
    it.add_default<Metrics>();
    it.add<MetricsPage>(jumper::deps<Server, Metrics>{}).when(jumper::present<Server>());
}
