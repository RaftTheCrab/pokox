// P2: minimal dependency-free Postgres wire-protocol client (protocol 3.0).
// Why not libpq: the repo builds dependency-free by default and libpq is not
// in vcpkg_installed; adding it would pull OpenSSL and a full vcpkg install
// into every CI build for one query path. This client implements exactly what
// PokoX needs: startup, cleartext + SCRAM-SHA-256 auth (the Aiven default),
// and the simple query protocol. TLS rides on the P1 TlsSocket (Schannel on
// Windows, OpenSSL on Linux with POKO_WITH_OPENSSL), with mandatory
// certificate validation — there is no insecure-skip option.
#ifndef POKO_IDENTITY_PG_WIRE_CLIENT_HPP
#define POKO_IDENTITY_PG_WIRE_CLIENT_HPP

// Windows headers define min/max macros that break std::min/std::max call
// sites in headers included after this one (slot_registry and friends). Every
// TU that pulls this client pulls TLS later in the same TU chain.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "poko/identity/pg_connection.hpp"
#include "poko/identity/scram_sha256.hpp"
#include "poko/net/tcp_socket.hpp"
#include "poko/net/tls_socket.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace poko::identity {

class PgWireClient {
 public:
  struct Row {
    std::vector<std::optional<std::string>> columns;
  };
  struct Result {
    std::vector<Row> rows;
    std::string command_tag;
  };

  explicit PgWireClient(PgConnectionInfo info, int timeout_ms = 10000)
      : info_(std::move(info)), timeout_ms_(timeout_ms) {
    connect_and_authenticate();
  }
  ~PgWireClient() { close(); }
  PgWireClient(const PgWireClient&) = delete;
  PgWireClient& operator=(const PgWireClient&) = delete;

  [[nodiscard]] bool is_open() const { return transport_ != nullptr; }

  void close() {
    if (transport_ != nullptr) {
      try {
        send_message('X', {});
      } catch (...) {
        // the Terminate message is a courtesy; the socket close below is
        // what actually releases the fd
      }
    }
    if (tls_) tls_->close();
    if (tcp_) tcp_->close();
    transport_ = nullptr;
    tls_.reset();
    tcp_.reset();
    buffer_.clear();
    read_pos_ = 0;
  }

  // Runs one simple-query round trip. On any failure the transport is healed
  // (closed and re-established) and the error RETHROWN — never retried. A
  // retry here would be unsound twice over: the statement may have been
  // applied server-side before the failure (blind retries can double-apply
  // non-idempotent statements), and inside an explicit transaction the retry
  // would land on a fresh connection, silently escaping the caller's BEGIN —
  // the OD-7 corruption where a ledger row was recorded without the
  // migration's effects. Callers that can retry safely do so at their level;
  // the re-established connection is ready for the next statement.
  // Caller owns serialization — PostgresAccountStore guards this with a mutex.
  Result run(const std::string& sql) {
    try {
      return run_once(sql);
    } catch (const std::exception&) {
      close();
      connect_and_authenticate();
      throw;
    }
  }

 private:
  // TcpSocket and TlsSocket share the same operation set; one level of
  // indirection keeps the message pump transport-agnostic.
  struct Transport {
    virtual ~Transport() = default;
    virtual void write_all(const std::uint8_t* data, std::size_t len, int timeout_ms) = 0;
    virtual int wait_readable(int timeout_ms) = 0;
    virtual poko::net::SocketRead read_some(std::uint8_t* buf, std::size_t cap) = 0;
    virtual bool is_open() const = 0;
    virtual void close() = 0;
  };
  struct TcpTransport final : Transport {
    poko::net::TcpSocket sock;
    void write_all(const std::uint8_t* data, std::size_t len, int timeout_ms) override {
      sock.write_all(data, len, timeout_ms);
    }
    int wait_readable(int timeout_ms) override { return sock.wait_readable(timeout_ms); }
    poko::net::SocketRead read_some(std::uint8_t* buf, std::size_t cap) override {
      return sock.read_some(buf, cap);
    }
    bool is_open() const override { return sock.is_open(); }
    void close() override { sock.close(); }
  };
  struct TlsTransport final : Transport {
    poko::net::TlsSocket sock;
    void write_all(const std::uint8_t* data, std::size_t len, int timeout_ms) override {
      sock.write_all(data, len, timeout_ms);
    }
    int wait_readable(int timeout_ms) override { return sock.wait_readable(timeout_ms); }
    poko::net::SocketRead read_some(std::uint8_t* buf, std::size_t cap) override {
      return sock.read_some(buf, cap);
    }
    bool is_open() const override { return sock.is_open(); }
    void close() override { sock.close(); }
  };

