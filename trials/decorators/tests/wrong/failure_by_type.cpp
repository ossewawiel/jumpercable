// a retry covers a Failure by its kind
#include <jumper/decorators.hpp>
jumper::Covered covered = jumper::thrown<jumper::Failure>("Failure");
