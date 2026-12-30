// The check of a bearer token: a JWT with RS256 (SEC-04, and "The token check" in bench/README.md). It is a probe of the
// thin slice and belongs to this service. It is no part of Jumpercable.
#pragma once

#include <jumper/base/describe.hpp>

#include <chrono>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

namespace fruits {

struct TokenSettings { // fruits.token
    std::string issuer, audience, public_key_file;
};
constexpr auto describe(jumper::type<TokenSettings>) {
    return jumper::fields(jumper::field<&TokenSettings::issuer>(jumper::required), jumper::field<&TokenSettings::audience>(jumper::required),
                          jumper::field<&TokenSettings::public_key_file>(jumper::required));
}

// What a header may have at most. It is checked before anything is decoded.
inline constexpr std::size_t longest_token = 4096;

class TokenCheck {
public:
    explicit TokenCheck(const TokenSettings& settings); // Reads the file.
    // Throws std::runtime_error for a text that holds no public RSA key of 2048 to 8192 bits.
    TokenCheck(const std::string& public_key_pem, std::string issuer, std::string audience);
    ~TokenCheck();
    TokenCheck(const TokenCheck&) = delete;
    TokenCheck& operator=(const TokenCheck&) = delete;

    // Null: the value of the header `authorization` holds a good token. Otherwise one word for the log. The word says
    // nothing of what the token holds.
    const char* refuse(std::string_view authorization, std::chrono::system_clock::time_point now) const;

private:
    struct key;
    std::unique_ptr<const key> key_;
    const std::string issuer_, audience_;
};

} // namespace fruits
