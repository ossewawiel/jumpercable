#pragma once
#include <jumper/registry.hpp>
#include <string>

struct Mailer;                                                                   // Only declared here
struct Letters { explicit Letters(Mailer&) {} };

void clock(jumper::Registry&);
void store(jumper::Registry&);         // A starter: gives SqlStore as a default
void orders(jumper::Registry&);
void mail(jumper::Registry&);
void letters(jumper::Registry&);
void local_one(jumper::Registry&);     // Each has its own class called Local, in an unnamed namespace
void local_two(jumper::Registry&);
void local_two_without_its_class(jumper::Registry&);
void in_function_one(jumper::Registry&);  // A class inside a static function. Both files have the same names
void in_function_two(jumper::Registry&);
extern std::string locals;
