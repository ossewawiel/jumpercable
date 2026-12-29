#include "common.hpp"
void routes(trial::Routes<trial::Api>& r) {
    r.get("/orders/{id}/lines/{line}", &trial::Api::find); // wrong
}
