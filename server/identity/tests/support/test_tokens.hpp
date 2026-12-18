// OD-1 D1: shared test token issuer for the SIGNIN tests. Two flavors, one
// real JWS shape (three base64url parts, alg RS256, a kid):
//
// 1. Dependency-free (every build): the "signature" is an HMAC-SHA256 under
//    a test secret, and the matching RsaVerify is the same HMAC compare. The
//    real FirebaseTokenVerifier claim and structure logic runs untouched on
//    top, so host_test and the client tests exercise every rejection path
//    (malformed, bad_header, wrong_issuer, wrong_audience, empty_subject,
//    expired, not_yet_valid, wrong signer) deterministically without any
//    crypto library.
//
// 2. Real RSA (POKO_WITH_OPENSSL builds only): the fixed test keypair below,
//    signed with EVP (RSASSA-PKCS1-v1_5 over SHA-256) — the exact scheme
//    identity::OpenSslRsaVerify verifies. worker_auth_test proves the whole
//    RSA layer against it, and the e2e feeds real-signed tokens to the real
//    pokox_host binary through a --firebase-certs metadata file.
//
// Test-only material: the embedded key guards nothing and its private half
// is published deliberately (in the repo) so it can never sign anything real.
#ifndef POKO_IDENTITY_TESTS_SUPPORT_TEST_TOKENS_HPP
#define POKO_IDENTITY_TESTS_SUPPORT_TEST_TOKENS_HPP

#include "poko/identity/worker_auth.hpp" // base64url_encode, hmac_sha256 (via frame.hpp)

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#ifdef POKO_WITH_OPENSSL
#include "poko/identity/firebase_rsa.hpp"

#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/pem.h>

#include <memory>
#include <stdexcept>
#endif

