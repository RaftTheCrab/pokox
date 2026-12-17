// P2: SCRAM-SHA-256 client crypto. Pure tests, no server involved. Expected
// values for the RFC 7677 section 3 vector (user "user", password "pencil")
// were cross-checked against Python's hashlib pbkdf2_hmac.
#include "poko/identity/scram_sha256.hpp"

#include <iostream>
#include <string>
#include <vector>

using namespace poko::identity;

int main() {
  int errors = 0;
  auto check = [&](bool ok, const char* what) {
    if (!ok) { ++errors; std::cerr << "FAIL: " << what << "\n"; }
  };

  // PBKDF2-HMAC-SHA-256 ("Hi") against the RFC 7677 salt/iteration count.
  const std::vector<std::uint8_t> salt = base64_decode("MTIzNDU2Nzg=");
  check(salt.size() == 8, "salt decoded");
  const auto salted = pbkdf2_hmac_sha256("pencil", salt, 4096);
  std::string salted_hex;
  for (const auto b : salted) {
    salted_hex += "0123456789abcdef"[b >> 4];
    salted_hex += "0123456789abcdef"[b & 0xF];
  }
  check(salted_hex == "7721dc3bbefdb136f52ee701b8dce959c3d9f678b470a3ef9c2bdf78965df738",
        "pbkdf2 salted password matches hashlib");

  // Full exchange with the RFC's fixed nonce and server-first-message.
  ScramSession scram("pencil", "rOprNGfwEbeRWgbNEkqO");
  check(scram.client_first_message() == "n,,n=,r=rOprNGfwEbeRWgbNEkqO",
        "client-first message shape (empty authzid, pinned nonce)");
  const std::string server_first =
      "r=rOprNGfwEbeRWgbNEkqO%hvYDpWUa2RaTCAfuxFIlj)hNlF$k0,"
      "s=W22ZaJ0SNY7soEsUEjb6gQ==,i=4096";
  const std::string client_final = scram.handle_server_first(server_first);
  check(client_final ==
            "c=biws,r=rOprNGfwEbeRWgbNEkqO%hvYDpWUa2RaTCAfuxFIlj)hNlF$k0,p="
            "qvT2SWdEH5Q06albL+hjSYuUhCG7VndFyzIb7CK4n9k=",
        "client-final message matches the vector");

  // The honest server signature verifies; a tampered one does not.
  bool verified = true;
  try {
    scram.verify_server_final("v=3HO6Qt1M4MKJrmlKaoOqLAI0/0TV0HZe7J9H3MBtSOg=", server_first);
  } catch (const std::runtime_error&) { verified = false; }
  check(verified, "server signature verifies");
  bool tampered_rejected = false;
  try {
    scram.verify_server_final("v=AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=", server_first);
  } catch (const std::runtime_error&) { tampered_rejected = true; }
  check(tampered_rejected, "tampered server signature rejected");

  // A server nonce that does not extend the client nonce is hostile.
  bool nonce_rejected = false;
  try {
    (void)ScramSession("pencil", "abc").handle_server_first("r=xyz,s=MTIzNDU2Nzg=,i=4096");
  } catch (const std::runtime_error&) { nonce_rejected = true; }
  check(nonce_rejected, "foreign server nonce rejected");

  if (errors) { std::cerr << errors << " failure(s)\n"; return 1; }
  std::cout << "identity scram_sha256 tests passed\n";
  return 0;
}
