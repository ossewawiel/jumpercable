// In place of token_check.cpp, where the build found no OpenSSL. Such a service never starts, so no route is ever open.
#include "token_check.hpp"

#include <stdexcept>

namespace fruits {

struct TokenCheck::key {};
TokenCheck::TokenCheck(const TokenSettings&) { throw std::runtime_error("this build has no token check, because OpenSSL 3 was not there when it was built"); }
TokenCheck::TokenCheck(const std::string&, std::string, std::string) : TokenCheck(TokenSettings{}) {}
TokenCheck::~TokenCheck() = default;
const char* TokenCheck::refuse(std::string_view, std::chrono::system_clock::time_point) const { return "build"; }

} // namespace fruits