  void connect_and_authenticate() {
    if (info_.host.empty()) throw std::runtime_error("postgres: no host configured");
    if (info_.sslmode != "disable") {
      auto tls = std::make_unique<TlsTransport>();
      // libpq flow: SSLRequest preamble first; the server answers S (TLS
      // ok) or N (plain). The TLS handshake then rides the same socket --
      // Aiven frontends drop direct-TLS connections with a decode alert
      // that surfaces as SEC_E_MESSAGE_ALTERED on the first record.
      auto tcp = std::make_unique<poko::net::TcpSocket>(
          poko::net::tcp_connect(info_.host, info_.port, timeout_ms_));
      const std::uint32_t kSslRequestCode = 80877103u;
      std::vector<std::uint8_t> request;
      append_u32(request, 8);
      append_u32(request, kSslRequestCode);
      tcp->write_all(request.data(), request.size(), timeout_ms_);
      std::uint8_t reply = 0;
      // The single-byte answer may lag the write; wait bounded, then read.
      for (;;) {
        if (tcp->wait_readable(timeout_ms_) <= 0)
          throw std::runtime_error("postgres: no answer to SSLRequest (timed out)");
        const auto read_one = tcp->read_some(&reply, 1);
        if (read_one.bytes == 1) break;
        if (read_one.closed || read_one.error)
          throw std::runtime_error("postgres: connection lost while awaiting the SSLRequest answer");
      }
      const char answer = static_cast<char>(reply);
      if (answer != 'S')
        throw std::runtime_error("postgres: server refused TLS (SSLRequest answered N or nothing)");
      // libpq semantics: `require` encrypts but does not verify the chain
      // (private CAs, e.g. Aiven project CAs); `verify-full` validates.
      const bool verify = info_.sslmode == "verify-full";
      tls->sock.connect_on(std::move(*tcp), info_.host, timeout_ms_, verify);
      transport_ = tls.get();
      tls_ = std::move(tls);
    } else {
      auto tcp = std::make_unique<TcpTransport>();
      tcp->sock = poko::net::tcp_connect(info_.host, info_.port, timeout_ms_);
      transport_ = tcp.get();
      tcp_ = std::move(tcp);
    }

    std::string params;
    // Length-aware concatenation: the NUL separators are protocol payload,
    // not c-string terminators.
    params.append("user\0", 5).append(info_.user).append(1, '\0');
    params.append("database\0", 9).append(info_.database).append(1, '\0');
    // libpq's `options` parameter (OD-7 P2): the server applies it as GUC
    // settings at session start (e.g. -c search_path=portal). Omitted when
    // empty so plain DSNs produce a byte-identical startup packet.
    if (!info_.options.empty())
      params.append("options\0", 8).append(info_.options).append(1, '\0');
    params.append("client_encoding\0UTF8\0", 21);
    params.append(1, '\0');
    // StartupMessage: length includes itself, protocol version 3.0.
    const std::uint32_t length =
        static_cast<std::uint32_t>(4 + 4 + params.size());
    std::vector<std::uint8_t> startup;
    startup.reserve(length);
    append_u32(startup, length);
    append_u32(startup, 3u << 16); // protocol 3.0
    startup.insert(startup.end(), params.begin(), params.end());
    transport_->write_all(startup.data(), startup.size(), timeout_ms_);

    authenticate();
  }

