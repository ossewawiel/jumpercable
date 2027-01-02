// expect: jumper: a secret field is always written
#include <jumper/base/base.hpp>

#include <string>

struct Account {
    std::string token;
};
constexpr auto describe(jumper::type<Account>) {
    return jumper::fields(jumper::field<&Account::token>(jumper::secret, jumper::omit_empty)); // wrong
}
