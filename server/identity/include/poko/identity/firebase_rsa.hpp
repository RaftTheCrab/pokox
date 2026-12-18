// OD-1 D1: the OpenSSL-backed RsaVerify that HostServer wires into
// identity::FirebaseTokenVerifier, plus Google's public-key metadata source
// with the portal's cache semantics (frontend/src/lib/server/firebase-verify.ts).
//
// Firebase ID tokens are RS256 compact JWS. Verifying one needs the public
// key named by the header's kid; Google publishes kid -> X.509 certificate
// at the /robot/v1 metadata endpoint (the /robots/ variant 404s - see the
// portal verifier and CHANGELOG a6f2a911). The host's semantics mirror the
// portal exactly:
//
//   - a fetched key set is cached for one hour (Google's suggested max-age),
//   - an unknown kid inside the window forces exactly one un-cached refetch
//     (Google rotated its keys),
//   - an unreachable Google or an unknown kid after refetch rejects the
//     signature - fail closed, never a fallback to unverified identity.
//
// The whole header is only meaningful with OpenSSL linked (POKO_WITH_OPENSSL);
// including it without the macro is a compile error rather than a link-time
// surprise. Crypto details:
//
//   - X.509 certificates are parsed natively (PEM_read_bio_X509 ->
//     X509_get_pubkey); bare "BEGIN PUBLIC KEY" PEMs (SPKI) are accepted
//     too, which is what the test issuer supplies - the same one-import-path
//     concession the portal verifier makes.
//   - The signature check is RSASSA-PKCS1-v1_5 over SHA-256: for an RSA key
//     that is exactly EVP_DigestVerify's default, so the signing input
//     (header.payload) is verified in one shot without pre-hashing.
#ifndef POKO_IDENTITY_FIREBASE_RSA_HPP
#define POKO_IDENTITY_FIREBASE_RSA_HPP

#ifndef POKO_WITH_OPENSSL
#error "firebase_rsa.hpp needs OpenSSL: configure with -DPOKO_WITH_OPENSSL=ON"
#endif

#include "poko/identity/worker_auth.hpp" // base64url_decode, FirebaseTokenVerifier

#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>

#include "poko/net/tls_socket.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace poko::identity {

// Google's Secure Token service publishes its rotating signing keys here:
// one JSON object mapping kid -> PEM X.509 certificate.
inline constexpr const char* kGoogleCertsHost = "www.googleapis.com";
inline constexpr const char* kGoogleCertsPath =
    "/robot/v1/metadata/x509/securetoken@system.gserviceaccount.com";

// kid -> PEM ("-----BEGIN CERTIFICATE-----" or bare "-----BEGIN PUBLIC KEY-----").
using CertMap = std::map<std::string, std::string>;

// Injectable fetch of the metadata document. false on any failure (network,
// status, parse) - the cache then keeps or reports no keys and every lookup
// fails closed.
using CertFetcher = std::function<bool(CertMap& out)>;

// Unix seconds; supplied by the caller like every other time in the platform.
using UnixClock = std::function<std::int64_t()>;

// Google's suggested one-hour max-age for the metadata document.
inline constexpr std::int64_t kCertCacheSeconds = 60 * 60;

class GoogleCertCache {
public:
  GoogleCertCache(CertFetcher fetch, UnixClock now)
      : fetch_(std::move(fetch)), now_(std::move(now)) {}

  // The PEM for kid, or nullptr. Cache hits inside the one-hour window are
  // free; an expired window or an unknown kid refetches exactly once, so a
  // key rotation costs one extra fetch per unknown kid and nothing else.
  [[nodiscard]] const std::string* lookup(const std::string& kid) {
    if (valid()) {
      const auto it = certs_.find(kid);
      if (it != certs_.end()) return &it->second;
    }
    if (!refetch()) return nullptr;
    const auto it = certs_.find(kid);
    return it == certs_.end() ? nullptr : &it->second;
  }

  [[nodiscard]] bool valid() const { return now_ && now_() < expires_at_; }

private:
  bool refetch() {
    CertMap fresh;
    if (!fetch_ || !fetch_(fresh) || fresh.empty()) return false;
    certs_ = std::move(fresh);
    expires_at_ = (now_ ? now_() : 0) + kCertCacheSeconds;
    return true;
  }

  CertFetcher fetch_;
  UnixClock now_;
  CertMap certs_;
  std::int64_t expires_at_ = 0; // unix seconds of the first expired lookups
};