  void authenticate() {
    ScramSession scram{info_.password};
    std::string server_first; // kept for the server-final signature check
    bool scram_started = false;
    bool auth_ok = false;
    while (true) {
      const auto [type, payload] = read_message();
      if (type == 'R') {
        const std::uint32_t code = read_u32(payload, 0);
        if (code == 0) { auth_ok = true; continue; } // AuthenticationOk: parameter statuses, backend key data and ReadyForQuery still follow
        if (code == 3) {       // AuthenticationCleartextPassword
          std::vector<std::uint8_t> m;
          m.push_back('p');
          append_u32(m, static_cast<std::uint32_t>(4 + info_.password.size() + 1));
          m.insert(m.end(), info_.password.begin(), info_.password.end());
          m.push_back(0);
          transport_->write_all(m.data(), m.size(), timeout_ms_);
          continue;
        }
        if (code == 10) { // AuthenticationSASL: mechanism list follows
          if (payload.find("SCRAM-SHA-256") == std::string::npos)
            throw std::runtime_error("postgres: server does not offer SCRAM-SHA-256");
          scram_started = true;
          scram = ScramSession{info_.password};
          const std::string mechanism = "SCRAM-SHA-256";
          const std::string& first = scram.client_first_message();
          std::vector<std::uint8_t> m;
          m.push_back('p');
          append_u32(m, static_cast<std::uint32_t>(
                            4 + mechanism.size() + 1 + 4 + first.size()));
          m.insert(m.end(), mechanism.begin(), mechanism.end());
          m.push_back(0);
          append_u32(m, static_cast<std::uint32_t>(first.size()));
          m.insert(m.end(), first.begin(), first.end());
          transport_->write_all(m.data(), m.size(), timeout_ms_);
          continue;
        }
        if (code == 11) { // AuthenticationSASLContinue: server-first-message
          if (!scram_started) throw std::runtime_error("postgres: unexpected SASL continue");
          server_first.assign(payload.begin() + 4, payload.end());
          const std::string final_msg = scram.handle_server_first(server_first);
          std::vector<std::uint8_t> m;
          m.push_back('p');
          append_u32(m, static_cast<std::uint32_t>(4 + final_msg.size()));
          m.insert(m.end(), final_msg.begin(), final_msg.end());
          transport_->write_all(m.data(), m.size(), timeout_ms_);
          continue;
        }
        if (code == 12) { // AuthenticationSASLFinal: "v=..." signature
          const std::string server_final(payload.begin() + 4, payload.end());
          scram.verify_server_final(server_final, server_first);
          continue;
        }
        throw std::runtime_error("postgres: unsupported auth code " + std::to_string(code) +
                                 " (supported: cleartext, SCRAM-SHA-256)");
      }
      if (type == 'Z') { // ReadyForQuery ends the startup handshake
        if (auth_ok) return;
        throw std::runtime_error("postgres: ReadyForQuery before authentication completed");
      }
      if (type == 'E') throw server_error(payload);
      if (type == 'N' || type == 'S' || type == 'K') continue; // notice/parameter/keydata
      throw std::runtime_error(std::string("postgres: unexpected message '") + type +
                               "' during authentication");
    }
  }

  Result run_once(const std::string& sql) {
    std::vector<std::uint8_t> query(sql.begin(), sql.end());
    query.push_back(0); // the simple-query string is NUL-terminated on the wire
    send_message('Q', query);
    Result result;
    while (true) {
      const auto [type, payload] = read_message();
      if (type == 'T') continue; // RowDescription: columns are positional
      if (type == 'D') {         // DataRow
        Row row;
        const std::uint16_t ncols = read_u16(payload, 0);
        std::size_t off = 2;
        row.columns.reserve(ncols);
        for (std::uint16_t c = 0; c < ncols; ++c) {
          const std::int32_t len = static_cast<std::int32_t>(read_u32(payload, off));
          off += 4;
          if (len < 0) {
            row.columns.push_back(std::nullopt);
          } else {
            row.columns.push_back(payload.substr(off, static_cast<std::size_t>(len)));
            off += static_cast<std::size_t>(len);
          }
        }
        result.rows.push_back(std::move(row));
        continue;
      }
      if (type == 'C') { // CommandComplete
        result.command_tag.assign(payload.begin(), payload.end() - 1);
        continue;
      }
      if (type == 'Z') return result; // ReadyForQuery: end of the round trip
      if (type == 'E') throw server_error(payload);
      // 'S' ParameterStatus, 'K' BackendKeyData, 'N' NoticeResponse, 'I' EmptyQueryResponse
      if (type == 'S' || type == 'K' || type == 'N' || type == 'I') continue;
      throw std::runtime_error(std::string("postgres: unexpected message '") + type + "'");
    }
  }

  void send_message(char type, const std::vector<std::uint8_t>& payload) {
    std::vector<std::uint8_t> m;
    m.reserve(5 + payload.size());
    m.push_back(static_cast<std::uint8_t>(type));
    append_u32(m, static_cast<std::uint32_t>(4 + payload.size()));
    m.insert(m.end(), payload.begin(), payload.end());
    transport_->write_all(m.data(), m.size(), timeout_ms_);
  }

