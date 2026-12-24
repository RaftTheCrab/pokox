// PUB-03: the submission gate verifies the developer signature and re-runs
// every gate server-side. A well-formed signed submission is accepted; each
// tampered or malformed part is rejected with the gate that caught it.
#include "poko/publishing/submission.hpp"

#include "poko/mute/hostcall.hpp"
#include "poko/mute/preflight.hpp"
#include "poko/publish/signing.hpp"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace {

int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
      ++failures;                                                 \
    }                                                             \
  } while (0)

using poko::mute::Manifest;
using poko::mute::ProjectSource;
using poko::mute::run_preflight;
using poko::publish::DeveloperKey;
using poko::publish::generate_key;
using poko::publish::sign_manifest;
using poko::publishing::RejectionReason;
using poko::publishing::SubmissionDecision;
using poko::publishing::SubmissionPolicy;
using poko::publishing::review_submission;
using poko::publishing::name;
using poko::publishing::studio_explanation;
using poko::update::TrustAnchor;

void write_file(const std::filesystem::path& path, std::string_view bytes) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary);
  out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

struct TempRoot {
  std::filesystem::path path;

  TempRoot() {
    path = std::filesystem::temp_directory_path() /
           ("poko-pub3-test-" + std::to_string(GetCurrentProcessId()) + "-" +
            std::to_string(reinterpret_cast<std::uintptr_t>(&failures)));
    std::error_code error;
    std::filesystem::remove_all(path, error);
    std::filesystem::create_directories(path);
  }

  ~TempRoot() {
    std::error_code error;
    std::filesystem::remove_all(path, error);
  }
};

const char* kDepSource =
    "package \"sample/dep\" version \"CalmOtter\"\n"
    "fn value() -> i32 { return 7; }\n";

// The good project: two packages, the entry declares Net and Time.
const Manifest& good_manifest() {
  static const Manifest manifest{"sample", "V1?", {"app.mute", "dep.mute"}};
  return manifest;
}

std::vector<ProjectSource> good_sources() {
  return {
      {"app.mute",
       "package \"sample\" version \"V1?\"\n"
       "allow: Net, Time\n"
       "import \"pkg://sample/dep@CalmOtter\" as dep\n"
       "fn main() -> i32 { return dep.value(); }\n"},
      {"dep.mute", kDepSource},
  };
}

// A signed, staged, locked submission. Each test varies one part.
struct Submission {
  std::string manifest_text;
  TrustAnchor anchor;
  DeveloperKey key;
  std::filesystem::path payload_path;
  std::string content_type = "application/octet-stream";
  Manifest mute_manifest{"sample", "V1?", {"app.mute", "dep.mute"}};
  std::vector<ProjectSource> sources;
  std::optional<std::string> lock;
  std::uint32_t ceiling = poko::mute::capability_net | poko::mute::capability_time;
  std::uint64_t max_payload_bytes = 256ull * 1024 * 1024;
  std::uint64_t max_uncompressed_bytes = 1024ull * 1024 * 1024;
  std::uint32_t max_compression_ratio = 200;
};

std::optional<Submission> make_submission(const TempRoot& temp) {
  Submission submission;
  submission.sources = good_sources();
  if (!generate_key(submission.key)) return std::nullopt;
  submission.anchor.xy = submission.key.public_xy;

  submission.payload_path = temp.path / "pkg" / "sample.pkx";
  write_file(submission.payload_path, "pokox-sample-payload\n");
  const auto text = sign_manifest(submission.key, "1.0.0", "pkg/sample.pkx",
                                  submission.payload_path);
  if (!text.has_value()) return std::nullopt;
  submission.manifest_text = *text;

  const auto bootstrap =
      run_preflight(submission.mute_manifest, submission.sources, std::nullopt);
  if (!bootstrap.ok() || bootstrap.lock_text.empty()) return std::nullopt;
  submission.lock = bootstrap.lock_text;
  return submission;
}

// Re-signs the manifest over whatever bytes are staged now.
bool re_sign(Submission& submission) {
  const auto text =
      sign_manifest(submission.key, "1.0.0", "pkg/sample.pkx", submission.payload_path);
  if (!text.has_value()) return false;
  submission.manifest_text = *text;
  return true;
}

