#include "common.hpp"
void routes(trial::Routes<trial::Api>& r) {
    r.route<"GET /orders">(&trial::Api::find); // wrong
}
