#include "common.hpp"
void routes(trial::Routes<trial::Api>& r) {
    r.get("/orders", &trial::Api::find); // wrong
}