SubmissionDecision review(const Submission& submission) {
  const SubmissionPolicy policy{submission.ceiling, submission.max_payload_bytes,
                                submission.max_uncompressed_bytes, 100'000u,
                                submission.max_compression_ratio};
  return review_submission(submission.manifest_text, submission.anchor, submission.payload_path,
                           submission.content_type, submission.mute_manifest, submission.sources,
                           submission.lock, policy);
}

void append_u16(std::string& out, std::uint16_t value) {
  out.push_back(static_cast<char>(value & 0xFF));
  out.push_back(static_cast<char>((value >> 8) & 0xFF));
}

void append_u32(std::string& out, std::uint32_t value) {
  out.push_back(static_cast<char>(value & 0xFF));
  out.push_back(static_cast<char>((value >> 8) & 0xFF));
  out.push_back(static_cast<char>((value >> 16) & 0xFF));
  out.push_back(static_cast<char>((value >> 24) & 0xFF));
}

// A stored ZIP with one entry whose central directory declares
// `compressed`/`uncompressed` and whose local data is only `compressed` bytes.
std::string make_zip(std::uint32_t compressed, std::uint32_t uncompressed) {
  const std::string entry = "payload.bin";
  std::string out;
  out += "PK\x03\x04";
  append_u16(out, 20);
  append_u16(out, 0);
  append_u16(out, 0);
  append_u16(out, 0);
  append_u16(out, 0);
  append_u32(out, 0);
  append_u32(out, compressed);
  append_u32(out, uncompressed);
  append_u16(out, static_cast<std::uint16_t>(entry.size()));
  append_u16(out, 0);
  out += entry;
  out.append(compressed, '\0');

  const std::size_t directory_offset = out.size();
  out += "PK\x01\x02";
  append_u16(out, 20);
  append_u16(out, 20);
  append_u16(out, 0);
  append_u16(out, 0);
  append_u16(out, 0);
  append_u16(out, 0);
  append_u32(out, 0);
  append_u32(out, compressed);
  append_u32(out, uncompressed);
  append_u16(out, static_cast<std::uint16_t>(entry.size()));
  append_u16(out, 0);
  append_u16(out, 0);
  append_u16(out, 0);
  append_u16(out, 0);
  append_u32(out, 0);
  append_u32(out, 0);
  out += entry;
  const std::size_t directory_size = out.size() - directory_offset;

  out += "PK\x05\x06";
  append_u16(out, 0);
  append_u16(out, 0);
  append_u16(out, 1);
  append_u16(out, 1);
  append_u32(out, static_cast<std::uint32_t>(directory_size));
  append_u32(out, static_cast<std::uint32_t>(directory_offset));
  append_u16(out, 0);
  return out;
}

void good_submission_is_accepted() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;
  const SubmissionDecision decision = review(*submission);
  CHECK(decision.accepted);
  CHECK(decision.reason == RejectionReason::none);
  CHECK(decision.detail.empty());
}

void tampered_manifest_is_rejected() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;
  std::string tampered = submission->manifest_text;
  const std::size_t at = tampered.find("version 1.0.0");
  CHECK(at != std::string::npos);
  if (at == std::string::npos) return;
  tampered.replace(at, 13, "version 1.0.1");
  submission->manifest_text = tampered;

  const SubmissionDecision decision = review(*submission);
  CHECK(!decision.accepted);
  CHECK(decision.reason == RejectionReason::bad_signature);
}

void wrong_key_is_rejected() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;

  // Re-sign the same payload with a different key, keep the first anchor.
  DeveloperKey other;
  CHECK(generate_key(other));
  const auto text = sign_manifest(other, "1.0.0", "pkg/sample.pkx", submission->payload_path);
  CHECK(text.has_value());
  if (!text.has_value()) return;
  submission->manifest_text = *text;

  const SubmissionDecision decision = review(*submission);
  CHECK(!decision.accepted);
  CHECK(decision.reason == RejectionReason::bad_signature);
}

void garbage_manifest_is_rejected() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;
  submission->manifest_text = "not a manifest\n";

  const SubmissionDecision decision = review(*submission);
  CHECK(!decision.accepted);
  CHECK(decision.reason == RejectionReason::malformed_manifest);
}

