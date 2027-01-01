// Good tokens and every bad one, signed here with keys that live as long as the test.
#include "../src/token_check.hpp"

#include "check.hpp"

#include <openssl/bio.h>
#include <openssl/ec.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>

#include <chrono>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace std::chrono_literals;
using fruits::TokenCheck;

namespace {

struct Key {
    explicit Key(EVP_PKEY* made) : is(made, EVP_PKEY_free) {}
    std::shared_ptr<EVP_PKEY> is;
    std::string pem() const {
        BIO* const file = BIO_new(BIO_s_mem());
        PEM_write_bio_PUBKEY(file, is.get());
        char* text = nullptr;
        const long size = BIO_get_mem_data(file, &text);
        const std::string out(text, static_cast<std::size_t>(size));
        BIO_free(file);
        return out;
    }
};
const Key& ours() {
    static const Key key(EVP_RSA_gen(2048u));
    return key;
}
const Key& others() {
    static const Key key(EVP_RSA_gen(2048u));
    return key;
}

std::string encoded(std::string_view text) {
    static constexpr std::string_view letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;
    unsigned bits = 0;
    int count = 0;
    for (const char one : text) {
        bits = bits << 8 | static_cast<unsigned char>(one);
        for (count += 8; count >= 6;) out += letters[bits >> (count -= 6) & 63];
    }
    if (count > 0) out += letters[bits << (6 - count) & 63];
    return out;
}
std::string signature(const std::string& text, const Key& with, const EVP_MD* hash = EVP_sha256(), int padding = RSA_PKCS1_PADDING) {
    EVP_MD_CTX* const context = EVP_MD_CTX_new();
    EVP_PKEY_CTX* options = nullptr;
    EVP_DigestSignInit(context, &options, hash, nullptr, with.is.get());
    EVP_PKEY_CTX_set_rsa_padding(options, padding);
    std::size_t size = 0;
    const auto* const bytes = reinterpret_cast<const unsigned char*>(text.data());
    EVP_DigestSign(context, nullptr, &size, bytes, text.size());
    std::string out(size, '\0');
    EVP_DigestSign(context, reinterpret_cast<unsigned char*>(out.data()), &size, bytes, text.size());
    out.resize(size);
    EVP_MD_CTX_free(context);
    return out;
}
const std::string rs256 = R"({"alg":"RS256","typ":"JWT"})";
const auto now = std::chrono::system_clock::time_point(1800000000s);
const std::string good_claims = R"({"iss":"https://issuer","aud":"fruits","sub":"tests","exp":1800000001})";
std::string token(const std::string& claims, const std::string& header = rs256, const Key& with = ours()) {
    const std::string text = encoded(header) + "." + encoded(claims);
    return text + "." + encoded(signature(text, with));
}
const TokenCheck& check_() {
    static const TokenCheck made(ours().pem(), "https://issuer", "fruits");
    return made;
}
std::string answer(const std::string& header, std::chrono::system_clock::time_point at = now) {
    const char* const why = check_().refuse(header, at);
    CHECK_EQ(ERR_peek_error(), 0u); // Nothing stays behind for the next user of the thread.
    return why == nullptr ? "good" : why;
}
std::string claims(const std::string& text) { return answer("Bearer " + token(text)); }

void good_tokens() {
    CHECK_EQ(claims(good_claims), "good");
    CHECK_EQ(answer("bearer " + token(good_claims)), "good");
    CHECK_EQ(claims(R"({"iss":"https://issuer","aud":["other","fruits"],"exp":1.8e9,"nbf":1800000000})"), "expired"); // At that second it is over.
    CHECK_EQ(claims(R"({"iss":"https://issuer","aud":["other","fruits"],"exp":1800000000.5,"nbf":1800000000})"), "good");
    CHECK_EQ(claims(R"({"iss":"https:\/\/issuer","aud":"\u0066ruits","exp":1800000001,"more":{"a":[1]}})"), "good");
}
void signatures() {
    const std::string text = encoded(rs256) + "." + encoded(good_claims);
    CHECK_EQ(answer("Bearer " + token(good_claims, rs256, others())), "signature");
    CHECK_EQ(answer("Bearer " + text + "."), "signature");
    for (const char* const none : {"none", "None", "nOnE", ""}) CHECK_EQ(answer("Bearer " + encoded(std::string(R"({"alg":")") + none + "\"}") + "." + encoded(good_claims) + "."), "signature");
    // HMAC with the public key as its secret, which a library takes that believes the header.
    const std::string pem = ours().pem(), hs256 = encoded(R"({"alg":"HS256"})") + "." + encoded(good_claims);
    unsigned size = 0;
    unsigned char mac[EVP_MAX_MD_SIZE];
    HMAC(EVP_sha256(), pem.data(), static_cast<int>(pem.size()), reinterpret_cast<const unsigned char*>(hs256.data()), hs256.size(), mac, &size);
    CHECK_EQ(answer("Bearer " + hs256 + "." + encoded({reinterpret_cast<const char*>(mac), size})), "signature");
    // Our key with another hash or another padding.
    CHECK_EQ(answer("Bearer " + text + "." + encoded(signature(text, ours(), EVP_sha512()))), "signature");
    CHECK_EQ(answer("Bearer " + text + "." + encoded(signature(text, ours(), EVP_sha256(), RSA_PKCS1_PSS_PADDING))), "signature");
    // Signed as RS256 by us, and it says something else.
    for (const char* const other : {"none", "HS256", "RS512", "PS256", "rs256", ""}) CHECK_EQ(answer("Bearer " + token(good_claims, std::string(R"({"alg":")") + other + "\"}")), "algorithm");
    CHECK_EQ(answer("Bearer " + token(good_claims, R"({"typ":"JWT"})")), "form");
    CHECK_EQ(answer("Bearer " + token(good_claims, R"({"alg":"RS256","crit":["exp"]})")), "critical");
    for (const char* const none : {"null", "[]", " \t null"}) CHECK_EQ(answer("Bearer " + token(good_claims, std::string(R"({"alg":"RS256","crit" :)") + none + "}")), "critical");
    // One changed bit anywhere.
    const std::string whole = token(good_claims);
    int refused = 0;
    for (std::size_t at = 0; at < whole.size(); ++at) {
        std::string changed = whole;
        changed[at] = changed[at] == 'A' ? 'B' : 'A';
        refused += answer("Bearer " + changed) != "good";
    }
    CHECK_EQ(static_cast<std::size_t>(refused), whole.size());
}
void what_it_must_say() {
    CHECK_EQ(claims(R"({"aud":"fruits","exp":1800000001})"), "issuer");
    CHECK_EQ(claims(R"({"iss":null,"aud":"fruits","exp":1800000001})"), "issuer");
    CHECK_EQ(claims(R"({"iss":"","aud":"fruits","exp":1800000001})"), "issuer");
    CHECK_EQ(claims(R"({"iss":"https://issuer/","aud":"fruits","exp":1800000001})"), "issuer");
    CHECK_EQ(claims(R"({"iss":["https://issuer"],"aud":"fruits","exp":1800000001})"), "claims");
    CHECK_EQ(claims(R"({"iss":"https://issuer","exp":1800000001})"), "audience");
    for (const char* const wrong : {"null", "\"\"", "\"fruit\"", "\"Fruits\"", "[]", "[\"a\",\"b\"]", "[[\"fruits\"]]", "{\"a\":\"fruits\"}", "true"})
        CHECK_EQ(claims(std::string(R"({"iss":"https://issuer","exp":1800000001,"aud":)") + wrong + "}"), "audience");
    CHECK_EQ(claims(R"({"iss":"https://issuer","aud":"fruits"})"), "expired");
    CHECK_EQ(claims(R"({"iss":"https://issuer","aud":"fruits","exp":null})"), "expired");
    for (const char* const over : {"1800000000", "1799999999", "0", "-1", "1799999999.999"}) CHECK_EQ(claims(std::string(R"({"iss":"https://issuer","aud":"fruits","exp":)") + over + "}"), "expired");
    for (const char* const wrong : {"\"1800000001\"", "true", "[1800000001]", "1e999"}) CHECK_EQ(claims(std::string(R"({"iss":"https://issuer","aud":"fruits","exp":)") + wrong + "}"), "claims");
    CHECK_EQ(claims(R"({"iss":"https://issuer","aud":"fruits","exp":1900000000,"nbf":1800000001})"), "early");
    CHECK_EQ(claims(R"({"iss":"https://issuer","aud":"fruits","exp":1900000000,"nbf":"no"})"), "claims");
    CHECK_EQ(claims(R"({"iss":"https://issuer","aud":"fruits","exp":1900000000,"nbf":null})"), "claims");
    CHECK_EQ(claims(R"({"iss":"https://issuer","aud":"fruits","exp":1900000000,"more":["nbf",null,"\"nbf\":null"]})"), "good");
    CHECK_EQ(answer("Bearer " + token(good_claims), now + 1s), "expired");
}
void forms() {
    const std::string good = token(good_claims);
    for (const std::string& wrong : std::vector<std::string>{"", "Bearer", "Basic " + good, good, " Bearer " + good, "Bearer\t" + good}) CHECK_EQ(answer(wrong), "scheme");
    for (const std::string& wrong : std::vector<std::string>{"", ".", "..", "...", "a.b", "not.a.token", " " + good, good + " ", good + "=", good + ".", good + ", Bearer " + good, "." + good, std::string("a\0.b.c", 6), "\xff.\xff.\xff"})
        CHECK(answer("Bearer " + wrong) == "form" || answer("Bearer " + wrong) == "signature");
    CHECK_EQ(answer("Bearer " + good + "="), "form");
    // The last letter of a signature of 256 bytes has four bits of it, and two that must be zero.
    std::string twin = good;
    twin.back() = static_cast<char>(twin.back() + 1);
    CHECK(answer("Bearer " + twin) == "form" || answer("Bearer " + twin) == "signature");
    CHECK_EQ(claims("[]"), "claims");
    CHECK_EQ(claims("no json"), "claims");
    CHECK_EQ(claims(std::string(500, '[')), "claims");
    const std::string filled = R"({"iss":"https://issuer","aud":"fruits","exp":1800000001,"x":")";
    std::string largest;
    for (std::size_t size = 2000; size < 3200; ++size) {
        const std::string one = token(filled + std::string(size, 'x') + "\"}");
        if (one.size() > fruits::longest_token) {
            CHECK_EQ(answer("Bearer " + one), "size");
            break;
        }
        largest = one;
        size += one.size() < fruits::longest_token - 200 ? 50 : 0;
    }
    CHECK_EQ(answer("Bearer " + largest), "good");
}
void keys() {
    const auto refused = [](const std::string& pem) { CHECK_THROWS(std::runtime_error, TokenCheck(pem, "a", "b")); };
    refused("");
    refused("no key");
    refused(Key(EVP_RSA_gen(1024u)).pem());
    refused(Key(EVP_EC_gen("P-256")).pem());
    refused(Key(EVP_PKEY_Q_keygen(nullptr, nullptr, "RSA-PSS", std::size_t{2048})).pem());
    refused(ours().pem().substr(0, 200));
    refused("-----BEGIN PUBLIC KEY-----\nProc-Type: 4,ENCRYPTED\nDEK-Info: AES-128-CBC,00112233445566778899AABBCCDDEEFF\n\n" + ours().pem().substr(27)); // It must not ask for a password.
    CHECK_THROWS(std::runtime_error, TokenCheck(ours().pem(), "", "b"));
    CHECK_THROWS(std::runtime_error, TokenCheck(ours().pem(), "a", ""));
    CHECK_THROWS(std::runtime_error, TokenCheck(fruits::TokenSettings{"a", "b", "no such file"}));
}

} // namespace

int main(int argc, char** argv) {
    return check::run(argc, argv, {{"good tokens", good_tokens}, {"signatures", signatures}, {"what it must say", what_it_must_say}, {"forms", forms}, {"keys", keys}});
}
