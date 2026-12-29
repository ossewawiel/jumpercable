#pragma once
#include <string>
#include <vector>
#define KIT_TAG "tag"
namespace kit { struct widget { std::string name; }; inline std::vector<widget> make(){ return {{"a"},{"b"}}; } }
