#include "token_check.hpp"

#include <jumper/json/json.hpp>

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/pem.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace fruits {

// In JSON, `alg` says how the token claims to be signed. Only one way is accepted, so it is a comparison and no choice.
struct TokenHeader {
    std::string alg;
    std::optional<std::vector<std::string>> crit;
};
struct Claims {
    std::optional<std::string> iss;
    std::optional<double> exp, nbf;
};
struct OneAudience {
    std::optional<std::string> aud;
};
struct Audiences {
    std::vector<std::string> aud;
};
constexpr auto describe(jumper::type<TokenHeader>) { return jumper::fields(jumper::field<&TokenHeader::alg>(jumper::required), jumper::field<&TokenHeader::crit>()); }
constexpr auto describe(jumper::type<Claims>) { return jumper::fields(jumper::field<&Claims::iss>(), jumper::field<&Claims::exp>(), jumper::field<&Claims::nbf>()); }
constexpr auto describe(jumper::type<OneAudience>) { return jumper::fields(jumper::field<&OneAudience::aud>()); }
constexpr auto describe(jumper::type<Audiences>) { return jumper::fields(jumper::field<&Audiences::aud>()); }

namespace {

template <auto Free> struct freed {
    template <class T> void operator()(T* one) const { Free(one); }
};
using file_in_memory = std::unique_ptr<BIO, freed<BIO_free_all>>;
using digest = std::unique_ptr<EVP_MD_CTX, freed<EVP_MD_CTX_free>>;

// Base64 for URLs, as RFC 7515 wants it: no padding, no other letter, and no bits left over. So a token has one form.
std::optional<std::string> decoded(std::string_view text) {
    static constexpr std::string_view letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    static constexpr auto values = [] {
        std::array<signed char, 256> all{};
        all.fill(-1);
        for (std::size_t at = 0; at < letters.size(); ++at) all[static_cast<unsigned char>(letters[at])] = static_cast<signed char>(at);
        return all;
    }();
    if (text.size() % 4 == 1) return std::nullopt;
    std::string out;
    out.reserve(text.size() / 4 * 3 + 2);
    std::uint32_t bits = 0;
    int count = 0;
    for (const char letter : text) {
        const int value = values[static_cast<unsigned char>(letter)];
        if (value < 0) return std::nullopt;
        bits = (bits << 6 | static_cast<std::uint32_t>(value)) & 0xFFFFFF;
        if ((count += 6) < 8) continue;
        count -= 8;
        out += static_cast<char>(bits >> count & 0xFF);
    }
    if ((bits & ((1u << count) - 1)) != 0) return std::nullopt;
    return out;
}
const unsigned char* bytes(std::string_view text) { return reinterpret_cast<const unsigned char*>(text.data()); }

constexpr jumper::JsonLimits few{.nesting = 8};
bool names(const std::string& claims, const std::string& audience) {
    if (const auto one = jumper::from_json<OneAudience>(claims, few)) return one->aud == audience;
    const auto many = jumper::from_json<Audiences>(claims, few);
    if (!many) return false;
    for (const std::string& each : many->aud)
        if (each == audience) return true;
    return false;
}
// Whether a member of this name is `null`, at any depth. The reader of JSON takes `null` for a member that is not there, and
// a token that says `"nbf":null` is no good token (RFC 7519, 4.1.5). The text was read before, so it is JSON.
bool says_null(std::string_view text, std::string_view name) {
    const std::string quoted = '"' + std::string(name) + '"';
    const auto skip = [&text](std::size_t at) { return std::min(text.find_first_not_of(" \t\r\n", at), text.size()); };
    for (std::size_t at = 0; (at = text.find(quoted, at)) != std::string_view::npos;) {
        at = skip(at + quoted.size());
        if (at < text.size() && text[at] == ':' && text.substr(skip(at + 1)).starts_with("null")) return true;
    }
    return false;
}
std::string read_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("the file with the public key cannot be read: " + path);
    std::string text;
    for (char letter = 0; text.size() <= 16384 && file.get(letter);) text += letter;
    return text;
}

} // namespace

