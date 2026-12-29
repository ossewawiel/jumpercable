#include "parts.hpp"
#include "starters.hpp"
void starters::storage_parts(jumper::Parts& it) {
    it.when(jumper::property("store.url"));
    it.add_default<Pool>();
    it.add_default<Store, SqlStore>(jumper::deps<Pool>{});
}