void payload_hash_mismatch() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;

  // Flip one byte in place: same size, different content.
  std::string bytes = "pokox-sample-payload\n";
  bytes[0] = 'P';
  write_file(submission->payload_path, bytes);

  const SubmissionDecision decision = review(*submission);
  CHECK(!decision.accepted);
  CHECK(decision.reason == RejectionReason::payload_hash_mismatch);
}

void payload_size_mismatch() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;
  write_file(submission->payload_path, "pokox-sample-payload-but-longer\n");

  const SubmissionDecision decision = review(*submission);
  CHECK(!decision.accepted);
  CHECK(decision.reason == RejectionReason::payload_size_mismatch);
}

void missing_payload_is_rejected() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;
  std::error_code ignored;
  std::filesystem::remove(submission->payload_path, ignored);

  const SubmissionDecision decision = review(*submission);
  CHECK(!decision.accepted);
  CHECK(decision.reason == RejectionReason::payload_missing);
}

void missing_lock_is_rejected() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;
  submission->lock = std::nullopt;

  const SubmissionDecision decision = review(*submission);
  CHECK(!decision.accepted);
  CHECK(decision.reason == RejectionReason::lock_mismatch);
}

void wrong_lock_is_rejected() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;
  CHECK(submission->lock.has_value());
  if (!submission->lock.has_value()) return;
  submission->lock->replace(submission->lock->size() / 2, 1, "X");

  const SubmissionDecision decision = review(*submission);
  CHECK(!decision.accepted);
  CHECK(decision.reason == RejectionReason::lock_mismatch);
}

void nondeterministic_source_is_rejected() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;

  // A wide ceiling so the capability gate cannot fire before determinism.
  submission->ceiling = 0xFFFFFFFFu;
  submission->sources = {
      {"app.mute",
       "package \"sample\" version \"V1?\"\n"
       "fn main() -> i32 { return now(); }\n"},
  };
  submission->mute_manifest = {"sample", "V1?", {"app.mute"}};
  const auto bootstrap = run_preflight(submission->mute_manifest, submission->sources, std::nullopt);
  CHECK(bootstrap.build_error == poko::mute::BuildToolError::ok);
  if (bootstrap.build_error != poko::mute::BuildToolError::ok) return;
  submission->lock = bootstrap.lock_text;

  const SubmissionDecision decision = review(*submission);
  CHECK(!decision.accepted);
  CHECK(decision.reason == RejectionReason::determinism_failed);
  CHECK(decision.detail.find("app.mute") != std::string::npos);
}

void capability_over_ceiling_is_rejected() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;
  submission->ceiling = 0;

  const SubmissionDecision decision = review(*submission);
  CHECK(!decision.accepted);
  CHECK(decision.reason == RejectionReason::capability_exceeds_policy);
  CHECK(decision.detail.find("app.mute") != std::string::npos);
}

void unknown_capability_is_rejected() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;

  submission->sources = {
      {"app.mute",
       "package \"sample\" version \"V1?\"\n"
       "allow: Net, Telepathy\n"
       "fn main() -> i32 { return 0; }\n"},
  };
  submission->mute_manifest = {"sample", "V1?", {"app.mute"}};
  submission->ceiling = 0xFFFFFFFFu;
  const auto bootstrap = run_preflight(submission->mute_manifest, submission->sources, std::nullopt);
  CHECK(bootstrap.build_error == poko::mute::BuildToolError::ok);
  if (bootstrap.build_error != poko::mute::BuildToolError::ok) return;
  submission->lock = bootstrap.lock_text;

  const SubmissionDecision decision = review(*submission);
  CHECK(!decision.accepted);
  CHECK(decision.reason == RejectionReason::determinism_failed);
  CHECK(!decision.detail.empty());
}

void payload_over_limit_is_rejected() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;
  submission->max_payload_bytes = 8;

  const SubmissionDecision decision = review(*submission);
  CHECK(!decision.accepted);
  CHECK(decision.reason == RejectionReason::payload_too_large);
  CHECK(!decision.studio_explanation.empty());
}

void content_type_mismatch_is_rejected() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;
  submission->content_type = "application/zip";

  const SubmissionDecision decision = review(*submission);
  CHECK(!decision.accepted);
  CHECK(decision.reason == RejectionReason::content_type_mismatch);
  CHECK(decision.detail.find("opaque") != std::string::npos);
}