struct TokenCheck::key {
    std::unique_ptr<EVP_PKEY, freed<EVP_PKEY_free>> is;
};

TokenCheck::TokenCheck(const TokenSettings& settings) : TokenCheck(read_file(settings.public_key_file), settings.issuer, settings.audience) {}
TokenCheck::TokenCheck(const std::string& pem, std::string issuer, std::string audience) : issuer_(std::move(issuer)), audience_(std::move(audience)) {
    if (issuer_.empty() || audience_.empty()) throw std::runtime_error("the issuer and the audience of the tokens cannot be empty");
    auto made = std::make_unique<key>();
    if (pem.size() <= 16384) {
        const file_in_memory file(BIO_new_mem_buf(pem.data(), static_cast<int>(pem.size())));
        // Without this function OpenSSL would ask the terminal for the password of a file that has one.
        if (file) made->is.reset(PEM_read_bio_PUBKEY(file.get(), nullptr, [](char*, int, int, void*) { return -1; }, nullptr));
    }
    ERR_clear_error();
    if (!made->is || EVP_PKEY_get_base_id(made->is.get()) != EVP_PKEY_RSA || EVP_PKEY_get_bits(made->is.get()) < 2048 || EVP_PKEY_get_bits(made->is.get()) > 8192)
        throw std::runtime_error("the public key for the tokens is no RSA key of 2048 to 8192 bits in PEM");
    key_ = std::move(made);
}
TokenCheck::~TokenCheck() = default;

const char* TokenCheck::refuse(std::string_view authorization, std::chrono::system_clock::time_point now) const {
    constexpr std::string_view scheme = "bearer ";
    if (authorization.size() > scheme.size() + longest_token) return "size";
    for (std::size_t at = 0; at < scheme.size(); ++at) {
        const char letter = at < authorization.size() ? authorization[at] : '\0';
        if ((letter >= 'A' && letter <= 'Z' ? letter + ('a' - 'A') : letter) != scheme[at]) return "scheme"; // RFC 9110: in any case.
    }
    const std::string_view token = authorization.substr(scheme.size());
    const std::size_t first = token.find('.'), second = first == std::string_view::npos ? first : token.find('.', first + 1);
    if (second == std::string_view::npos || token.find('.', second + 1) != std::string_view::npos) return "form";
    const auto header = decoded(token.substr(0, first)), claims = decoded(token.substr(first + 1, second - first - 1)), signature = decoded(token.substr(second + 1));
    if (!header || !claims || !signature) return "form";

    // The signature first, always as RS256 and always with our key. So `none` and a signature with HMAC end here, and nobody
    // without the private key gets a text to the reader of JSON.
    const std::string_view signed_text = token.substr(0, second);
    const digest check(EVP_MD_CTX_new());
    const bool is_ours = check && EVP_DigestVerifyInit(check.get(), nullptr, EVP_sha256(), nullptr, key_->is.get()) == 1 &&
                         EVP_DigestVerify(check.get(), bytes(*signature), signature->size(), bytes(signed_text), signed_text.size()) == 1;
    if (!is_ours) {
        ERR_clear_error(); // The errors of OpenSSL stay with the thread, and the next user of it would find them.
        return "signature";
    }

    const auto says = jumper::from_json<TokenHeader>(*header, few);
    if (!says) return "form";
    if (says->alg != "RS256") return "algorithm";
    if (says->crit || says_null(*header, "crit")) return "critical"; // A rule that this check does not know, and that must not be passed over.
    const auto read = jumper::from_json<Claims>(*claims, few);
    if (!read || says_null(*claims, "nbf")) return "claims";
    if (read->iss != issuer_) return "issuer";
    if (!names(*claims, audience_)) return "audience";
    const double seconds = std::chrono::duration<double>(now.time_since_epoch()).count();
    if (!read->exp || !(seconds < *read->exp)) return "expired"; // No leeway.
    if (read->nbf && seconds < *read->nbf) return "early";
    return nullptr;
}

} // namespace fruits
