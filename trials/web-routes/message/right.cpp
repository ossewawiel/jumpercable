#include "common.hpp"
void routes(trial::Routes<trial::Api>& r) {
    r.get("/orders/{id}", &trial::Api::find);
    r.route<"GET /orders/{id}/lines/{line}">(&trial::Api::line);
    r.route<"GET /orders">(&trial::Api::all);
}