void executable_payload_is_rejected() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;
  write_file(submission->payload_path, std::string("MZ\x90\x00", 4) + std::string(60, '\0'));
  CHECK(re_sign(*submission));

  const SubmissionDecision decision = review(*submission);
  CHECK(!decision.accepted);
  CHECK(decision.reason == RejectionReason::forbidden_payload_type);
}

void zip_payload_is_accepted() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;
  write_file(submission->payload_path, make_zip(32, 32));
  submission->content_type = "application/zip";
  CHECK(re_sign(*submission));

  const SubmissionDecision decision = review(*submission);
  CHECK(decision.accepted);
  CHECK(decision.reason == RejectionReason::none);
  CHECK(decision.studio_explanation.empty());
}

void zip_declared_as_opaque_is_rejected() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;
  write_file(submission->payload_path, make_zip(32, 32));
  CHECK(re_sign(*submission));

  const SubmissionDecision decision = review(*submission);
  CHECK(!decision.accepted);
  CHECK(decision.reason == RejectionReason::content_type_mismatch);
  CHECK(decision.detail.find("zip") != std::string::npos);
}

void zip_bomb_is_rejected() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;
  write_file(submission->payload_path, make_zip(16, 2u * 1024u * 1024u * 1024u));
  submission->content_type = "application/zip";
  CHECK(re_sign(*submission));

  const SubmissionDecision decision = review(*submission);
  CHECK(!decision.accepted);
  CHECK(decision.reason == RejectionReason::archive_bomb);
  CHECK(decision.detail.find("uncompressed") != std::string::npos);
}

void zip_ratio_bomb_is_rejected() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;
  write_file(submission->payload_path, make_zip(4, 400));
  submission->content_type = "application/zip";
  submission->max_compression_ratio = 2;
  CHECK(re_sign(*submission));

  const SubmissionDecision decision = review(*submission);
  CHECK(!decision.accepted);
  CHECK(decision.reason == RejectionReason::archive_bomb);
  CHECK(decision.detail.find("ratio") != std::string::npos);
}

void truncated_zip_is_rejected() {
  TempRoot temp;
  auto submission = make_submission(temp);
  CHECK(submission.has_value());
  if (!submission.has_value()) return;
  std::string zip = make_zip(32, 32);
  zip.resize(zip.size() - 10);
  write_file(submission->payload_path, zip);
  submission->content_type = "application/zip";
  CHECK(re_sign(*submission));

  const SubmissionDecision decision = review(*submission);
  CHECK(!decision.accepted);
  CHECK(decision.reason == RejectionReason::malformed_archive);
  CHECK(!decision.studio_explanation.empty());
}

void every_rejection_has_an_explanation() {
  CHECK(studio_explanation(RejectionReason::none).empty());
  for (std::uint8_t value = 1; value <= 14; ++value) {
    CHECK(!studio_explanation(static_cast<RejectionReason>(value)).empty());
  }
  CHECK(!studio_explanation(static_cast<RejectionReason>(200)).empty());
}

void name_strings_are_total() {
  CHECK(name(RejectionReason::none) == "none");
  CHECK(name(RejectionReason::bad_signature) == "bad_signature");
  CHECK(name(RejectionReason::malformed_archive) == "malformed_archive");
  for (const unsigned int raw_value : {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 11u, 12u, 13u,
                                        14u}) {
    CHECK(!name(static_cast<RejectionReason>(raw_value)).empty());
  }
  CHECK(name(static_cast<RejectionReason>(200)) == "unknown");
}

}  // namespace

int main() {
  good_submission_is_accepted();
  tampered_manifest_is_rejected();
  wrong_key_is_rejected();
  garbage_manifest_is_rejected();
  payload_hash_mismatch();
  payload_size_mismatch();
  missing_payload_is_rejected();
  missing_lock_is_rejected();
  wrong_lock_is_rejected();
  nondeterministic_source_is_rejected();
  capability_over_ceiling_is_rejected();
  unknown_capability_is_rejected();
  payload_over_limit_is_rejected();
  content_type_mismatch_is_rejected();
  executable_payload_is_rejected();
  zip_payload_is_accepted();
  zip_declared_as_opaque_is_rejected();
  zip_bomb_is_rejected();
  zip_ratio_bomb_is_rejected();
  truncated_zip_is_rejected();
  every_rejection_has_an_explanation();
  name_strings_are_total();
  if (failures > 0) {
    std::fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
  }
  return 0;
}
