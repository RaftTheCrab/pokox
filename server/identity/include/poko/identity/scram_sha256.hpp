// P2: SCRAM-SHA-256 client authentication (RFC 5802/7677), the auth method
// Aiven and modern Postgres servers require. Builds on NET-03's in-tree
// SHA-256 and HMAC (poko/net/frame.hpp) plus the PBKDF2 "Hi" function, so the
// identity module stays dependency-free. Channel binding is "n,," (none):
// transport security is enforced at the connection layer, which requires TLS
// unless the operator explicitly opted out with sslmode=disable.
#ifndef POKO_IDENTITY_SCRAM_SHA256_HPP
#define POKO_IDENTITY_SCRAM_SHA256_HPP

#include "poko/net/frame.hpp"
#include "poko/net/ws_handshake.hpp" // base64_encode

#include <cstdint>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>
namespace poko::identity {

// PBKDF2-HMAC-SHA-256 (RFC 8018), unrolled for the SCRAM single-block case:
// dk = U1 ^ U2 ^ ... ^ Uc over salt || INT(1).
inline std::vector<std::uint8_t> pbkdf2_hmac_sha256(const std::string& password,
                                                    const std::vector<std::uint8_t>& salt,
                                                    int iterations) {
  if (iterations < 1) throw std::invalid_argument("pbkdf2: iterations must be >= 1");
  const std::vector<std::uint8_t> pass(password.begin(), password.end());
  std::vector<std::uint8_t> block(salt);
  block.push_back(0);
  block.push_back(0);
  block.push_back(0);
  block.push_back(1); // INT(1), big-endian — first and only block

  auto u = poko::net::hmac_sha256(pass, block.data(), block.size());
  std::vector<std::uint8_t> acc = u;
  for (int i = 1; i < iterations; ++i) {
    u = poko::net::hmac_sha256(pass, u.data(), u.size());
    for (std::size_t j = 0; j < acc.size(); ++j) acc[j] ^= u[j];
  }
  return acc;
}

// Standard base64 decode (RFC 4648, padded). ws_handshake.hpp only encodes.
inline std::vector<std::uint8_t> base64_decode(const std::string& in) {
  auto val = [](char c) -> int {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
  };
  std::vector<std::uint8_t> out;
  int buffer = 0;
  int bits = 0;
  for (const char c : in) {
    if (c == '=') break;
    const int v = val(c);
    if (v < 0) throw std::runtime_error("scram: invalid base64");
    buffer = (buffer << 6) | v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out.push_back(static_cast<std::uint8_t>((buffer >> bits) & 0xFF));
    }
  }
  return out;
}

// One SCRAM exchange. The nonce may be pinned (tests); otherwise it is random
// per exchange. Methods throw std::runtime_error on a malformed or hostile
// server message — the caller maps that to a failed sign-in.
class ScramSession {
 public:
  explicit ScramSession(std::string password, std::string nonce = "")
      : password_(std::move(password)), client_nonce_(std::move(nonce)) {
    if (client_nonce_.empty()) {
      std::random_device rd;
      static constexpr char kHex[] = "0123456789abcdef";
      for (int i = 0; i < 24; ++i) client_nonce_.push_back(kHex[rd() & 0xF]);
    }
    client_first_bare_ = "n=,r=" + client_nonce_;
    client_first_message_ = "n,," + client_first_bare_;
  }

  [[nodiscard]] const std::string& client_first_message() const noexcept {
    return client_first_message_;
  }
  [[nodiscard]] const std::string& client_first_bare() const noexcept {
    return client_first_bare_;
  }

  // Consumes the server-first-message, returns the client-final-message.
  [[nodiscard]] std::string handle_server_first(const std::string& server_first) const {
    const std::string server_nonce = scram_attr(server_first, 'r');
    const std::string salt_b64 = scram_attr(server_first, 's');
    const std::string iterations = scram_attr(server_first, 'i');
    if (server_nonce.rfind(client_nonce_, 0) != 0 || server_nonce.size() <= client_nonce_.size())
      throw std::runtime_error("scram: server nonce does not extend the client nonce");

    const auto salt = base64_decode(salt_b64);
    const int iters = std::stoi(iterations);
    const auto salted = pbkdf2_hmac_sha256(password_, salt, iters);
    const auto client_key = poko::net::hmac_sha256(salted, reinterpret_cast<const std::uint8_t*>("Client Key"), 10);
    const auto stored_key = sha256_digest(client_key);
    // RFC 5802: the auth message ends at the client-final message WITHOUT the proof:
    // "c=biws,r=<nonce>" - appending ",p=" hashes the wrong string and every real
    // server rejects the proof with 28P01.
    const std::string without_proof = "c=biws,r=" + server_nonce;
    const std::string client_final_without_proof = without_proof + ",p=";
    const std::string auth_message =
        client_first_bare_ + "," + server_first + "," + without_proof;
    const auto client_sig =
        poko::net::hmac_sha256(stored_key, reinterpret_cast<const std::uint8_t*>(auth_message.data()),
                    auth_message.size());
    std::vector<std::uint8_t> proof(client_key.size());
    for (std::size_t i = 0; i < proof.size(); ++i) proof[i] = client_key[i] ^ client_sig[i];
    return client_final_without_proof + poko::net::base64_encode(proof.data(), proof.size());
  }

  // Verifies the server-final-message ("v=...") against the exchange.
  void verify_server_final(const std::string& server_final, const std::string& server_first) const {
    const std::string sig_b64 = scram_attr(server_final, 'v');
    const auto client_key =
        poko::net::hmac_sha256(pbkdf2_hmac_sha256(password_, base64_decode(scram_attr(server_first, 's')),
                                       std::stoi(scram_attr(server_first, 'i'))),
                    reinterpret_cast<const std::uint8_t*>("Client Key"), 10);
    const auto stored_key = sha256_digest(client_key);
    const std::string server_nonce = scram_attr(server_first, 'r');
    const std::string auth_message = client_first_bare_ + "," + server_first +
                                     ",c=biws,r=" + server_nonce; // no ",p=" (RFC 5802)
    const auto server_key = poko::net::hmac_sha256(
        pbkdf2_hmac_sha256(password_, base64_decode(scram_attr(server_first, 's')),
                           std::stoi(scram_attr(server_first, 'i'))),
        reinterpret_cast<const std::uint8_t*>("Server Key"), 10);
    const auto expected = poko::net::hmac_sha256(server_key,
                                      reinterpret_cast<const std::uint8_t*>(auth_message.data()),
                                      auth_message.size());
    if (base64_decode(sig_b64) != expected)
      throw std::runtime_error("scram: server signature mismatch");
  }

 private:
  static std::string scram_attr(const std::string& message, char attr) {
    // RFC 5802: attributes are comma-separated "x=value" pairs.
    std::size_t i = 0;
    while (i < message.size()) {
      const std::size_t comma = message.find(',', i);
      const std::string part =
          message.substr(i, comma == std::string::npos ? std::string::npos : comma - i);
      if (part.size() >= 2 && part[0] == attr && part[1] == '=') return part.substr(2);
      if (comma == std::string::npos) break;
      i = comma + 1;
    }
    throw std::runtime_error(std::string("scram: missing attribute '") + attr + "'");
  }

  static std::vector<std::uint8_t> sha256_digest(const std::vector<std::uint8_t>& data) {
    return poko::net::Sha256::digest(data.data(), data.size());
  }

  std::string password_;
  std::string client_nonce_;
  std::string client_first_bare_;
  std::string client_first_message_;
};

} // namespace poko::identity

#endif
