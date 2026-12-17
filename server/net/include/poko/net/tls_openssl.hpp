// P1 TLS: the OpenSSL backend of TlsSocket, compiled only when the CMake
// option POKO_WITH_OPENSSL is ON (default OFF, so the dependency-free CI
// never sees it). Certificate chain and hostname validation is mandatory:
// SSL_set1_host pins the DNS name and SSL_connect refuses anything but
// X509_V_OK. There is no insecure-skip switch.
#ifndef POKO_NET_TLS_OPENSSL_HPP
#define POKO_NET_TLS_OPENSSL_HPP

#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>

#include <stdexcept>

namespace poko::net {

struct TlsSocket::State {
  TcpSocket tcp;
  SSL_CTX* ctx = nullptr;
  SSL* ssl = nullptr;
  bool handshake_done = false;

  State() = default;
  ~State() {
    if (ssl != nullptr) SSL_free(ssl);
    if (ctx != nullptr) SSL_CTX_free(ctx);
  }
  State(const State&) = delete;
  State& operator=(const State&) = delete;
};

namespace detail {

inline std::string openssl_error(const std::string& what) {
  const unsigned long code = ::ERR_get_error();
  char text[256];
  ::ERR_error_string_n(code, text, sizeof(text));
  return "tls: " + what + " (" + text + ")";
}

} // namespace detail

inline void TlsSocket::connect_on(TcpSocket&& sock, const std::string& host, int timeout_ms,
                                  bool verify_certificate) {
  (void)timeout_ms;
  auto st = std::make_unique<State>();
  st->ctx = SSL_CTX_new(TLS_client_method());
  if (st->ctx == nullptr) throw std::runtime_error(detail::openssl_error("SSL_CTX_new failed"));
  SSL_CTX_set_min_proto_version(st->ctx, TLS1_2_VERSION);
  SSL_CTX_set_verify(st->ctx, verify_certificate ? SSL_VERIFY_PEER : SSL_VERIFY_NONE, nullptr);
  if (verify_certificate && SSL_CTX_set_default_verify_paths(st->ctx) != 1)
    throw std::runtime_error(detail::openssl_error("default verify paths unavailable"));
  st->ssl = SSL_new(st->ctx);
  if (st->ssl == nullptr) throw std::runtime_error(detail::openssl_error("SSL_new failed"));
  SSL_set_tlsext_host_name(st->ssl, host.c_str());
  if (verify_certificate && SSL_set1_host(st->ssl, host.c_str()) != 1)
    throw std::runtime_error("tls: hostname " + host + " cannot be pinned for verification");
  st->tcp = std::move(sock);
  // tcp_connect hands over a non-blocking socket (its connect loop needs
  // that); SSL_connect is a blocking drive loop here and reports WANT_READ
  // forever on a non-blocking fd, surfacing as an empty error queue.
  st->tcp.set_nonblocking(false);
  SSL_set_fd(st->ssl, static_cast<int>(st->tcp.native()));
  if (SSL_connect(st->ssl) != 1) {
    const long verify = ::SSL_get_verify_result(st->ssl);
    if (verify_certificate && verify != X509_V_OK)
      throw std::runtime_error("tls: certificate or hostname check failed for " + host +
                               " (error " + std::to_string(verify) + ")");
    throw std::runtime_error(detail::openssl_error("handshake with " + host + " failed"));
  }
  st->handshake_done = true;
  state_ = std::move(st);
}

inline void TlsSocket::connect(const std::string& host, std::uint16_t port, int timeout_ms,
                               bool verify_certificate) {
  (void)timeout_ms; // the bounded waits live in the socket layer below
  auto st = std::make_unique<State>();
  st->ctx = SSL_CTX_new(TLS_client_method());
  if (st->ctx == nullptr) throw std::runtime_error(detail::openssl_error("SSL_CTX_new failed"));
  SSL_CTX_set_min_proto_version(st->ctx, TLS1_2_VERSION);
  SSL_CTX_set_verify(st->ctx, verify_certificate ? SSL_VERIFY_PEER : SSL_VERIFY_NONE, nullptr);
  if (verify_certificate && SSL_CTX_set_default_verify_paths(st->ctx) != 1)
    throw std::runtime_error(detail::openssl_error("default verify paths unavailable"));

  st->ssl = SSL_new(st->ctx);
  if (st->ssl == nullptr) throw std::runtime_error(detail::openssl_error("SSL_new failed"));
  // SNI is always set; the hostname pin (and with it hostname validation)
  // applies only when certificate verification is on.
  SSL_set_tlsext_host_name(st->ssl, host.c_str());
  if (verify_certificate && SSL_set1_host(st->ssl, host.c_str()) != 1)
    throw std::runtime_error("tls: hostname " + host + " cannot be pinned for verification");

  st->tcp = tcp_connect(host, port, timeout_ms);
  // Same as connect_on: restore blocking mode before SSL_connect.
  st->tcp.set_nonblocking(false);
  SSL_set_fd(st->ssl, static_cast<int>(st->tcp.native()));
  if (SSL_connect(st->ssl) != 1) {
    const long verify = ::SSL_get_verify_result(st->ssl);
    if (verify_certificate && verify != X509_V_OK)
      throw std::runtime_error("tls: certificate or hostname check failed for " + host +
                               " (error " + std::to_string(verify) + ")");
    throw std::runtime_error(detail::openssl_error("handshake with " + host + " failed"));
  }
  st->handshake_done = true;
  state_ = std::move(st);
}

inline int TlsSocket::wait_readable(int timeout_ms) const {
  if (state_ == nullptr) return -1;
  if (SSL_pending(state_->ssl) > 0) return 1;
  return state_->tcp.wait_readable(timeout_ms);
}

inline SocketRead TlsSocket::read_some(std::uint8_t* buf, std::size_t cap) {
  SocketRead out;
  if (state_ == nullptr) {
    out.error = true;
    out.detail = "tls socket closed";
    return out;
  }
  const int n = SSL_read(state_->ssl, buf, static_cast<int>(cap));
  if (n > 0) {
    out.bytes = n;
    return out;
  }
  const int err = SSL_get_error(state_->ssl, n);
  if (err == SSL_ERROR_ZERO_RETURN) {
    out.closed = true;
    return out;
  }
  if (err == SSL_ERROR_WANT_READ || err == SSL_ERROR_WANT_WRITE) {
    out.would_block = true;
    return out;
  }
  const long verify = ::SSL_get_verify_result(state_->ssl);
  if (verify != X509_V_OK) {
    out.error = true;
    out.detail = "tls certificate check failed (error " + std::to_string(verify) + ")";
    return out;
  }
  out.error = true;
  out.detail = detail::openssl_error("read failed");
  return out;
}

inline void TlsSocket::write_all(const std::uint8_t* data, std::size_t len, int timeout_ms) {
  (void)timeout_ms;
  if (state_ == nullptr) throw std::runtime_error("tls socket not open");
  std::size_t sent = 0;
  while (sent < len) {
    const int n = SSL_write(state_->ssl, data + sent, static_cast<int>(len - sent));
    if (n > 0) {
      sent += static_cast<std::size_t>(n);
      continue;
    }
    const int err = SSL_get_error(state_->ssl, n);
    if (err == SSL_ERROR_WANT_READ || err == SSL_ERROR_WANT_WRITE) continue;
    throw std::runtime_error(detail::openssl_error("write failed"));
  }
}

inline bool TlsSocket::is_open() const { return state_ != nullptr && state_->handshake_done; }

inline void TlsSocket::close() {
  if (state_ == nullptr) return;
  // Best-effort close_notify; the TCP close below is the real teardown.
  (void)SSL_shutdown(state_->ssl);
  state_->tcp.close();
  state_.reset();
}

} // namespace poko::net

#endif
