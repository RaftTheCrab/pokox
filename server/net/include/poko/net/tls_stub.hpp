// P1 TLS: the no-TLS build of TlsSocket (non-Windows without
// POKO_WITH_OPENSSL). Every operation refuses; connect() carries the reason
// a caller can surface ("TLS unsupported on this build"), so a wss:// URL
// fails loudly instead of silently downgrading to plain ws://.
#ifndef POKO_NET_TLS_STUB_HPP
#define POKO_NET_TLS_STUB_HPP

#include <stdexcept>

namespace poko::net {

struct TlsSocket::State {};

inline void TlsSocket::connect(const std::string& host, std::uint16_t port, int timeout_ms,
                               bool verify_certificate) {
  (void)host;
  (void)port;
  (void)timeout_ms;
  (void)verify_certificate;
  throw std::runtime_error(
      "TLS unsupported on this build: wss:// needs POKO_WITH_OPENSSL=ON on this platform");
}

inline void TlsSocket::connect_on(TcpSocket&& sock, const std::string& host, int timeout_ms,
                                  bool verify_certificate) {
  (void)sock;
  (void)host;
  (void)timeout_ms;
  (void)verify_certificate;
  throw std::runtime_error(
      "TLS unsupported on this build: wss:// needs POKO_WITH_OPENSSL=ON on this platform");
}

inline int TlsSocket::wait_readable(int) const { return -1; }

inline SocketRead TlsSocket::read_some(std::uint8_t*, std::size_t) {
  SocketRead out;
  out.error = true;
  out.detail = "tls unsupported on this build";
  return out;
}

inline void TlsSocket::write_all(const std::uint8_t*, std::size_t, int) {
  throw std::runtime_error("TLS unsupported on this build");
}

inline bool TlsSocket::is_open() const { return false; }

inline void TlsSocket::close() { state_.reset(); }

} // namespace poko::net

#endif
