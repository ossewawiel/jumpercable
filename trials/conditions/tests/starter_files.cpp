#include "parts.hpp"
#include "starters.hpp"
void starters::files_parts(jumper::Parts& it) {
    it.yields_to("storage");
    it.add_default<Store, FileStore>();
}
