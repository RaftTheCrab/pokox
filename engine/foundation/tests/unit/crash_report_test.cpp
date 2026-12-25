#include "poko/foundation/crash.hpp"
#include "poko/foundation/cbor.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

using poko::cbor::Member;
using poko::cbor::Type;
using poko::cbor::Value;
using poko::crash::EncodeErrc;
using poko::crash::FrameSample;
using poko::crash::Report;
using poko::crash::Source;
using poko::crash::WriteErrc;

int g_failures = 0;

void check(bool condition, const char* what) {
  if (!condition) {
    ++g_failures;
    std::cerr << "FAIL: " << what << "\n";
  }
}

bool contains(const std::string& haystack, const std::string& needle) {
  return haystack.find(needle) != std::string::npos;
}

std::string as_text(const std::vector<std::uint8_t>& bytes) {
  return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

const Value* member(const Value& map, const char* key) {
  for (const Member& m : map.entries) {
    if (m.first.type == Type::text && m.first.string.has_value() &&
        *m.first.string == key) {
      return &m.second;
    }
  }
  return nullptr;
}

void test_redacts_credentials() {
  const std::string bearer =
      "Authorization: Bearer eyJhbGciOiJIUzI1NiJ9.eyJzdWIiOiIxIn0.c2lnbmF0dXJl";
  const std::string out = poko::crash::redact(bearer);
  check(!contains(out, "eyJhbGci"), "bearer token body is gone");
  check(contains(out, "Authorization"), "authorization key is kept");
  check(contains(out, "[redacted]"), "replacement marker is present");

  check(!contains(poko::crash::redact("wallet_token=abc123 rest"), "abc123"),
        "wallet_token value is gone");
  check(!contains(poko::crash::redact("access_token: \"s3cr3t\""), "s3cr3t"),
        "quoted access_token value is gone");
  check(!contains(poko::crash::redact("password=hunter2"), "hunter2"),
        "password value is gone");
  check(!contains(poko::crash::redact("api_key=xyzzy"), "xyzzy"),
        "api_key value is gone");
  check(!contains(poko::crash::redact(R"({"refresh_token":"json-secret"})"), "json-secret"),
        "a JSON-shaped token field is redacted");
  check(!contains(poko::crash::redact("session_token=aa11bb22;"), "aa11bb22"),
        "token value stops at the separator");
  check(!contains(poko::crash::redact("auth eyJhbGciOiJIUzI1NiJ9.eyJzdWIiOiIxIn0.c2ln"),
                  "eyJhbGci"),
        "a bare JWT is redacted");

  // A key that merely ends in "token" is not a token field.
  check(contains(poko::crash::redact("mytoken=keepme"), "keepme"),
        "a non-field name is left alone");
  // Nothing secret means nothing changes.
  const std::string plain = "[info] frame 60 fps=60 level=info";
  check(poko::crash::redact(plain) == plain, "plain log line is unchanged");

  std::uint64_t count = 0;
  poko::crash::redact("token=a access_token=b password=c", &count);
  check(count == 3, "redaction count matches the fields replaced");
}

void test_redacts_chat() {
  check(!contains(poko::crash::redact("chat_message=\"hello there\""), "hello there"),
        "quoted chat value is gone");
  check(!contains(poko::crash::redact("player_chat: gg wp"), "gg wp"),
        "unquoted chat value is gone");
  check(!contains(poko::crash::redact("whisper=psst"), "psst"),
        "whisper value is gone");
}

void test_report_trims_and_redacts() {
  Source source;
  source.reason = "unhandled_exception";
  source.detail = "exception code 0xC0000005";
  source.build_id = "build-1234";
  source.thread = "4242";
  source.seh_code = 0xC0000005ull;
  for (int i = 0; i < 1005; ++i) {
    source.log_tail.push_back("line " + std::to_string(i));
  }
  source.log_tail.push_back("wallet_token=supersecret");
  for (int i = 0; i < 70; ++i) {
    FrameSample frame;
    frame.cpu_ms = 16.0 + i;
    frame.gpu_ms = 8.0;
    source.frames.push_back(frame);
  }

  const Report report = poko::crash::build_report(source);
  check(report.log_tail.size() == poko::crash::kMaxLogLines, "log tail capped at 1000");
  check(report.log_lines_dropped == 6, "six oldest lines dropped");
  check(report.frames.size() == poko::crash::kMaxFrameSamples, "frames capped at 60");
  check(report.frames_dropped == 10, "ten oldest frames dropped");
  check(report.frames.back().cpu_ms == 85.0, "newest frame is kept");
  check(report.redactions >= 1, "the token line was redacted");
  check(report.timestamp_utc != 0, "timestamp is stamped");

  std::vector<std::uint8_t> bytes;
  check(poko::crash::encode(report, bytes) == EncodeErrc::none, "report encodes");
  const std::string raw = as_text(bytes);
  check(!contains(raw, "supersecret"), "encoded report carries no token");

  const poko::cbor::Result decoded = poko::cbor::decode(raw);
  check(decoded.error == poko::cbor::Error::none, "encoded report decodes");
  check(decoded.value.type == Type::map, "report root is a map");
  const Value* reason = member(decoded.value, "reason");
  check(reason != nullptr && reason->type == Type::text &&
            *reason->string == "unhandled_exception",
        "reason survives a round trip");
  const Value* code = member(decoded.value, "exceptionCode");
  check(code != nullptr && code->u == 0xC0000005ull, "exception code survives");
  const Value* lines = member(decoded.value, "logTail");
  check(lines != nullptr && lines->type == Type::array &&
            lines->items.size() == poko::crash::kMaxLogLines,
        "log tail size survives");
  const Value* frames = member(decoded.value, "frames");
  check(frames != nullptr && frames->items.size() == poko::crash::kMaxFrameSamples,
        "frame count survives");
}

void test_oversize_replay_is_dropped() {
  Source source;
  source.reason = "assertion";
  source.detail = "x > 0";
  source.replay_snapshot.assign(poko::crash::kMaxReportBytes + 1024, 0x5A);

  const Report report = poko::crash::build_report(source);
  check(report.replay_dropped, "an oversized replay snapshot is dropped");
  check(report.replay_snapshot.empty(), "the dropped snapshot leaves nothing behind");
  std::vector<std::uint8_t> bytes;
  check(poko::crash::encode(report, bytes) == EncodeErrc::none,
        "the trimmed report still encodes");
  check(bytes.size() <= poko::crash::kMaxReportBytes, "the report fits the 10 MB cap");
}

void test_invalid_utf8_is_replaced() {
  Source source;
  source.reason = "signal";
  source.detail = std::string("bad \xFF\xFE byte");
  source.log_tail.push_back(std::string("raw \xC3 byte"));
  const Report report = poko::crash::build_report(source);
  std::vector<std::uint8_t> bytes;
  check(poko::crash::encode(report, bytes) == EncodeErrc::none,
        "a report with invalid UTF-8 still encodes");
  check(poko::cbor::decode(as_text(bytes)).error == poko::cbor::Error::none,
        "and still decodes");
}

void test_write_crash_dir() {
  const std::filesystem::path dir =
      std::filesystem::temp_directory_path() /
      ("pokox_crash_test_" + std::to_string(static_cast<long long>(std::rand())));
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  check(!ec, "temp crashes directory is created");

  Source source;
  source.reason = "unhandled_exception";
  source.log_tail.push_back("firebase_token=leaky-token-value");
  const Report report = poko::crash::build_report(source);

  std::string written;
  check(poko::crash::write_crash_dir(dir.string(), report, &written) == WriteErrc::none,
        "crash.cbor is written");
  check(std::filesystem::exists(written), "the written path exists");
  check(!std::filesystem::exists(written + ".tmp"), "no temp file is left behind");

  std::string contents;
  {
    std::ifstream file(written, std::ios::binary);
    contents.assign((std::istreambuf_iterator<char>(file)),
                    std::istreambuf_iterator<char>());
  }
  check(!contents.empty(), "the file is not empty");
  check(!contains(contents, "leaky-token-value"), "the file carries no token");
  check(poko::cbor::decode(contents).error == poko::cbor::Error::none,
        "the file is valid CBOR");

  const Report second = poko::crash::build_report(source);
  check(poko::crash::write_crash_dir(dir.string(), second) == WriteErrc::none,
        "writing over an existing report succeeds");

  std::filesystem::remove_all(dir, ec);
}

void test_live_rings() {
  for (int i = 0; i < 1005; ++i) {
    poko::crash::record_log_line("ring line " + std::to_string(i));
  }
  std::vector<std::string> lines;
  poko::crash::snapshot_log(lines);
  check(lines.size() == poko::crash::kMaxLogLines, "ring keeps the last 1000 lines");
  check(lines.front() == "ring line 5", "ring drops the oldest line");
  check(lines.back() == "ring line 1004", "ring keeps the newest line");

  for (int i = 0; i < 65; ++i) {
    FrameSample frame;
    frame.cpu_ms = static_cast<double>(i);
    poko::crash::record_frame(frame);
  }
  std::vector<FrameSample> frames;
  poko::crash::snapshot_frames(frames);
  check(frames.size() == poko::crash::kMaxFrameSamples, "ring keeps 60 frames");
  check(frames.back().cpu_ms == 64.0, "ring keeps the newest frame");

  poko::crash::set_build_id("build-ring");
  const Report report = poko::crash::report_assertion("iters > 0", "loop invariant");
  check(report.reason == "assertion", "an assertion report uses the crash format");
  check(contains(report.detail, "iters > 0"), "the assertion expression is recorded");
  check(report.build_id == "build-ring", "the build id is recorded");
  check(report.log_tail.size() == poko::crash::kMaxLogLines,
        "an assertion report carries the log ring");
}

}  // namespace

int main() {
  test_redacts_credentials();
  test_redacts_chat();
  test_report_trims_and_redacts();
  test_oversize_replay_is_dropped();
  test_invalid_utf8_is_replaced();
  test_write_crash_dir();
  test_live_rings();
  if (g_failures != 0) {
    std::cerr << "crash_report_test: " << g_failures << " check(s) failed\n";
    return 1;
  }
  std::cout << "crash_report_test: all checks passed\n";
  return 0;
}
