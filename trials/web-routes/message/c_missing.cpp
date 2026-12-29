#include "named.hpp"
void routes(trial::NamedRoutes<trial::Api>& r) {
    r.route<"GET /orders/{id}/lines/{line}">(&trial::Api::find); // wrong
}
