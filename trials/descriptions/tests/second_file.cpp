// Uses the same types from a second file, so the linker must accept both copies of each table.
#include <jumper/readers.hpp>

#include "types.hpp"

const jumper::shape& order_from_another_file() { return jumper::shape_of<shop::Order>(); }
