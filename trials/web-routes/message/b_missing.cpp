#include "common.hpp"
void routes(trial::Routes<trial::Api>& r) {
    r.route<"GET /orders/{id}/lines/{line}">(&trial::Api::find); // wrong
}