namespace poko::test_tokens {

using poko::identity::base64url_encode;

// Deterministic unix "now" the token times anchor to.
inline constexpr std::int64_t kTestNow = 1'700'000'000;
inline constexpr const char* kTestProject = "test-project";
inline constexpr const char* kTestKid = "test-key-1";

// --- flavor 1: HMAC-signed stand-in (dependency-free) -----------------------

inline constexpr const char* kHmacSecret = "test-issuer-key";

[[nodiscard]] inline std::vector<std::uint8_t> hmac_sign(std::string_view signing_input) {
  const std::string secret(kHmacSecret);
  return poko::net::hmac_sha256(std::vector<std::uint8_t>(secret.begin(), secret.end()),
                                reinterpret_cast<const std::uint8_t*>(signing_input.data()),
                                signing_input.size());
}

// The RsaVerify the tests install in HostConfig: signature = HMAC under the
// same secret. Any other signer (the forged-token case) fails.
[[nodiscard]] inline bool hmac_rsa_verify(std::string_view signing_input,
                                          const std::vector<std::uint8_t>& signature) {
  const auto mac = hmac_sign(signing_input);
  if (signature.size() != mac.size()) return false;
  for (std::size_t i = 0; i < mac.size(); ++i)
    if (signature[i] != mac[i]) return false;
  return true;
}

// One Firebase-shape claims object: iss/aud for the project, sub, email and
// name derived from it, iat/exp as given. The full-string form is also how
// the rejection tests build hostile payloads (wrong issuer, missing sub...).
[[nodiscard]] inline std::string claims(std::int64_t iat, std::int64_t exp, const std::string& project,
                                        const std::string& sub) {
  return "{\"iss\":\"https://securetoken.google.com/" + project + "\",\"aud\":\"" + project +
         "\",\"sub\":\"" + sub + "\",\"email\":\"" + sub + "@users.pokox.test\",\"name\":\"Player " + sub +
         "\",\"iat\":" + std::to_string(iat) + ",\"exp\":" + std::to_string(exp) + "}";
}

// A token that verifies against hmac_rsa_verify for `project` at kTestNow.
// exp defaults one hour out; pass smaller windows for the expiry tests.
[[nodiscard]] inline std::string make_token(const std::string& sub, const std::string& project = kTestProject,
                                            std::int64_t iat = kTestNow - 60,
                                            std::int64_t exp = kTestNow + 3600,
                                            std::string_view kid = kTestKid) {
  const std::string header = "{\"alg\":\"RS256\",\"kid\":\"" + std::string(kid) + "\"}";
  const std::string payload = claims(iat, exp, project, sub);
  const std::string signing_input = base64url_encode(header) + "." + base64url_encode(payload);
  const auto mac = hmac_sign(signing_input);
  return signing_input + "." + base64url_encode(std::string(mac.begin(), mac.end()));
}

// A well-shaped token signed by "someone else": structure intact, signature
// unverifiable. Exercises the bad_signature path end to end.
[[nodiscard]] inline std::string make_forged_token(const std::string& sub,
                                                   const std::string& project = kTestProject) {
  const std::string header = "{\"alg\":\"RS256\",\"kid\":\"" + std::string(kTestKid) + "\"}";
  const std::string payload = claims(kTestNow - 60, kTestNow + 3600, project, sub);
  const std::string attacker = "attacker-key";
  const std::string signing_input = base64url_encode(header) + "." + base64url_encode(payload);
  const auto mac = poko::net::hmac_sha256(std::vector<std::uint8_t>(attacker.begin(), attacker.end()),
                               reinterpret_cast<const std::uint8_t*>(signing_input.data()),
                               signing_input.size());
  return signing_input + "." + base64url_encode(std::string(mac.begin(), mac.end()));
}

#ifdef POKO_WITH_OPENSSL

// --- flavor 2: real RSA (RSASSA-PKCS1-v1_5 / SHA-256) ------------------------

inline constexpr const char* kTestPrivateKeyPem =
    "-----BEGIN PRIVATE KEY-----\n"
    "MIIEvQIBADANBgkqhkiG9w0BAQEFAASCBKcwggSjAgEAAoIBAQDLyS8V55wC822w\n"
    "aePCW/bkn1GBb3miHPOpdW8XkHRlMIE62sZwQ7Gg/iLtGmZYW7eEmROwDXrPgrnF\n"
    "GESiOQvHbJXPaJqmg94JQj+IV3LrX8aPdjB1ml8X9qifeZ7IpCcakgBYw5BLGAMt\n"
    "a7BKOrIPZz6F70gG1ljgtKkgRIvfS92SLswrDfd0Yy2FmbPYjl6KtkMsC5mnuI/V\n"
    "8gQ4LskjKNwkocqa+CVhNRHsy6LBupergjXKrDX1hC3PJ2b/ZrM1g/M7dPHkGcZL\n"
    "9cEtj/70RXxrwYhlxLd1fnQD4KJwHuxTciQBleqGnE6e7lZV0nsWrX2lj+mzEfm/\n"
    "MbBf74KpAgMBAAECggEAWvtV0c5HeYvMF5yXCqG7b2Pv5D1sTSPm52veLuOYC8tl\n"
    "juy49stKRUnhNwF32xALtaAQSaQjBf1jyiqlDdYxO5ZvphuaHCi4m2Kf8dO1I3/t\n"
    "qwRF62OB/DVsIFMQwJyFNtgjXn3lcJlmZcN0ABgHglgCcpKbki3lnWEbNyRTXFv6\n"
    "470df4xoKZVRgQovtg/UH6uAAPrt+SO0siWAuHnWWNYN7XY98Y5cDtpuJTQ+NAV/\n"
    "EUFkwCKZSjLjlfape74mtBh6P4b2K5+kw5Yfsjk/r/4PsyHYvfyqyRcTIBNqvhz9\n"
    "XoJppXVGVyR5+t1TpYC+Jc/yug+zim6EQNi8krZFTwKBgQDyDoaaGwPB194DCSuX\n"
    "mgHAz+4/+halQdoFDmg4FQqx1Zi/iINgJ2np1mMa1zzrVmSnDg+H6YlxbgNzFioU\n"
    "mRdqtAaIy1HNjVNRW6NgJ0zCNxe6UPUVsbM/zg+rvDUPTvc2sp9XkF1cfVEkQgD0\n"
    "PnW4X7OGKQtsNRXVMRQPWAcUYwKBgQDXhkycOIYRJPlvQJwJnWrj7foKGBlRMT2g\n"
    "Yxp2uzCqUftxAWG1HYIMVoRZpfGWtS2R43pIRO1d9W6Knsq/PeDGldtPaVL4/WX/\n"
    "LhNG0Brgpomq+oWmXXSTuDKW9XhgHLMe88XlesED1UoWl0qITifg6HhpRVl4Eh5m\n"
    "J3gWtHncgwKBgQDYo3WGsUzwjaIu92MjgPu2tKKYcd0YtNJLGjTelL6IoRHfwm9K\n"
    "fJwHZBA48pCcVCsrdKMj0jln4r2FoD2zR700i8EZZ1dkb+s08p5LLYE+hY5f+5sO\n"
    "eodiQKu32W9nrxYEx2NjPFrCr4oSuFwgPVKg3E5RcaS+iNhsgUth3Dgh3wKBgHlq\n"
    "Nw5q6VwPMFX0V/Mys1zkW9AD839B9i28ptPscGYC+VuYI6scjH7W3oiCa68zMhDV\n"
    "zbWY3v/nm/aLrjw+Z7p4Aayi8RND7YnsMv/ZjMqyByxDJberPllZk2ZnswCyKlZt\n"
    "jjbRCJtYNPy1Dk/rd5vEWtEzOEvkKSvzYDuqQFxxAoGAfKu5bA0eaPFkObQm1K+c\n"
    "cIlu0ZeJfmFiTry1tduz0ZLLx415aCIkcdJyTS6ctlk3+ulOOPOCWuvrQgmBimjr\n"
    "EJ9F8mrbJlrr90NEJ5fHCxiOioGVrO3QXKNQyfu9YAc7ESG4cit7K2UqvoCAG8Wr\n"
    "yBzxhNbmDBWOpkfuEV482CQ=\n"
    "-----END PRIVATE KEY-----\n";

// The matching SPKI PEM — the value the e2e's --firebase-certs file maps the
// kid to (bare public keys are one of the two accepted import paths).
inline constexpr const char* kTestPublicKeyPem =
    "-----BEGIN PUBLIC KEY-----\n"
    "MIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEAy8kvFeecAvNtsGnjwlv2\n"
    "5J9RgW95ohzzqXVvF5B0ZTCBOtrGcEOxoP4i7RpmWFu3hJkTsA16z4K5xRhEojkL\n"
    "x2yVz2iapoPeCUI/iFdy61/Gj3YwdZpfF/aon3meyKQnGpIAWMOQSxgDLWuwSjqy\n"
    "D2c+he9IBtZY4LSpIESL30vdki7MKw33dGMthZmz2I5eirZDLAuZp7iP1fIEOC7J\n"
    "IyjcJKHKmvglYTUR7MuiwbqXq4I1yqw19YQtzydm/2azNYPzO3Tx5BnGS/XBLY/+\n"
    "9EV8a8GIZcS3dX50A+CicB7sU3IkAZXqhpxOnu5WVdJ7Fq19pY/psxH5vzGwX++C\n"
    "qQIDAQAB\n"
    "-----END PUBLIC KEY-----\n";

// Signs `signing_input` with the embedded test key — real RSA math, so the
// result verifies through identity::OpenSslRsaVerify.
[[nodiscard]] inline std::vector<std::uint8_t> rsa_sign(std::string_view signing_input) {
  struct BioDeleter { void operator()(BIO* b) const { BIO_free(b); } };
  struct PkeyDeleter { void operator()(EVP_PKEY* k) const { EVP_PKEY_free(k); } };
  struct MdCtxDeleter { void operator()(EVP_MD_CTX* c) const { EVP_MD_CTX_free(c); } };
  using BioPtr = std::unique_ptr<BIO, BioDeleter>;
  using PkeyPtr = std::unique_ptr<EVP_PKEY, PkeyDeleter>;
  using MdCtxPtr = std::unique_ptr<EVP_MD_CTX, MdCtxDeleter>;

  const BioPtr bio(BIO_new_mem_buf(kTestPrivateKeyPem, -1));
  if (!bio) throw std::runtime_error("test issuer: private key BIO failed");
  const PkeyPtr key(PEM_read_bio_PrivateKey(bio.get(), nullptr, nullptr, nullptr));
  if (!key) throw std::runtime_error("test issuer: embedded private key did not parse");
  const MdCtxPtr ctx(EVP_MD_CTX_new());
  if (!ctx) throw std::runtime_error("test issuer: EVP_MD_CTX_new failed");
  if (EVP_DigestSignInit(ctx.get(), nullptr, EVP_sha256(), nullptr, key.get()) != 1)
    throw std::runtime_error("test issuer: EVP_DigestSignInit failed");
  std::size_t len = 0;
  if (EVP_DigestSign(ctx.get(), nullptr, &len,
                     reinterpret_cast<const std::uint8_t*>(signing_input.data()), signing_input.size()) != 1)
    throw std::runtime_error("test issuer: EVP_DigestSign (size) failed");
  std::vector<std::uint8_t> sig(len);
  if (EVP_DigestSign(ctx.get(), sig.data(), &len,
                     reinterpret_cast<const std::uint8_t*>(signing_input.data()), signing_input.size()) != 1)
    throw std::runtime_error("test issuer: EVP_DigestSign failed");
  sig.resize(len);
  return sig;
}

// A real-RS256 token: identical shape to make_token, signed with the
// embedded test keypair.
[[nodiscard]] inline std::string make_rsa_token(const std::string& sub, const std::string& project = kTestProject,
                                                std::int64_t iat = kTestNow - 60,
                                                std::int64_t exp = kTestNow + 3600,
                                                std::string_view kid = kTestKid) {
  const std::string header = "{\"alg\":\"RS256\",\"kid\":\"" + std::string(kid) + "\"}";
  const std::string payload = claims(iat, exp, project, sub);
  const std::string signing_input = base64url_encode(header) + "." + base64url_encode(payload);
  const auto sig = rsa_sign(signing_input);
  return signing_input + "." + base64url_encode(std::string(sig.begin(), sig.end()));
}

// The metadata document the e2e hands the spawned host via --firebase-certs:
// the same JSON shape Google's endpoint serves, kid -> PEM.
[[nodiscard]] inline std::string test_certs_json() {
  std::string pem(kTestPublicKeyPem);
  std::string escaped;
  for (const char c : pem) {
    if (c == '\n') escaped += "\\n";
    else if (c == '"') escaped += "\\\"";
    else escaped.push_back(c);
  }
  return "{\"" + std::string(kTestKid) + "\":\"" + escaped + "\"}";
}

#endif // POKO_WITH_OPENSSL

} // namespace poko::test_tokens

#endif