// The kid lives in the token's header, which the signing input starts with.
// FirebaseTokenVerifier's RsaVerify callable does not carry it, so the host's
// implementation decodes the header itself - the same bytes the verifier
// already required to say alg RS256 with a kid.
[[nodiscard]] inline std::string kid_from_signing_input(std::string_view signing_input) {
  const std::size_t dot = signing_input.find('.');
  if (dot == std::string_view::npos) return {};
  std::vector<std::uint8_t> header;
  if (!base64url_decode(signing_input.substr(0, dot), header)) return {};
  const std::string json(header.begin(), header.end());
  const std::size_t p = json.find("\"kid\":\"");
  if (p == std::string::npos) return {};
  const std::size_t end = json.find('"', p + 7);
  if (end == std::string::npos) return {};
  return json.substr(p + 7, end - (p + 7));
}

// Strict reader for the metadata document: {"<kid>":"<PEM with \n escapes>",
// ...}. Any deviation is a parse failure - a malformed document fails closed
// instead of trusting a subset of Google's keys.
[[nodiscard]] inline bool parse_cert_map_json(std::string_view text, CertMap& out) {
  std::size_t i = 0;
  auto ws = [&] { while (i < text.size() && (text[i] == ' ' || text[i] == '\n' || text[i] == '\r' || text[i] == '\t')) ++i; };
  // Reads one JSON string with the escapes PEM values actually use; an
  // unsupported escape (\u...) is a parse failure, not a guess.
  auto string_at = [&](std::string& value) -> bool {
    if (i >= text.size() || text[i] != '"') return false;
    ++i;
    value.clear();
    while (i < text.size() && text[i] != '"') {
      if (text[i] == '\\') {
        if (i + 1 >= text.size()) return false;
        const char esc = text[++i];
        switch (esc) {
          case '"': value.push_back('"'); break;
          case '\\': value.push_back('\\'); break;
          case '/': value.push_back('/'); break;
          case 'n': value.push_back('\n'); break;
          case 't': value.push_back('\t'); break;
          case 'r': value.push_back('\r'); break;
          case 'b': value.push_back('\b'); break;
          case 'f': value.push_back('\f'); break;
          default: return false; // \uXXXX and friends: reject
        }
        ++i;
      } else {
        value.push_back(text[i++]);
      }
    }
    if (i >= text.size()) return false;
    ++i; // closing quote
    return true;
  };

  ws();
  if (i >= text.size() || text[i++] != '{') return false;
  ws();
  if (i < text.size() && text[i] == '}') return true; // empty map: useless, but well-formed
  for (;;) {
    ws();
    std::string kid;
    std::string pem;
    if (!string_at(kid)) return false;
    ws();
    if (i >= text.size() || text[i++] != ':') return false;
    ws();
    if (!string_at(pem)) return false;
    if (!out.emplace(std::move(kid), std::move(pem)).second) return false; // duplicate kid
    ws();
    if (i < text.size() && text[i] == ',') { ++i; continue; }
    if (i < text.size() && text[i] == '}') { ++i; break; }
    return false;
  }
  ws();
  return i == text.size();
}

struct BioDeleter { void operator()(BIO* b) const { BIO_free(b); } };
struct X509Deleter { void operator()(X509* c) const { X509_free(c); } };
struct PkeyDeleter { void operator()(EVP_PKEY* k) const { EVP_PKEY_free(k); } };
struct MdCtxDeleter { void operator()(EVP_MD_CTX* c) const { EVP_MD_CTX_free(c); } };
using BioPtr = std::unique_ptr<BIO, BioDeleter>;
using X509Ptr = std::unique_ptr<X509, X509Deleter>;
using PkeyPtr = std::unique_ptr<EVP_PKEY, PkeyDeleter>;
using MdCtxPtr = std::unique_ptr<EVP_MD_CTX, MdCtxDeleter>;

// The RsaVerify implementation HostServer's config wires in: resolve the
// header's kid against the cached key set, then verify RSASSA-PKCS1-v1_5
// over SHA-256 (EVP_DigestVerify's default for an RSA key) against the
// signing input. Every failure mode - unknown kid, unreachable Google,
// unparseable PEM, wrong signature - returns false, which the verifier
// reports as bad_signature and the host answers with a generic ERR.
class OpenSslRsaVerify {
public:
  OpenSslRsaVerify(CertFetcher fetch, UnixClock now)
      : cache_(std::move(fetch), std::move(now)) {}

