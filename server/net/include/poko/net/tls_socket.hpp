// P1 TLS: the client-side TLS transport. Same operation set the WS layer
// already uses on TcpSocket — connect, write_all, read_some, wait_readable,
// is_open, close — so SessionClient can sit on either pipe unchanged.
//
// Backends, chosen at compile time:
//   Windows            Schannel (secur32 + crypt32) — zero external deps.
//   POKO_WITH_OPENSSL  OpenSSL (opt-in CMake option, default OFF) for Linux.
//   otherwise          a stub whose connect() refuses with a clear error.
//
// Certificate chain and hostname validation is mandatory on every backend:
// Schannel runs CertGetCertificateChain + CERT_CHAIN_POLICY_SSL against the
// connect-time host name; OpenSSL pins SSL_set1_host and requires
// X509_V_OK. There is deliberately no insecure-skip option.
#ifndef POKO_NET_TLS_SOCKET_HPP
#define POKO_NET_TLS_SOCKET_HPP

#include "poko/net/tcp_socket.hpp"

#include <cstdint>
#include <memory>
#include <string>

namespace poko::net {

class TlsSocket {
public:
  TlsSocket() = default;
  ~TlsSocket() { close(); }
  TlsSocket(const TlsSocket&) = delete;
  TlsSocket& operator=(const TlsSocket&) = delete;

  // TCP-connects to `host`:`port` and completes the TLS handshake, both
  // bounded by `timeout_ms`. Throws on any transport failure and on a
  // certificate that does not validate for `host`.
  void connect(const std::string& host, std::uint16_t port, int timeout_ms = 5000);

  // Readable within `timeout_ms`: 1 ready, 0 timed out, -1 fault.
  int wait_readable(int timeout_ms) const;

  // One decrypted read. `bytes > 0` carries data; `closed` is the peer
  // hanging up cleanly; `would_block` is "nothing yet"; `error` is a fault.
  SocketRead read_some(std::uint8_t* buf, std::size_t cap);

  // Blocks until every byte is handed to the TLS layer (bounded by
  // `timeout_ms` per stall). Throws on a real fault or a dead peer.
  void write_all(const std::uint8_t* data, std::size_t len, int timeout_ms = 2000);

  [[nodiscard]] bool is_open() const;

  void close();

  // Opaque connection state, defined out-of-class by the selected backend
  // (tls_schannel.hpp / tls_openssl.hpp / tls_stub.hpp) and by its helper
  // functions, so the declaration must be reachable from namespace scope.
  struct State;

private:
  std::unique_ptr<State> state_;
};

} // namespace poko::net

#if defined(_WIN32)
#include "poko/net/tls_schannel.hpp"
#elif defined(POKO_WITH_OPENSSL)
#include "poko/net/tls_openssl.hpp"
#else
#include "poko/net/tls_stub.hpp"
#endif

#endif
