#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace poko::crash {

// ENG-103: crash handler and report format (spec 28 "Crash handler").
//
// A crash writes one canonical CBOR file (crash.cbor) into the crashes
// directory, on Windows next to a minidump. The report carries the reason, the
// build id, the tail of the log ring, the last profiler frames and the last
// replay snapshot - and never carries wallet tokens, Firebase or session
// tokens, or raw player chat. Redaction happens here, in the producer, so a
// screenshot, a crash upload or a support bundle cannot leak a credential even
// if the log line that held it was written by a subsystem that did not think
// about it.
//
// The live rings (record_log_line/record_frame) are spinlock-guarded and safe
// to call from any thread including the game loop. The crash handler runs on
// the faulting thread, which may have died while holding one of those locks,
// so snapshot_log/snapshot_frames never block: they try the lock for a bounded
// number of spins and, if it is still held, omit that section rather than
// hang the handler and lose the whole report.
inline constexpr std::size_t kMaxReportBytes = std::size_t{10} * 1024 * 1024;
inline constexpr std::size_t kMaxLogLines = 1000;
inline constexpr std::size_t kMaxFrameSamples = 60;
inline constexpr std::size_t kMaxLogLineChars = 512;
inline constexpr std::size_t kMaxTextChars = 4096;
inline constexpr std::uint64_t kReportVersion = 1;

struct FrameSample {
  double cpu_ms = 0.0;
  double gpu_ms = 0.0;
};

// What the handler (or a deliberate debug assertion) knows at the moment of
// failure. Everything here is untrusted text: it is redacted before encoding.
struct Source {
  std::string reason;   // "unhandled_exception", "assertion", "signal"
  std::string detail;   // exception name, signal number, assertion expression
  std::string build_id;
  std::string thread;   // "main" or the thread id rendered as text
  std::uint64_t seh_code = 0;  // Windows SEH code; 0 elsewhere
  std::vector<std::string> log_tail;      // oldest first
  std::vector<FrameSample> frames;        // oldest first
  std::vector<std::uint8_t> replay_snapshot;
};

// The trimmed, redacted, size-capped report. `redactions` and the dropped
// counters exist so a test and a support engineer can see what the handler had
// to throw away to stay inside the 10 MB cap.
struct Report {
  std::uint64_t version = kReportVersion;
  std::uint64_t timestamp_utc = 0;  // seconds since the Unix epoch
  std::string reason;
  std::string detail;
  std::string build_id;
  std::string thread;
  std::uint64_t seh_code = 0;
  std::vector<std::string> log_tail;
  std::vector<FrameSample> frames;
  std::vector<std::uint8_t> replay_snapshot;
  std::uint64_t redactions = 0;
  std::uint64_t log_lines_dropped = 0;
  std::uint64_t frames_dropped = 0;
  bool replay_dropped = false;
};

// Replaces the value of a secret-bearing key (token, authorization, cookie,
// password, api key, wallet/firebase/session tokens ...), a `Bearer <x>` or JWT
// literal, and the value of any chat key (chat, chat_message, player_chat ...)
// with "[redacted]". Matching is case-insensitive on the key and stops at
// whitespace, a comma, a semicolon or the closing quote, so a key=value log
// line keeps its shape. `redactions`, when given, receives the replacement
// count.
std::string redact(std::string_view text, std::uint64_t* redactions = nullptr);

// Trims to kMaxLogLines newest lines / kMaxFrameSamples newest frames, redacts
// every text field, stamps the timestamp, and then drops the replay snapshot
// and the oldest log lines until the encoded report fits kMaxReportBytes.
Report build_report(const Source& source) noexcept;

enum class EncodeErrc : std::uint8_t {
  none,
  too_large,     // the report does not fit kMaxReportBytes
  cbor_error,    // the encoder rejected a value (bad UTF-8 in a text field)
  out_of_memory,
};

// Canonical CBOR in the same form as every other engine data file (RFC 8949
// §4.2.1 through poko::cbor::encode). Appends nothing on failure.
EncodeErrc encode(const Report& report, std::vector<std::uint8_t>& out) noexcept;

enum class WriteErrc : std::uint8_t {
  none,
  too_large,
  io_error,
};

// Writes the encoded report to `path` through `<path>.tmp` + rename, so a
// process that dies mid-write leaves the previous file or none, never half a
// file (the same rule VER-06 applies to publish).
WriteErrc write_file(const std::string& path, const Report& report) noexcept;

// Writes `crash.cbor` into `dir`, creating nothing but the file: the caller
// owns the user://crashes path (the platform layer knows where it is).
WriteErrc write_crash_dir(const std::string& dir, const Report& report,
                          std::string* written_path = nullptr) noexcept;

// Live rings. Every function is noexcept and safe before install().
// The snapshot_* readers are non-blocking (see the note above): when the ring
// lock is held by a thread that will never release it, they leave `out`
// untouched instead of waiting.
void record_log_line(std::string_view line) noexcept;
void record_frame(FrameSample sample) noexcept;
void set_build_id(std::string_view build_id) noexcept;
void snapshot_log(std::vector<std::string>& out) noexcept;
void snapshot_frames(std::vector<FrameSample>& out) noexcept;

struct InstallConfig {
  std::string crashes_dir;      // empty: the report goes nowhere, rings still work
  bool write_minidump = true;   // Windows only; ignored elsewhere
};

// Installs the process-wide handler: SetUnhandledExceptionFilter on Windows,
// sigaction for the four fatal signals elsewhere. Returns false when the
// platform refused (a second install replaces the first). Installing is
// optional for tests - build_report/encode/write_file never need it.
bool install(const InstallConfig& config) noexcept;
void uninstall() noexcept;

// Builds a report from the rings for a deliberate assertion failure in debug,
// so the format is exercised without crashing the process (spec 28).
Report report_assertion(std::string_view expression,
                        std::string_view detail = {}) noexcept;

}  // namespace poko::crash