  // Non-const: an unknown kid or an expired window mutates the cache.
  bool operator()(std::string_view signing_input, const std::vector<std::uint8_t>& signature) {
    const std::string kid = kid_from_signing_input(signing_input);
    if (kid.empty()) return false;
    const std::string* pem = cache_.lookup(kid);
    if (!pem) return false;
    return verify_with_pem(*pem, signing_input, signature);
  }

private:
  [[nodiscard]] static bool verify_with_pem(const std::string& pem, std::string_view signing_input,
                                            const std::vector<std::uint8_t>& signature) {
    const BioPtr bio(BIO_new_mem_buf(pem.data(), static_cast<int>(pem.size())));
    if (!bio) return false;
    PkeyPtr key;
    if (pem.find("BEGIN CERTIFICATE") != std::string::npos) {
      const X509Ptr cert(PEM_read_bio_X509(bio.get(), nullptr, nullptr, nullptr));
      if (!cert) return false;
      key.reset(X509_get_pubkey(cert.get())); // SSL-style: new reference on success
    } else {
      key.reset(PEM_read_bio_PUBKEY(bio.get(), nullptr, nullptr, nullptr));
    }
    if (!key) return false;
    const MdCtxPtr ctx(EVP_MD_CTX_new());
    if (!ctx) return false;
    if (EVP_DigestVerifyInit(ctx.get(), nullptr, EVP_sha256(), nullptr, key.get()) != 1) return false;
    return EVP_DigestVerify(ctx.get(), signature.data(), signature.size(),
                            reinterpret_cast<const std::uint8_t*>(signing_input.data()),
                            signing_input.size()) == 1;
  }

  GoogleCertCache cache_;
};

// The real fetcher: one HTTPS GET of the metadata document over the host's
// own TLS transport (certificate verification on, like every other
// connection this process makes). Reads to EOF (Connection: close) and
// decodes chunked or Content-Length bodies. Any failure is false; the cache
// stays without keys and verification fails closed.
[[nodiscard]] inline bool fetch_google_certs_https(CertMap& out) {
  try {
    net::TlsSocket sock;
    sock.connect(kGoogleCertsHost, 443, /*timeout_ms=*/5000, /*verify_certificate=*/true);
    const std::string req = std::string("GET ") + kGoogleCertsPath +
                            " HTTP/1.1\r\nHost: " + kGoogleCertsHost +
                            "\r\nUser-Agent: pokox-host\r\nConnection: close\r\n\r\n";
    sock.write_all(reinterpret_cast<const std::uint8_t*>(req.data()), req.size(), 5000);

    std::string response;
    std::uint8_t buf[4096];
    for (;;) {
      if (sock.wait_readable(5000) <= 0) break; // timeout or fault: stop with what we have
      const auto r = sock.read_some(buf, sizeof(buf));
      if (r.bytes > 0) response.append(reinterpret_cast<const char*>(buf), static_cast<std::size_t>(r.bytes));
      if (r.closed || r.error) break;
      if (response.size() > 4 * 1024 * 1024) return false; // metadata is ~tens of KB; never trust more
    }

    const std::size_t body_at = response.find("\r\n\r\n");
    if (body_at == std::string::npos) return false;
    const std::string head = response.substr(0, body_at);
    if (head.rfind("HTTP/1.", 0) != 0 || head.find(" 200 ") == std::string::npos) return false;

    std::string body = response.substr(body_at + 4);
    // Chunked transfer (no Content-Length when Connection: close): decode it.
    if (head.find("ransfer-encoding: chunked") != std::string::npos ||
        head.find("ransfer-encoding:chunked") != std::string::npos) {
      std::string decoded;
      std::size_t p = 0;
      for (;;) {
        const std::size_t line_end = body.find("\r\n", p);
        if (line_end == std::string::npos) return false;
        const std::size_t chunk = std::stoul(body.substr(p, line_end - p), nullptr, 16);
        if (chunk == 0) break;
        if (line_end + 2 + chunk + 2 > body.size()) return false;
        decoded.append(body, line_end + 2, chunk);
        p = line_end + 2 + chunk + 2;
      }
      body = std::move(decoded);
    }
    return parse_cert_map_json(body, out);
  } catch (const std::exception&) {
    return false;
  }
}

} // namespace poko::identity

#endif
