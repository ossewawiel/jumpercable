#pragma once

#include "fruit_service.hpp"

#include <jumper/jumper.hpp>

namespace fruits {
void fruit_api(jumper::Registry& app); // The routes of the service.
}
