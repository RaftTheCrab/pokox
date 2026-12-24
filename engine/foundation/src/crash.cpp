#include "poko/foundation/crash.hpp"

#include "poko/foundation/cbor.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <system_error>
#include <utility>

#ifdef _WIN32
// windows.h must precede dbghelp.h; NOMINMAX keeps its min/max macros away
// from the engine headers included above.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <dbghelp.h>
#else
#include <csignal>
#endif

namespace poko::crash {
namespace {

constexpr std::string_view kRedaction = "[redacted]";
constexpr std::string_view kReplacement = "\xEF\xBF\xBD";  // U+FFFD

// Keys whose value is a credential. Matched case-insensitively; the character
// before the key must not be a word character, so `access_token=` matches the
// long form only and a field named `mytoken` is not mistaken for a token.
constexpr std::string_view kSecretKeys[] = {
    "access_token", "access-token", "id_token",     "refresh_token",
    "firebase_token", "firebase_id_token",          "session_token",
    "wallet_token", "auth_token",   "identity_token", "authorization",
    "password",     "passwd",       "shared_secret",  "client_secret",
    "api_key",      "api-key",      "apikey",         "cookie",
    "set-cookie",   "private_key",  "seed_phrase",    "token",
};

// Keys whose value is player speech. Spec 28 forbids raw chat in a report, so
// the value goes even though it is not a credential.
constexpr std::string_view kChatKeys[] = {
    "chat", "chat_message", "chat_line", "chat_text",
    "player_chat", "message_text", "say_chat", "whisper",
};

char lower(char c) noexcept {
  return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

bool is_word_char(char c) noexcept {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9') || c == '_';
}

bool is_value_stop(char c) noexcept {
  switch (c) {
    case ' ':
    case '\t':
    case '\r':
    case '\n':
    case ',':
    case ';':
    case ')':
    case ']':
    case '}':
      return true;
    default:
      return false;
  }
}

bool key_matches(std::string_view text, std::size_t at, std::string_view key) noexcept {
  if (at + key.size() > text.size()) return false;
  for (std::size_t i = 0; i < key.size(); ++i) {
    if (lower(text[at + i]) != key[i]) return false;
  }
  return true;
}

// Length of the longest secret/chat key matching at `at`, 0 when none does.
std::size_t match_key(std::string_view text, std::size_t at) noexcept {
  std::size_t best = 0;
  for (std::string_view key : kSecretKeys) {
    if (key.size() > best && key_matches(text, at, key)) best = key.size();
  }
  for (std::string_view key : kChatKeys) {
    if (key.size() > best && key_matches(text, at, key)) best = key.size();
  }
  return best;
}

// Finds the `[start, end)` span of a key's value, or {0,0} when this position is
// not a `key = value` / `key: value` pair. Quoted values keep their quotes.
std::pair<std::size_t, std::size_t> value_span(std::string_view text,
                                               std::size_t after_key) noexcept {
  std::size_t i = after_key;
  // JSON writes the key quoted: {"token":"…"}. Skip that closing quote.
  if (i < text.size() && (text[i] == '"' || text[i] == '\'')) ++i;
  while (i < text.size() && (text[i] == ' ' || text[i] == '\t')) ++i;
  if (i >= text.size()) return {0, 0};
  if (text[i] != '=' && text[i] != ':') return {0, 0};
  ++i;
  while (i < text.size() && (text[i] == ' ' || text[i] == '\t')) ++i;
  if (i >= text.size()) return {0, 0};
  const char quote = (text[i] == '"' || text[i] == '\'') ? text[i] : '\0';
  if (quote != '\0') {
    const std::size_t start = i + 1;
    std::size_t j = start;
    while (j < text.size() && text[j] != quote) {
      if (text[j] == '\\' && j + 1 < text.size()) ++j;
      ++j;
    }
    return {start, std::min(j, text.size())};
  }
  std::size_t j = i;
  while (j < text.size() && !is_value_stop(text[j])) ++j;
  // `Authorization: Bearer <token>` is the common shape: the credential is the
  // word after the scheme, so the span has to cover both.
  if (j - i == 6 && key_matches(text, i, "bearer")) {
    std::size_t k = j;
    while (k < text.size() && (text[k] == ' ' || text[k] == '\t')) ++k;
    while (k < text.size() && !is_value_stop(text[k])) ++k;
    j = k;
  }
  return {i, j};
}

// True when text[a, b) looks like a JSON Web Token: three base64url runs, the
// first starting with the "eyJ" that encodes `{"`.
bool looks_like_jwt(std::string_view text, std::size_t at) noexcept {
  if (at + 3 > text.size()) return false;
  if (text[at] != 'e' || text[at + 1] != 'y' || text[at + 2] != 'J') return false;
  std::size_t dots = 0;
  std::size_t i = at;
  while (i < text.size()) {
    const char c = text[i];
    const bool b64 = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                     (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
    if (!b64) break;
    if (c == '.') ++dots;
    ++i;
  }
  return dots >= 2;
}

std::size_t jwt_end(std::string_view text, std::size_t at) noexcept {
  std::size_t i = at;
  while (i < text.size()) {
    const char c = text[i];
    const bool b64 = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                     (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
    if (!b64) break;
    ++i;
  }
  return i;
}

bool is_bearer_word(std::string_view text, std::size_t at) noexcept {
  return key_matches(text, at, "bearer") &&
         (at == 0 || !is_word_char(text[at - 1]));
}

// Replaces invalid UTF-8 with U+FFFD so a report can never fail encoding just
// because a subsystem logged a raw byte buffer. Well-formed text is copied
// verbatim; the scan is the same one poko::cbor uses on input.
std::string sanitize_utf8(std::string_view in) {
  std::string out;
  out.reserve(in.size());
  std::size_t i = 0;
  while (i < in.size()) {
    const auto c = static_cast<unsigned char>(in[i]);
    if (c < 0x80) {
      out.push_back(static_cast<char>(c));
      ++i;
      continue;
    }
    std::size_t len = 0;
    if ((c & 0xE0) == 0xC0) {
      len = 2;
    } else if ((c & 0xF0) == 0xE0) {
      len = 3;
    } else if ((c & 0xF8) == 0xF0) {
      len = 4;
    }
    bool ok = len != 0 && i + len <= in.size();
    if (ok) {
      for (std::size_t k = 1; k < len; ++k) {
        if ((static_cast<unsigned char>(in[i + k]) & 0xC0) != 0x80) {
          ok = false;
          break;
        }
      }
    }
    if (ok) {
      // Reject overlongs and surrogates; they cannot round-trip as UTF-8.
      unsigned cp = (len == 2) ? (c & 0x1F) : (len == 3) ? (c & 0x0F) : (c & 0x07);
      for (std::size_t k = 1; k < len; ++k) {
        cp = (cp << 6) | (static_cast<unsigned char>(in[i + k]) & 0x3F);
      }
      const unsigned min_cp = (len == 2) ? 0x80u : (len == 3) ? 0x800u : 0x10000u;
      if (cp < min_cp || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) ok = false;
    }
    if (!ok) {
      out.append(kReplacement);
      ++i;
      continue;
    }
    out.append(in.substr(i, len));
    i += len;
  }
  return out;
}

std::string clip(std::string_view in, std::size_t max) {
  return in.size() <= max ? std::string(in) : std::string(in.substr(0, max));
}

// --- live rings -----------------------------------------------------------

// Writers (record_log_line, record_frame, set_build_id, install) take the
// blocking lock(). Readers that the crash handler can reach must NOT: the
// handler runs on the faulting thread, and if that thread died inside a writer
// it still owns the lock, so a blocking acquire here would spin forever and
// the report would never be written. Those readers use try_lock_spin(): a
// writer on another thread releases within a few iterations and the data is
// copied as before; a lock owned by the dead thread times out and that one
// section is omitted from the report, which is far better than no report.
class SpinLock {
 public:
  void lock() noexcept {
    while (flag_.test_and_set(std::memory_order_acquire)) {
    }
  }
  bool try_lock() noexcept { return !flag_.test_and_set(std::memory_order_acquire); }
  bool try_lock_spin(unsigned attempts) noexcept {
    for (unsigned i = 0; i < attempts; ++i) {
      if (try_lock()) return true;
    }
    return false;
  }
  void unlock() noexcept { flag_.clear(std::memory_order_release); }

 private:
  std::atomic_flag flag_ = ATOMIC_FLAG_INIT;
};

// Every writer critical section is a single assignment, so a few thousand
// spins comfortably outlasts a live writer on another core while still
// bounding the wait when the owner is the thread that just crashed.
constexpr unsigned kReaderSpinLimit = 4096;

SpinLock g_lines_lock;
std::array<std::string, kMaxLogLines> g_lines;
std::atomic<std::uint64_t> g_line_count{0};

SpinLock g_frames_lock;
std::array<FrameSample, kMaxFrameSamples> g_frames;
std::atomic<std::uint64_t> g_frame_count{0};

SpinLock g_meta_lock;
std::string g_build_id;

SpinLock g_config_lock;
InstallConfig g_config;

#ifdef _WIN32
PVOID g_previous_filter = nullptr;
#else
struct sigaction g_previous[4];
bool g_have_previous[4] = {false, false, false, false};
constexpr int kFatalSignals[4] = {SIGSEGV, SIGABRT, SIGFPE, SIGILL};
#endif
bool g_installed = false;

const char* reason_for_exception(std::uint64_t code) noexcept {
  switch (code) {
    case 0xC0000005ull: return "access_violation";
    case 0xC000001Dull: return "illegal_instruction";
    case 0xC0000094ull: return "integer_divide_by_zero";
    case 0xC00000FDull: return "stack_overflow";
    case 0xC0000409ull: return "stack_buffer_overrun";
    case 0xE06D7363ull: return "cxx_exception";
    default: return "unhandled_exception";
  }
}

std::string thread_text() {
#ifdef _WIN32
  return std::to_string(static_cast<unsigned long>(GetCurrentThreadId()));
#else
  return "unknown";
#endif
}

// Handler-reachable reader: see SpinLock. An empty result means the report
// goes nowhere, which is the documented behaviour for an empty crashes_dir.
std::string crashes_dir() noexcept {
  if (!g_config_lock.try_lock_spin(kReaderSpinLimit)) return {};
  std::string dir;
  try {
    dir = g_config.crashes_dir;
  } catch (...) {
    dir.clear();
  }
  g_config_lock.unlock();
  return dir;
}

// Handler-reachable reader: see SpinLock.
std::string build_id_snapshot() noexcept {
  if (!g_meta_lock.try_lock_spin(kReaderSpinLimit)) return {};
  std::string id;
  try {
    id = g_build_id;
  } catch (...) {
    id.clear();
  }
  g_meta_lock.unlock();
  return id;
}

// --- report building ------------------------------------------------------

cbor::Value make_text(std::string s) {
  cbor::Value v;
  v.type = cbor::Type::text;
  v.string = std::move(s);
  return v;
}

cbor::Value make_uint(std::uint64_t u) {
  cbor::Value v;
  v.type = cbor::Type::uint;
  v.u = u;
  return v;
}

cbor::Value make_real(double d) {
  cbor::Value v;
  v.type = cbor::Type::real;
  v.real = d;
  return v;
}

cbor::Value to_cbor(const Report& report) {
  cbor::Value root;
  root.type = cbor::Type::map;
  auto add = [&root](const char* key, cbor::Value value) {
    root.entries.emplace_back(make_text(key), std::move(value));
  };
  add("version", make_uint(report.version));
  add("timestampUtc", make_uint(report.timestamp_utc));
  add("reason", make_text(report.reason));
  add("detail", make_text(report.detail));
  add("buildId", make_text(report.build_id));
  add("thread", make_text(report.thread));
  add("exceptionCode", make_uint(report.seh_code));

  cbor::Value lines;
  lines.type = cbor::Type::array;
  lines.items.reserve(report.log_tail.size());
  for (const auto& line : report.log_tail) lines.items.push_back(make_text(line));
  add("logTail", std::move(lines));

  cbor::Value frames;
  frames.type = cbor::Type::array;
  frames.items.reserve(report.frames.size());
  for (const auto& f : report.frames) {
    cbor::Value entry;
    entry.type = cbor::Type::map;
    entry.entries.emplace_back(make_text("cpuMs"), make_real(f.cpu_ms));
    entry.entries.emplace_back(make_text("gpuMs"), make_real(f.gpu_ms));
    frames.items.push_back(std::move(entry));
  }
  add("frames", std::move(frames));

  cbor::Value replay;
  replay.type = cbor::Type::bytes;
  replay.string = std::string(reinterpret_cast<const char*>(report.replay_snapshot.data()),
                              report.replay_snapshot.size());
  add("replaySnapshot", std::move(replay));

  cbor::Value dropped;
  dropped.type = cbor::Type::boolean;
  dropped.boolean = report.replay_dropped;
  add("replayDropped", std::move(dropped));
  add("redactions", make_uint(report.redactions));
  add("logLinesDropped", make_uint(report.log_lines_dropped));
  add("framesDropped", make_uint(report.frames_dropped));
  return root;
}

void redact_into(std::string& text, std::uint64_t& count) {
  std::uint64_t n = 0;
  text = redact(text, &n);
  count += n;
}

// Drops the oldest log lines until the encoded size fits. Returns false when
// even an empty tail does not fit, which only a pathological reason/detail can
// cause and which build_report answers by clipping the text.
bool shrink_log_tail(Report& report) {
  std::vector<std::uint8_t> out;
  while (true) {
    out.clear();
    if (encode(report, out) != EncodeErrc::too_large) return true;
    if (report.log_tail.empty()) return false;
    const std::size_t drop = std::max<std::size_t>(1, report.log_tail.size() / 4);
    report.log_tail.erase(report.log_tail.begin(),
                          report.log_tail.begin() + static_cast<std::ptrdiff_t>(drop));
    report.log_lines_dropped += drop;
  }
}

}  // namespace

std::string redact(std::string_view text, std::uint64_t* redactions) {
  std::string out;
  out.reserve(text.size());
  std::uint64_t count = 0;
  std::size_t i = 0;
  while (i < text.size()) {
    const bool boundary = i == 0 || !is_word_char(text[i - 1]);
    if (boundary) {
      const std::size_t key_len = match_key(text, i);
      if (key_len != 0) {
        const auto span = value_span(text, i + key_len);
        if (span.second > span.first || span.second != 0) {
          out.append(text.substr(i, span.first - i));
          out.append(kRedaction);
          count += 1;
          i = span.second;
          continue;
        }
      }
      if (is_bearer_word(text, i)) {
        std::size_t j = i + 6;
        while (j < text.size() && (text[j] == ' ' || text[j] == '\t')) ++j;
        const std::size_t start = j;
        while (j < text.size() && !is_value_stop(text[j])) ++j;
        if (j > start) {
          out.append(text.substr(i, start - i));
          out.append(kRedaction);
          count += 1;
          i = j;
          continue;
        }
      }
      if (looks_like_jwt(text, i)) {
        const std::size_t end = jwt_end(text, i);
        out.append(kRedaction);
        count += 1;
        i = end;
        continue;
      }
    }
    out.push_back(text[i]);
    ++i;
  }
  if (redactions != nullptr) *redactions = count;
  return out;
}

Report build_report(const Source& source) noexcept {
  Report report;
  try {
    report.timestamp_utc = static_cast<std::uint64_t>(std::time(nullptr));
    report.seh_code = source.seh_code;

    std::uint64_t redactions = 0;
    auto text_field = [&redactions](std::string_view in) {
      std::string s = clip(in, kMaxTextChars);
      redact_into(s, redactions);
      return sanitize_utf8(s);
    };
    report.reason = text_field(source.reason);
    report.detail = text_field(source.detail);
    report.build_id = text_field(source.build_id);
    report.thread = text_field(source.thread);

    const std::size_t first_line =
        source.log_tail.size() > kMaxLogLines ? source.log_tail.size() - kMaxLogLines : 0;
    report.log_lines_dropped = first_line;
    report.log_tail.reserve(source.log_tail.size() - first_line);
    for (std::size_t i = first_line; i < source.log_tail.size(); ++i) {
      std::string line = clip(source.log_tail[i], kMaxLogLineChars);
      redact_into(line, redactions);
      report.log_tail.push_back(sanitize_utf8(line));
    }

    const std::size_t first_frame = source.frames.size() > kMaxFrameSamples
                                        ? source.frames.size() - kMaxFrameSamples
                                        : 0;
    report.frames_dropped = first_frame;
    report.frames.assign(source.frames.begin() + static_cast<std::ptrdiff_t>(first_frame),
                         source.frames.end());

    report.replay_snapshot = source.replay_snapshot;
    report.redactions = redactions;

    std::vector<std::uint8_t> probe;
    if (encode(report, probe) == EncodeErrc::too_large && !report.replay_snapshot.empty()) {
      report.replay_snapshot.clear();
      report.replay_dropped = true;
    }
    if (!shrink_log_tail(report)) {
      // Last resort: the tail is empty and the report is still over the cap, so
      // the free text must be what is huge. Clip it and try once more.
      report.detail = clip(report.detail, 256);
      report.reason = clip(report.reason, 256);
      shrink_log_tail(report);
    }
    report.redactions = redactions;
  } catch (...) {
    // A report is the last thing a crashing process does; a failed allocation
    // must still produce something a support engineer can read.
    Report fallback;
    fallback.timestamp_utc = static_cast<std::uint64_t>(std::time(nullptr));
    fallback.reason = "report_out_of_memory";
    fallback.detail = clip(source.reason, 128);
    return fallback;
  }
  return report;
}

EncodeErrc encode(const Report& report, std::vector<std::uint8_t>& out) noexcept {
  try {
    const cbor::Value root = to_cbor(report);
    std::vector<std::uint8_t> bytes;
    const cbor::Error err = cbor::encode(root, bytes);
    if (err != cbor::Error::none) return EncodeErrc::cbor_error;
    if (bytes.size() > kMaxReportBytes) return EncodeErrc::too_large;
    out.insert(out.end(), bytes.begin(), bytes.end());
    return EncodeErrc::none;
  } catch (...) {
    return EncodeErrc::out_of_memory;
  }
}

WriteErrc write_file(const std::string& path, const Report& report) noexcept {
  try {
    std::vector<std::uint8_t> bytes;
    const EncodeErrc enc = encode(report, bytes);
    if (enc == EncodeErrc::too_large) return WriteErrc::too_large;
    if (enc != EncodeErrc::none) return WriteErrc::io_error;

    const std::filesystem::path target(path);
    std::filesystem::path temp(target);
    temp += ".tmp";
    {
      std::ofstream file(temp, std::ios::binary | std::ios::trunc);
      if (!file) return WriteErrc::io_error;
      file.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
      if (!file) return WriteErrc::io_error;
    }
    std::error_code ec;
    std::filesystem::rename(temp, target, ec);
    if (ec) {
      // Windows rename does not replace an existing file.
      std::filesystem::remove(target, ec);
      std::filesystem::rename(temp, target, ec);
      if (ec) {
        std::filesystem::remove(temp, ec);
        return WriteErrc::io_error;
      }
    }
    return WriteErrc::none;
  } catch (...) {
    return WriteErrc::io_error;
  }
}

WriteErrc write_crash_dir(const std::string& dir, const Report& report,
                          std::string* written_path) noexcept {
  if (dir.empty()) return WriteErrc::io_error;
  try {
    const std::filesystem::path path = std::filesystem::path(dir) / "crash.cbor";
    const WriteErrc err = write_file(path.string(), report);
    if (err == WriteErrc::none && written_path != nullptr) *written_path = path.string();
    return err;
  } catch (...) {
    return WriteErrc::io_error;
  }
}

void record_log_line(std::string_view line) noexcept {
  try {
    // A guard, not lock()/unlock(): clip() allocates, and a throw here would
    // otherwise leave the mutex held forever.
    std::lock_guard guard(g_lines_lock);
    const std::uint64_t index = g_line_count.load(std::memory_order_relaxed);
    g_lines[index % kMaxLogLines] = clip(line, kMaxLogLineChars);
    g_line_count.store(index + 1, std::memory_order_release);
  } catch (...) {
  }
}

void record_frame(FrameSample sample) noexcept {
  g_frames_lock.lock();
  const std::uint64_t index = g_frame_count.load(std::memory_order_relaxed);
  g_frames[index % kMaxFrameSamples] = sample;
  g_frame_count.store(index + 1, std::memory_order_release);
  g_frames_lock.unlock();
}

void set_build_id(std::string_view build_id) noexcept {
  try {
    std::lock_guard guard(g_meta_lock);
    g_build_id = clip(build_id, 128);
  } catch (...) {
  }
}

// Handler-reachable reader: see SpinLock. If the lock is owned by the thread
// that crashed, the tail is skipped and `out` is left untouched.
void snapshot_log(std::vector<std::string>& out) noexcept {
  if (!g_lines_lock.try_lock_spin(kReaderSpinLimit)) return;
  std::vector<std::string> lines;
  try {
    const std::uint64_t total = g_line_count.load(std::memory_order_acquire);
    const std::uint64_t count = std::min<std::uint64_t>(total, kMaxLogLines);
    lines.reserve(static_cast<std::size_t>(count));
    for (std::uint64_t i = total - count; i < total; ++i) {
      lines.push_back(g_lines[i % kMaxLogLines]);
    }
  } catch (...) {
    lines.clear();
  }
  g_lines_lock.unlock();
  try {
    out.insert(out.end(), std::make_move_iterator(lines.begin()),
               std::make_move_iterator(lines.end()));
  } catch (...) {
  }
}

// Handler-reachable reader: see SpinLock.
void snapshot_frames(std::vector<FrameSample>& out) noexcept {
  if (!g_frames_lock.try_lock_spin(kReaderSpinLimit)) return;
  const std::uint64_t total = g_frame_count.load(std::memory_order_acquire);
  const std::uint64_t count = std::min<std::uint64_t>(total, kMaxFrameSamples);
  try {
    for (std::uint64_t i = total - count; i < total; ++i) {
      out.push_back(g_frames[i % kMaxFrameSamples]);
    }
  } catch (...) {
  }
  g_frames_lock.unlock();
}

Report report_assertion(std::string_view expression, std::string_view detail) noexcept {
  Source source;
  source.reason = "assertion";
  source.detail = clip(expression, kMaxTextChars);
  if (!detail.empty()) {
    source.detail += " | ";
    source.detail += clip(detail, kMaxTextChars);
  }
  source.thread = thread_text();
  source.build_id = build_id_snapshot();
  snapshot_log(source.log_tail);
  snapshot_frames(source.frames);
  return build_report(source);
}

namespace {

// What the process-wide handler knows when it runs. Shared by the Windows and
// POSIX paths so both produce the same report. Runs on the faulting thread:
// every ring read below is the non-blocking kind (see SpinLock).
void write_from_handler(std::string_view reason, std::string_view detail,
                        std::uint64_t seh_code) noexcept {
  Source source;
  source.reason = std::string(reason);
  source.detail = std::string(detail);
  source.seh_code = seh_code;
  source.thread = thread_text();
  source.build_id = build_id_snapshot();
  snapshot_log(source.log_tail);
  snapshot_frames(source.frames);

  const Report report = build_report(source);
  const std::string dir = crashes_dir();
  if (!dir.empty()) write_crash_dir(dir, report, nullptr);
}

#ifdef _WIN32
LONG WINAPI unhandled_exception_filter(EXCEPTION_POINTERS* info) noexcept {
  const std::uint64_t code = info != nullptr && info->ExceptionRecord != nullptr
                                 ? static_cast<std::uint64_t>(info->ExceptionRecord->ExceptionCode)
                                 : 0;
  write_from_handler(reason_for_exception(code),
                     "exception code 0x" + [code] {
                       char buf[17];
                       std::snprintf(buf, sizeof(buf), "%08llX",
                                     static_cast<unsigned long long>(code));
                       return std::string(buf);
                     }(),
                     code);

  bool want_dump = false;
  if (g_config_lock.try_lock_spin(kReaderSpinLimit)) {
    want_dump = g_config.write_minidump;
    g_config_lock.unlock();
  }
  const std::string dir = crashes_dir();
  if (want_dump && !dir.empty() && info != nullptr) {
    try {
      const std::filesystem::path path = std::filesystem::path(dir) / "crash.dmp";
      HANDLE file = CreateFileW(path.wstring().c_str(), GENERIC_WRITE, 0, nullptr,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
      if (file != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION dump;
        dump.ThreadId = GetCurrentThreadId();
        dump.ExceptionPointers = info;
        dump.ClientPointers = FALSE;
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file,
                          MiniDumpNormal, &dump, nullptr, nullptr);
        CloseHandle(file);
      }
    } catch (...) {
    }
  }
  return EXCEPTION_EXECUTE_HANDLER;
}
#else
void signal_handler(int signal_number) noexcept {
  write_from_handler("signal", std::to_string(signal_number), 0);
  // SA_RESETHAND restored the default action, so re-raising terminates the
  // process with the original signal instead of looping in the handler.
  std::raise(signal_number);
}
#endif

}  // namespace

bool install(const InstallConfig& config) noexcept {
  g_config_lock.lock();
  g_config = config;
  g_config_lock.unlock();
  if (g_installed) return true;
#ifdef _WIN32
  g_previous_filter = SetUnhandledExceptionFilter(&unhandled_exception_filter);
  g_installed = true;
  return true;
#else
  struct sigaction action {};
  action.sa_handler = &signal_handler;
  sigemptyset(&action.sa_mask);
  action.sa_flags = SA_RESETHAND | SA_NODEFER;
  bool ok = true;
  for (std::size_t i = 0; i < 4; ++i) {
    struct sigaction previous {};
    if (sigaction(kFatalSignals[i], &action, &previous) == 0) {
      g_previous[i] = previous;
      g_have_previous[i] = true;
    } else {
      ok = false;
    }
  }
  g_installed = ok;
  return ok;
#endif
}

void uninstall() noexcept {
  if (!g_installed) return;
#ifdef _WIN32
  SetUnhandledExceptionFilter(reinterpret_cast<LPTOP_LEVEL_EXCEPTION_FILTER>(g_previous_filter));
  g_previous_filter = nullptr;
#else
  for (std::size_t i = 0; i < 4; ++i) {
    if (g_have_previous[i]) {
      sigaction(kFatalSignals[i], &g_previous[i], nullptr);
      g_have_previous[i] = false;
    }
  }
#endif
  g_installed = false;
}

}  // namespace poko::crash
