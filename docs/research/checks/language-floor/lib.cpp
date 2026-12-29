#include "lib.h"
#include <expected>
#include <format>
static std::expected<std::string,int> inner(const std::string& n){ if(n.empty()) return std::unexpected(7); return std::format("hello {}",n);}
t::result<std::string> t::greet(const std::string& n){ auto r=inner(n); if(r) return *r; return error{"E"+std::to_string(r.error())}; }
