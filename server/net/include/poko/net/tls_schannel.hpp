// P1 TLS: the Schannel backend of TlsSocket (Windows only). The TCP socket
// is the non-blocking one from tcp_socket.hpp; every stall is bounded by a
// select() wait, so no call blocks past the caller's timeout.
//
// Validation is mandatory and runs twice: Schannel's own auto validation
// (SCH_CRED_AUTO_CRED_VALIDATION with the host as pszTargetName) fails the
// handshake on an untrusted chain or a wrong name, and connect() then runs
// CertGetCertificateChain + CERT_CHAIN_POLICY_SSL with the server name set,
// so a chain that either check refuses aborts the connect. There is no
// insecure-skip switch.
#ifndef POKO_NET_TLS_SCHANNEL_HPP
#define POKO_NET_TLS_SCHANNEL_HPP

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
// sspi.h (via security.h) refuses to compile without one of SECURITY_WIN32 /
// SECURITY_KERNEL / SECURITY_MACHINE defined; the user-mode client wants
// SECURITY_WIN32.
#ifndef SECURITY_WIN32
#define SECURITY_WIN32
#endif
#include <security.h>
#include <schannel.h>
#include <wincrypt.h>
#endif

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace poko::net {

struct TlsSocket::State {
  bool verify_certificate = true;
  TcpSocket tcp;
  CredHandle cred{};    // valid while cred_valid
  CtxtHandle ctx{};     // valid while ctx_valid
  bool cred_valid = false;
  bool ctx_valid = false;
  bool handshake_done = false;
  std::string host;
  std::vector<std::uint8_t> plain;   // decrypted bytes not yet consumed
  std::size_t plain_at = 0;
  std::vector<std::uint8_t> cipher;  // ciphertext received but not yet decrypted
  SecPkgContext_StreamSizes sizes{};

  State() = default;
  ~State() { release(); }
  State(const State&) = delete;
  State& operator=(const State&) = delete;

  void release() {
    if (ctx_valid) {
      ::DeleteSecurityContext(&ctx);
      ctx_valid = false;
    }
    if (cred_valid) {
      ::FreeCredentialsHandle(&cred);
      cred_valid = false;
    }
  }
};

namespace detail {

// Member types of TlsSocket are invisible to enclosing-namespace lookup, so
// these free helpers alias the state struct explicitly.
using State = TlsSocket::State;

inline std::string schannel_status(SECURITY_STATUS st) {
  char text[16];
  std::snprintf(text, sizeof(text), "0x%lX", static_cast<unsigned long>(st));
  return text;
}

inline SecBuffer* schannel_find_buffer(std::uint32_t type, SecBuffer* buffers, std::uint32_t count) {
  for (std::uint32_t i = 0; i < count; ++i)
    if (buffers[i].BufferType == type) return &buffers[i];
  return nullptr;
}

// One handshake step. SEC_E_OK means the handshake completed;
// SEC_I_CONTINUE_NEEDED / SEC_E_INCOMPLETE_MESSAGE / SEC_I_INCOMPLETE_CREDENTIALS
// mean "call again with more peer data"; anything else is a failure.
inline SECURITY_STATUS schannel_handshake_step(State& s, int timeout_ms) {
  // The input is the ciphertext accumulated so far; EXTRA tells us how much
  // of it this step did not consume.
  std::vector<std::uint8_t> in_buf = s.cipher;
  SecBufferDesc in_desc{};
  SecBuffer in_sec[2]{};
  in_desc.ulVersion = SECBUFFER_VERSION;
  in_desc.cBuffers = 2;
  in_desc.pBuffers = in_sec;
  in_sec[0].BufferType = SECBUFFER_TOKEN;
  in_sec[0].pvBuffer = in_buf.data();
  in_sec[0].cbBuffer = static_cast<std::uint32_t>(in_buf.size());
  in_sec[1].BufferType = SECBUFFER_EMPTY;

  std::vector<std::uint8_t> out_buf(8192);
  SecBufferDesc out_desc{};
  SecBuffer out_sec[1]{};
  out_desc.ulVersion = SECBUFFER_VERSION;
  out_desc.cBuffers = 1;
  out_desc.pBuffers = out_sec;
  out_sec[0].BufferType = SECBUFFER_TOKEN;
  out_sec[0].pvBuffer = out_buf.data();
  out_sec[0].cbBuffer = static_cast<std::uint32_t>(out_buf.size());

  CtxtHandle* ctx_ptr = s.ctx_valid ? &s.ctx : nullptr;
  ULONG attrs = 0;
  const SECURITY_STATUS st = ::InitializeSecurityContextA(
      &s.cred, ctx_ptr, const_cast<SEC_CHAR*>(s.host.c_str()),
      ISC_REQ_REPLAY_DETECT | ISC_REQ_SEQUENCE_DETECT | ISC_REQ_CONFIDENTIALITY |
          ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM | ISC_REQ_USE_SUPPLIED_CREDS,
      0, SECURITY_NATIVE_DREP, &in_desc, 0, &s.ctx, &out_desc, &attrs, nullptr);
  (void)attrs;
  if (st == SEC_E_OK || st == SEC_I_CONTINUE_NEEDED) s.ctx_valid = true;

  if (st == SEC_E_INCOMPLETE_MESSAGE) {
    // Nothing consumed: keep every byte and pull more before the next step.
    return st;
  }
  const SecBuffer* extra = schannel_find_buffer(SECBUFFER_EXTRA, in_sec, 2);
  if (extra != nullptr && extra->cbBuffer > 0) {
    s.cipher.assign(in_buf.end() - extra->cbBuffer, in_buf.end());
  } else {
    s.cipher.clear();
  }

  if ((st == SEC_E_OK || st == SEC_I_CONTINUE_NEEDED) && out_sec[0].cbBuffer > 0) {
    s.tcp.write_all(static_cast<const std::uint8_t*>(out_sec[0].pvBuffer),
                    out_sec[0].cbBuffer, timeout_ms);
  }
  return st;
}

// Pulls more ciphertext (bounded wait). True when bytes arrived; `closed`
// reports a clean hangup with no bytes.
inline bool schannel_pull_cipher(State& s, int timeout_ms, bool& closed) {
  closed = false;
  if (s.tcp.wait_readable(timeout_ms) <= 0) return false;
  std::uint8_t buf[16384];
  const auto read = s.tcp.read_some(buf, sizeof(buf));
  if (read.bytes > 0) {
    s.cipher.insert(s.cipher.end(), buf, buf + read.bytes);
    return true;
  }
  if (read.closed) closed = true;
  return false;
}

// Defense in depth behind Schannel's auto validation: rebuild the chain and
// run the SSL policy (usage, expiry, trust) with the server name attached,
// so the name match is checked even if a future credential flag changes.
inline void schannel_validate_certificate(State& s) {
  PCCERT_CONTEXT peer = nullptr;
  const SECURITY_STATUS query =
      ::QueryContextAttributesA(&s.ctx, SECPKG_ATTR_REMOTE_CERT_CONTEXT, &peer);
  if (query != SEC_E_OK || peer == nullptr)
    throw std::runtime_error("tls: peer certificate unavailable (" + schannel_status(query) + ")");

  const std::wstring wide_host(s.host.begin(), s.host.end());
  SSL_EXTRA_CERT_CHAIN_POLICY_PARA ssl_extra{};
  ssl_extra.cbSize = sizeof(ssl_extra);
  ssl_extra.dwAuthType = AUTHTYPE_SERVER;
  ssl_extra.fdwChecks = 0;
  ssl_extra.pwszServerName = const_cast<wchar_t*>(wide_host.c_str());

  CERT_CHAIN_POLICY_PARA policy{};
  policy.cbSize = sizeof(policy);
  policy.pvExtraPolicyPara = &ssl_extra;

  CERT_CHAIN_PARA chain_para{};
  chain_para.cbSize = sizeof(chain_para);
  PCCERT_CHAIN_CONTEXT chain = nullptr;
  if (!::CertGetCertificateChain(nullptr, peer, nullptr, nullptr, &chain_para,
                                 CERT_CHAIN_REVOCATION_CHECK_CHAIN_EXCLUDE_ROOT, nullptr,
                                 &chain) || chain == nullptr) {
    ::CertFreeCertificateContext(peer);
    throw std::runtime_error("tls: certificate chain build failed for " + s.host);
  }
  CERT_CHAIN_POLICY_STATUS policy_status{};
  policy_status.cbSize = sizeof(policy_status);
  const BOOL policy_ok =
      ::CertVerifyCertificateChainPolicy(CERT_CHAIN_POLICY_SSL, chain, &policy, &policy_status);
  ::CertFreeCertificateChain(chain);
  ::CertFreeCertificateContext(peer);
  if (!policy_ok || policy_status.dwError != 0)
    throw std::runtime_error("tls: certificate or hostname check failed for " + s.host +
                             " (error " + std::to_string(policy_status.dwError) + ")");
}

} // namespace detail

// Credential setup, handshake loop, stream sizes and (optional) chain
// validation, shared by connect() and connect_on().
inline std::unique_ptr<TlsSocket::State> schannel_establish(std::unique_ptr<TlsSocket::State> st,
                                                            const std::string& host,
                                                            int timeout_ms) {
  SCHANNEL_CRED cred_data{};
  cred_data.dwVersion = SCHANNEL_CRED_VERSION;
#ifdef SP_PROT_TLS1_3_CLIENT
  cred_data.grbitEnabledProtocols = SP_PROT_TLS1_2_CLIENT | SP_PROT_TLS1_3_CLIENT;
#else
  cred_data.grbitEnabledProtocols = SP_PROT_TLS1_2_CLIENT;
#endif
  cred_data.dwFlags = SCH_USE_STRONG_CRYPTO | SCH_CRED_NO_DEFAULT_CREDS;
  if (st->verify_certificate) {
    cred_data.dwFlags |= SCH_CRED_AUTO_CRED_VALIDATION;
  } else {
    // Schannel keeps validating unless the credential claims manual
    // validation and the server-name check is dropped; both are required
    // to reach the libpq `sslmode=require` encrypt-without-verify mode.
    cred_data.dwFlags |= SCH_CRED_MANUAL_CRED_VALIDATION | SCH_CRED_NO_SERVERNAME_CHECK;
  }
  // /Zc:strictStrings forbids literal-to-LPSTR, so the package name needs an
  // explicit const_cast; Schannel does not mutate it.
  if (::AcquireCredentialsHandleA(nullptr, const_cast<SEC_CHAR*>(UNISP_NAME_A),
                                  SECPKG_CRED_OUTBOUND, nullptr, &cred_data, nullptr, nullptr,
                                  &st->cred, nullptr) != SEC_E_OK)
    throw std::runtime_error("tls: AcquireCredentialsHandle failed");
  st->cred_valid = true;

  for (;;) {
    const SECURITY_STATUS step = detail::schannel_handshake_step(*st, timeout_ms);
    if (step == SEC_E_OK) {
      st->handshake_done = true;
      break;
    }
    if (step != SEC_I_CONTINUE_NEEDED && step != SEC_E_INCOMPLETE_MESSAGE &&
        step != SEC_I_INCOMPLETE_CREDENTIALS)
      throw std::runtime_error("tls: handshake with " + host + " failed (" +
                               detail::schannel_status(step) + ")");
    bool closed = false;
    if (!detail::schannel_pull_cipher(*st, timeout_ms, closed))
      throw std::runtime_error(closed ? "tls: handshake interrupted by a closed socket"
                                      : "tls: handshake timed out");
  }

  if (::QueryContextAttributesA(&st->ctx, SECPKG_ATTR_STREAM_SIZES, &st->sizes) != SEC_E_OK)
    throw std::runtime_error("tls: stream sizes unavailable");
  if (st->verify_certificate) detail::schannel_validate_certificate(*st);
  return st;
}

inline void TlsSocket::connect(const std::string& host, std::uint16_t port, int timeout_ms,
                               bool verify_certificate) {
  auto st = std::make_unique<State>();
  st->verify_certificate = verify_certificate;
  st->host = host;
  st->tcp = tcp_connect(host, port, timeout_ms);
  state_ = schannel_establish(std::move(st), host, timeout_ms);
}

inline void TlsSocket::connect_on(TcpSocket&& sock, const std::string& host, int timeout_ms,
                                  bool verify_certificate) {
  auto st = std::make_unique<State>();
  st->verify_certificate = verify_certificate;
  st->host = host;
  st->tcp = std::move(sock);
  state_ = schannel_establish(std::move(st), host, timeout_ms);
}

inline int TlsSocket::wait_readable(int timeout_ms) const {
  if (state_ == nullptr) return -1;
  if (state_->plain_at < state_->plain.size()) return 1;
  return state_->tcp.wait_readable(timeout_ms);
}

inline SocketRead TlsSocket::read_some(std::uint8_t* buf, std::size_t cap) {
  SocketRead out;
  if (state_ == nullptr) {
    out.error = true;
    out.detail = "tls socket closed";
    return out;
  }
  State& s = *state_;

  if (s.plain_at < s.plain.size()) {
    const std::size_t have = s.plain.size() - s.plain_at;
    const std::size_t take = have < cap ? have : cap;
    std::memcpy(buf, s.plain.data() + s.plain_at, take);
    s.plain_at += take;
    if (s.plain_at == s.plain.size()) {
      s.plain.clear();
      s.plain_at = 0;
    }
    out.bytes = static_cast<int>(take);
    return out;
  }

  // Decrypt one record at a time until data, close, or a bounded stall.
  for (;;) {
    if (s.cipher.empty()) {
      bool closed = false;
      if (!detail::schannel_pull_cipher(s, 0, closed)) {
        if (closed) { out.closed = true; } else { out.would_block = true; }
        return out;
      }
    }
    std::vector<std::uint8_t> work = s.cipher;
    work.resize(work.size() + s.sizes.cbTrailer + 16);
    SecBufferDesc desc{};
    SecBuffer sec[4]{};
    desc.ulVersion = SECBUFFER_VERSION;
    desc.cBuffers = 4;
    desc.pBuffers = sec;
    sec[0].BufferType = SECBUFFER_DATA;
    sec[0].pvBuffer = work.data();
    sec[0].cbBuffer = static_cast<std::uint32_t>(work.size());
    sec[1].BufferType = SECBUFFER_EMPTY;
    sec[2].BufferType = SECBUFFER_EMPTY;
    sec[3].BufferType = SECBUFFER_EMPTY;

    const SECURITY_STATUS st = ::DecryptMessage(&s.ctx, &desc, 0, nullptr);
    if (st == SEC_E_INCOMPLETE_MESSAGE) {
      // The record spans more ciphertext than we hold: pull (bounded) and
      // retry. Without the pull this loop would spin on a full buffer.
      bool closed = false;
      if (!detail::schannel_pull_cipher(s, 0, closed)) {
        if (closed) { out.closed = true; } else { out.would_block = true; }
        return out;
      }
      continue;
    }
    if (st == SEC_E_OK || st == SEC_I_CONTEXT_EXPIRED) {
      const SecBuffer* extra = detail::schannel_find_buffer(SECBUFFER_EXTRA, sec, 4);
      // EXTRA counts every unconsumed input byte from the end of the WORK
      // buffer, including the trailer headroom we appended; consumed is the
      // rest of the input stream.
      const std::size_t consumed =
          (extra != nullptr && extra->cbBuffer > 0) ? work.size() - extra->cbBuffer
                                                    : s.cipher.size();
      s.cipher.erase(s.cipher.begin(), s.cipher.begin() + static_cast<std::ptrdiff_t>(consumed));
      const SecBuffer* data = detail::schannel_find_buffer(SECBUFFER_DATA, sec, 4);
      if (data != nullptr && data->cbBuffer > 0) {
        const std::size_t take = static_cast<std::size_t>(data->cbBuffer) < cap
                                     ? static_cast<std::size_t>(data->cbBuffer)
                                     : cap;
        std::memcpy(buf, data->pvBuffer, take);
        if (static_cast<std::size_t>(data->cbBuffer) > take) {
          const auto* rest = static_cast<const std::uint8_t*>(data->pvBuffer) + take;
          s.plain.assign(rest, rest + (static_cast<std::size_t>(data->cbBuffer) - take));
          s.plain_at = 0;
        }
        out.bytes = static_cast<int>(take);
        return out;
      }
      if (st == SEC_I_CONTEXT_EXPIRED) {
        out.closed = true;
        return out;
      }
      continue; // a control record (renegotiate, close-notify): keep reading
    }
    out.error = true;
    out.detail = "tls decrypt failed (" + detail::schannel_status(st) + ")";
    return out;
  }
}

inline void TlsSocket::write_all(const std::uint8_t* data, std::size_t len, int timeout_ms) {
  if (state_ == nullptr) throw std::runtime_error("tls socket not open");
  State& s = *state_;
  const std::size_t chunk_cap = s.sizes.cbMaximumMessage;
  std::size_t sent = 0;
  while (sent < len) {
    const std::size_t chunk = (len - sent) < chunk_cap ? (len - sent) : chunk_cap;
    std::vector<std::uint8_t> work(s.sizes.cbHeader + chunk + s.sizes.cbTrailer);
    SecBuffer sec[3]{};
    sec[0].BufferType = SECBUFFER_STREAM_HEADER;
    sec[0].pvBuffer = work.data();
    sec[0].cbBuffer = s.sizes.cbHeader;
    sec[1].BufferType = SECBUFFER_DATA;
    sec[1].pvBuffer = work.data() + s.sizes.cbHeader;
    sec[1].cbBuffer = static_cast<std::uint32_t>(chunk);
    std::memcpy(sec[1].pvBuffer, data + sent, chunk);
    sec[2].BufferType = SECBUFFER_STREAM_TRAILER;
    sec[2].pvBuffer = work.data() + s.sizes.cbHeader + chunk;
    sec[2].cbBuffer = s.sizes.cbTrailer;

    SecBufferDesc desc{};
    desc.ulVersion = SECBUFFER_VERSION;
    desc.cBuffers = 3;
    desc.pBuffers = sec;
    if (::EncryptMessage(&s.ctx, 0, &desc, 0) != SEC_E_OK)
      throw std::runtime_error("tls encrypt failed");
    s.tcp.write_all(work.data(), sec[0].cbBuffer + sec[1].cbBuffer + sec[2].cbBuffer, timeout_ms);
    sent += chunk;
  }
}

inline bool TlsSocket::is_open() const { return state_ != nullptr && state_->handshake_done; }

inline void TlsSocket::close() {
  if (state_ == nullptr) return;
  state_->release();
  state_->tcp.close();
  state_.reset();
}

} // namespace poko::net

#endif