  // One framed server message: type byte + int32 length (including itself).
  std::pair<char, std::string> read_message() {
    // Wire format: 1 type byte + int32 length, where length counts the four
    // length bytes but not the type byte — a message occupies 1 + length.
    ensure_available(5);
    const char type = static_cast<char>(buffer_[read_pos_]);
    const std::uint32_t length = read_u32(buffer_, read_pos_ + 1);
    if (length < 4) throw std::runtime_error("postgres: message length underflow");
    ensure_available(1 + length);
    std::string payload(reinterpret_cast<const char*>(buffer_.data()) + read_pos_ + 5,
                        length - 4);
    read_pos_ += 1 + length;
    compact();
    return {type, payload};
  }

  void ensure_available(std::uint32_t needed) {
    if (transport_ == nullptr) throw std::runtime_error("postgres: connection closed");
    while (buffer_.size() - read_pos_ < needed) {
      if (transport_->wait_readable(timeout_ms_) == 0)
        throw std::runtime_error("postgres: timed out waiting for the server");
      std::uint8_t chunk[8192];
      const auto r = transport_->read_some(chunk, sizeof chunk);
      if (r.bytes > 0) {
        buffer_.insert(buffer_.end(), chunk, chunk + r.bytes);
      } else if (r.would_block) {
        continue;
      } else {
        throw std::runtime_error("postgres: connection lost (" + r.detail + ")");
      }
    }
  }

  void compact() {
    if (read_pos_ == buffer_.size()) {
      buffer_.clear();
      read_pos_ = 0;
    }
  }

  static std::runtime_error server_error(const std::string& payload) {
    // ErrorResponse fields: code byte + cstring, terminated by an empty field.
    std::string severity, code, message, detail, hint;
    std::size_t i = 0;
    while (i < payload.size() && payload[i] != '\0') {
      const char field = payload[i++];
      const std::size_t end = payload.find('\0', i);
      if (end == std::string::npos) break;
      const std::string value = payload.substr(i, end - i);
      i = end + 1;
      if (field == 'S') severity = value;
      else if (field == 'C') code = value;
      else if (field == 'M') message = value;
      else if (field == 'D') detail = value;
      else if (field == 'H') hint = value;
    }
    std::string text = "postgres: " + severity + ": " + message + " (" + code + ")";
    if (!detail.empty()) text += " — " + detail;
    if (!hint.empty()) text += " — " + hint;
    return std::runtime_error(text);
  }

  static void append_u32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v >> 24));
    out.push_back(static_cast<std::uint8_t>(v >> 16));
    out.push_back(static_cast<std::uint8_t>(v >> 8));
    out.push_back(static_cast<std::uint8_t>(v));
  }

  static std::uint32_t read_u32(const std::vector<std::uint8_t>& in, std::size_t off) {
    if (off + 4 > in.size()) throw std::runtime_error("postgres: truncated message");
    return (static_cast<std::uint32_t>(in[off]) << 24) |
           (static_cast<std::uint32_t>(in[off + 1]) << 16) |
           (static_cast<std::uint32_t>(in[off + 2]) << 8) |
           static_cast<std::uint32_t>(in[off + 3]);
  }

  static std::uint32_t read_u32(const std::string& in, std::size_t off) {
    if (off + 4 > in.size()) throw std::runtime_error("postgres: truncated message");
    return (static_cast<std::uint32_t>(static_cast<unsigned char>(in[off])) << 24) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(in[off + 1])) << 16) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(in[off + 2])) << 8) |
           static_cast<std::uint32_t>(static_cast<unsigned char>(in[off + 3]));
  }

  static std::uint16_t read_u16(const std::vector<std::uint8_t>& in, std::size_t off) {
    if (off + 2 > in.size()) throw std::runtime_error("postgres: truncated message");
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(in[off]) << 8) | in[off + 1]);
  }

  static std::uint16_t read_u16(const std::string& in, std::size_t off) {
    if (off + 2 > in.size()) throw std::runtime_error("postgres: truncated message");
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(static_cast<unsigned char>(in[off])) << 8) |
                                      static_cast<unsigned char>(in[off + 1]));
  }

  PgConnectionInfo info_;
  int timeout_ms_;
  Transport* transport_ = nullptr; // points at tls_ or tcp_; never owned
  std::unique_ptr<TlsTransport> tls_;
  std::unique_ptr<TcpTransport> tcp_;
  std::vector<std::uint8_t> buffer_;
  std::size_t read_pos_ = 0;
};

} // namespace poko::identity

#endif
