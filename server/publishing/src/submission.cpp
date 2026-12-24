#include "poko/publishing/submission.hpp"

#include <cctype>
#include <fstream>
#include <optional>
#include <utility>
#include <vector>

namespace poko::publishing {

namespace {

// Lowercase hex, no leading zeros; zero renders "0x0".
std::string hex_mask(std::uint32_t mask) {
  static constexpr char kDigits[] = "0123456789abcdef";
  if (mask == 0) return "0x0";
  std::string out = "0x";
  bool started = false;
  for (int shift = 28; shift >= 0; shift -= 4) {
    const int digit = (mask >> shift) & 0xF;
    if (digit != 0 || started) {
      out.push_back(kDigits[digit]);
      started = true;
    }
  }
  return out;
}

std::uint16_t read_u16(std::span<const std::uint8_t> bytes, std::size_t at) {
  return static_cast<std::uint16_t>(bytes[at] | (static_cast<std::uint16_t>(bytes[at + 1]) << 8));
}

std::uint32_t read_u32(std::span<const std::uint8_t> bytes, std::size_t at) {
  return static_cast<std::uint32_t>(bytes[at]) |
         (static_cast<std::uint32_t>(bytes[at + 1]) << 8) |
         (static_cast<std::uint32_t>(bytes[at + 2]) << 16) |
         (static_cast<std::uint32_t>(bytes[at + 3]) << 24);
}

// What the first bytes say the payload is, independent of what it claims.
enum class Container : std::uint8_t { unknown, zip, gzip, pe, elf, macho, script };

Container sniff(std::span<const std::uint8_t> bytes) {
  const auto at = [&](std::size_t index) {
    return index < bytes.size() ? bytes[index] : std::uint8_t{0};
  };
  if (at(0) == 'P' && at(1) == 'K' &&
      ((at(2) == 0x03 && at(3) == 0x04) || (at(2) == 0x05 && at(3) == 0x06) ||
       (at(2) == 0x07 && at(3) == 0x08))) {
    return Container::zip;
  }
  if (at(0) == 0x1F && at(1) == 0x8B) return Container::gzip;
  if (at(0) == 'M' && at(1) == 'Z') return Container::pe;
  if (at(0) == 0x7F && at(1) == 'E' && at(2) == 'L' && at(3) == 'F') return Container::elf;
  if ((at(0) == 0xCF && at(1) == 0xFA && at(2) == 0xED && at(3) == 0xFE) ||
      (at(0) == 0xFE && at(1) == 0xED && at(2) == 0xFA && at(3) == 0xCF) ||
      (at(0) == 0xCA && at(1) == 0xFE && at(2) == 0xBA && at(3) == 0xBE) ||
      (at(0) == 0xBE && at(1) == 0xBA && at(2) == 0xFE && at(3) == 0xCA)) {
    return Container::macho;
  }
  if (at(0) == '#' && at(1) == '!') return Container::script;
  return Container::unknown;
}

bool is_executable(Container container) {
  return container == Container::pe || container == Container::elf ||
         container == Container::macho || container == Container::script;
}

std::string_view container_name(Container container) {
  switch (container) {
    case Container::zip: return "zip";
    case Container::gzip: return "gzip";
    case Container::pe: return "pe executable";
    case Container::elf: return "elf executable";
    case Container::macho: return "macho executable";
    case Container::script: return "script";
    case Container::unknown: return "opaque";
  }
  return "opaque";
}

std::string normalize_media_type(std::string_view value) {
  const std::size_t semicolon = value.find(';');
  if (semicolon != std::string_view::npos) value = value.substr(0, semicolon);
  std::string out;
  out.reserve(value.size());
  for (const char character : value) {
    if (character == ' ' || character == '\t') continue;
    out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(character))));
  }
  return out;
}

bool declares_zip(std::string_view type) {
  return type == "application/zip" || type == "application/x-zip-compressed";
}

bool declares_gzip(std::string_view type) {
  return type == "application/gzip" || type == "application/x-gzip";
}

bool declares_opaque(std::string_view type) {
  return type.empty() || type == "application/octet-stream";
}

// Declared and sniffed types must agree; an unrecognised container is only
// acceptable as an opaque octet stream.
bool content_type_matches(Container container, std::string_view declared) {
  switch (container) {
    case Container::zip: return declares_zip(declared);
    case Container::gzip: return declares_gzip(declared);
    default: return declares_opaque(declared);
  }
}

// Totals from an archive's own metadata; nothing is decompressed here, so a
// bomb is rejected before it can cost the server memory.
struct ArchiveTotals {
  bool malformed{false};
  std::uint64_t uncompressed{};
  std::uint64_t compressed{};
  std::uint32_t entries{};
};

ArchiveTotals zip_totals(std::span<const std::uint8_t> bytes) {
  static constexpr std::uint32_t kEndOfCentralDirectory = 0x06054B50;
  static constexpr std::uint32_t kCentralEntry = 0x02014B50;
  static constexpr std::size_t kEndSize = 22;
  static constexpr std::size_t kCommentLimit = 65535;

  ArchiveTotals totals;
  if (bytes.size() < kEndSize) {
    totals.malformed = true;
    return totals;
  }
  const std::size_t lowest =
      bytes.size() > kEndSize + kCommentLimit ? bytes.size() - kEndSize - kCommentLimit : 0;
  std::optional<std::size_t> end;
  for (std::size_t at = bytes.size() - kEndSize;; --at) {
    if (read_u32(bytes, at) == kEndOfCentralDirectory) {
      end = at;
      break;
    }
    if (at == lowest) break;
  }
  if (!end.has_value()) {
    totals.malformed = true;
    return totals;
  }

  totals.entries = read_u16(bytes, *end + 10);
  const std::uint64_t directory_size = read_u32(bytes, *end + 12);
  const std::uint64_t directory_offset = read_u32(bytes, *end + 16);
  if (directory_offset + directory_size > *end) {
    totals.malformed = true;
    return totals;
  }

  const std::size_t directory_end = static_cast<std::size_t>(directory_offset + directory_size);
  std::size_t at = static_cast<std::size_t>(directory_offset);
  std::uint32_t walked = 0;
  while (at + 46 <= directory_end) {
    if (read_u32(bytes, at) != kCentralEntry) {
      totals.malformed = true;
      return totals;
    }
    const std::uint64_t compressed = read_u32(bytes, at + 20);
    const std::uint64_t uncompressed = read_u32(bytes, at + 24);
    const std::uint64_t stride =
        46ull + read_u16(bytes, at + 28) + read_u16(bytes, at + 30) + read_u16(bytes, at + 32);
    if (at + stride > directory_end) {
      totals.malformed = true;
      return totals;
    }
    totals.compressed += compressed;
    totals.uncompressed += uncompressed;
    ++walked;
    at += static_cast<std::size_t>(stride);
  }
  if (at != directory_end || walked != totals.entries) {
    totals.malformed = true;
    return totals;
  }
  return totals;
}

ArchiveTotals gzip_totals(std::span<const std::uint8_t> bytes) {
  // 10-byte member header plus an 8-byte trailer; ISIZE is the last four bytes
  // and is modulo 2^32, so a stream over 4 GiB can under-report (multi-member
  // streams are likewise not summed).
  ArchiveTotals totals;
  if (bytes.size() < 18) {
    totals.malformed = true;
    return totals;
  }
  totals.uncompressed = read_u32(bytes, bytes.size() - 4);
  totals.compressed = bytes.size();
  totals.entries = 1;
  return totals;
}

struct ScanOutcome {
  RejectionReason reason{RejectionReason::none};
  std::string detail;
};

ScanOutcome scan_payload(const std::filesystem::path& payload_path,
                         std::string_view declared_content_type,
                         const SubmissionPolicy& policy) {
  std::error_code error;
  const std::uintmax_t size = std::filesystem::file_size(payload_path, error);
  if (error) return {RejectionReason::payload_missing, "staged payload is unreadable"};
  if (size > policy.max_payload_bytes) {
    return {RejectionReason::payload_too_large,
            "payload is " + std::to_string(size) + " bytes, limit is " +
                std::to_string(policy.max_payload_bytes)};
  }

  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
  std::ifstream input(payload_path, std::ios::binary);
  if (!input) return {RejectionReason::payload_missing, "staged payload is unreadable"};
  if (!bytes.empty()) {
    input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (static_cast<std::size_t>(input.gcount()) != bytes.size()) {
      return {RejectionReason::payload_missing, "staged payload is unreadable"};
    }
  }

  const std::span<const std::uint8_t> view(bytes);
  const Container container = sniff(view);
  if (is_executable(container)) {
    return {RejectionReason::forbidden_payload_type,
            std::string("payload is a ") + std::string(container_name(container))};
  }

  const std::string declared = normalize_media_type(declared_content_type);
  if (!content_type_matches(container, declared)) {
    return {RejectionReason::content_type_mismatch,
            "declared " + (declared.empty() ? std::string("<none>") : declared) + ", contents are " +
                std::string(container_name(container))};
  }

  if (container == Container::zip || container == Container::gzip) {
    const ArchiveTotals totals =
        container == Container::zip ? zip_totals(view) : gzip_totals(view);
    if (totals.malformed) {
      return {RejectionReason::malformed_archive,
              std::string(container_name(container)) + " archive metadata is malformed"};
    }
    if (totals.entries > policy.max_archive_entries) {
      return {RejectionReason::archive_bomb,
              "archive has " + std::to_string(totals.entries) + " entries, limit is " +
                  std::to_string(policy.max_archive_entries)};
    }
    if (totals.uncompressed > policy.max_uncompressed_bytes) {
      return {RejectionReason::archive_bomb,
              "archive declares " + std::to_string(totals.uncompressed) +
                  " uncompressed bytes, limit is " +
                  std::to_string(policy.max_uncompressed_bytes)};
    }
    const std::uint64_t compressed = totals.compressed == 0 ? 1 : totals.compressed;
    if (totals.uncompressed > compressed * policy.max_compression_ratio) {
      return {RejectionReason::archive_bomb,
              "archive ratio " + std::to_string(totals.uncompressed) + ":" +
                  std::to_string(compressed) + " exceeds " +
                  std::to_string(policy.max_compression_ratio) + ":1"};
    }
  }
  return {};
}

}  // namespace

std::string_view name(RejectionReason reason) {
  switch (reason) {
    case RejectionReason::none: return "none";
    case RejectionReason::malformed_manifest: return "malformed_manifest";
    case RejectionReason::bad_signature: return "bad_signature";
    case RejectionReason::payload_missing: return "payload_missing";
    case RejectionReason::payload_size_mismatch: return "payload_size_mismatch";
    case RejectionReason::payload_hash_mismatch: return "payload_hash_mismatch";
    case RejectionReason::build_failed: return "build_failed";
    case RejectionReason::lock_mismatch: return "lock_mismatch";
    case RejectionReason::determinism_failed: return "determinism_failed";
    case RejectionReason::capability_exceeds_policy: return "capability_exceeds_policy";
    case RejectionReason::payload_too_large: return "payload_too_large";
    case RejectionReason::content_type_mismatch: return "content_type_mismatch";
    case RejectionReason::forbidden_payload_type: return "forbidden_payload_type";
    case RejectionReason::archive_bomb: return "archive_bomb";
    case RejectionReason::malformed_archive: return "malformed_archive";
  }
  return "unknown";
}

std::string_view studio_explanation(RejectionReason reason) {
  switch (reason) {
    case RejectionReason::none: return {};
    case RejectionReason::malformed_manifest:
      return "The signed update manifest could not be read. Regenerate it with the publisher tool.";
    case RejectionReason::bad_signature:
      return "The signature does not match the developer key this package is registered to.";
    case RejectionReason::payload_missing:
      return "The payload named by the manifest was not uploaded, or could not be read.";
    case RejectionReason::payload_size_mismatch:
      return "The uploaded payload is not the size the manifest declares. Re-stage the build and sign again.";
    case RejectionReason::payload_hash_mismatch:
      return "The uploaded payload does not match the manifest's SHA-256. Re-stage the build and sign again.";
    case RejectionReason::payload_too_large:
      return "The payload is larger than the submission limit. Shrink or split the build.";
    case RejectionReason::content_type_mismatch:
      return "The upload's Content-Type does not match the file's contents.";
    case RejectionReason::forbidden_payload_type:
      return "The payload is an executable or a script; upload the packaged game build instead.";
    case RejectionReason::archive_bomb:
      return "The archive expands beyond the size, ratio or entry limit. Rebuild without extreme compression.";
    case RejectionReason::malformed_archive:
      return "The payload starts like an archive but its metadata is invalid. Rebuild the package.";
    case RejectionReason::build_failed:
      return "The project does not build. Fix the errors reported in Studio and submit again.";
    case RejectionReason::lock_mismatch:
      return "mute.lock is missing or does not match the submitted sources. Regenerate it with the Mute build.";
    case RejectionReason::determinism_failed:
      return "A source does not build deterministically. Remove clocks, randomness or unordered iteration from it.";
    case RejectionReason::capability_exceeds_policy:
      return "A source asks for capabilities this package is not allowed to use.";
  }
  return "The submission was rejected.";
}

namespace {

SubmissionDecision reject(RejectionReason reason, std::string detail) {
  SubmissionDecision decision;
  decision.accepted = false;
  decision.reason = reason;
  decision.detail = std::move(detail);
  decision.studio_explanation = std::string(studio_explanation(reason));
  return decision;
}

}  // namespace

SubmissionDecision review_submission(
    const std::string_view signed_manifest_text, const poko::update::TrustAnchor& anchor,
    const std::filesystem::path& payload_path, const std::string_view declared_content_type,
    const poko::mute::Manifest& mute_manifest,
    const std::span<const poko::mute::ProjectSource> sources,
    const std::optional<std::string_view> expected_lock, const SubmissionPolicy& policy) {
  // Gate 1: the signed manifest must parse (CLI-01 canonical form).
  const poko::update::ManifestParse parsed = poko::update::parse_manifest(signed_manifest_text);
  if (!parsed.ok()) {
    return reject(RejectionReason::malformed_manifest, poko::update::manifest_error_name(parsed.error));
  }
  const poko::update::Manifest& manifest = *parsed.manifest;

  // Gate 2: the developer signature must verify against the release anchor.
  if (!poko::update::verify_signature(manifest, anchor)) {
    return reject(RejectionReason::bad_signature, "signature does not verify");
  }

  // Gate 3: the staged payload must stay inside the size limit before it is
  // read or hashed.
  {
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(payload_path, error);
    if (error) return reject(RejectionReason::payload_missing, "staged payload is unreadable");
    if (size > policy.max_payload_bytes) {
      return reject(RejectionReason::payload_too_large,
                    "payload is " + std::to_string(size) + " bytes, limit is " +
                        std::to_string(policy.max_payload_bytes));
    }
  }

  // Gate 4: the staged payload must match size and SHA-256.
  const poko::update::ManifestError payload = poko::update::verify_payload(manifest, payload_path);
  if (payload != poko::update::ManifestError::none) {
    if (payload == poko::update::ManifestError::payload_missing) {
      return reject(RejectionReason::payload_missing, poko::update::manifest_error_name(payload));
    }
    if (payload == poko::update::ManifestError::payload_size_mismatch) {
      return reject(RejectionReason::payload_size_mismatch,
                    poko::update::manifest_error_name(payload));
    }
    if (payload == poko::update::ManifestError::payload_hash_mismatch) {
      return reject(RejectionReason::payload_hash_mismatch,
                    poko::update::manifest_error_name(payload));
    }
    return reject(RejectionReason::malformed_manifest, poko::update::manifest_error_name(payload));
  }

  // Gate 5: malware scan — magic sniffing plus the archive-bomb check.
  const ScanOutcome scan = scan_payload(payload_path, declared_content_type, policy);
  if (scan.reason != RejectionReason::none) return reject(scan.reason, scan.detail);

  // Gate 6: a submission without a canonical mute.lock cannot be reviewed.
  if (!expected_lock.has_value()) {
    return reject(RejectionReason::lock_mismatch, "no mute.lock submitted");
  }

  // Gate 7: the PUB-02 preflight build verdict, lock included.
  const poko::mute::PreflightReport report =
      poko::mute::run_preflight(mute_manifest, sources, expected_lock);
  if (report.build_error != poko::mute::BuildToolError::ok) {
    if (report.build_error == poko::mute::BuildToolError::lock_mismatch) {
      return reject(RejectionReason::lock_mismatch,
                    !report.build_diagnostic.empty()
                        ? report.build_diagnostic
                        : std::string(poko::mute::name(report.build_error)));
    }
    return reject(RejectionReason::build_failed,
                  std::string(poko::mute::name(report.build_error)) + ": " +
                      report.build_diagnostic);
  }

  // Gate 8: per source, in manifest order — parse, determinism, capability.
  for (const auto& source : report.sources) {
    if (!source.parsed) {
      return reject(RejectionReason::build_failed, "source " + source.path + " failed to parse");
    }
    if (!source.determinism.ok()) {
      return reject(RejectionReason::determinism_failed,
                    source.path + ": " + poko::mute::dump_determinism(source.determinism));
    }
    if ((source.capability_mask & ~policy.capability_ceiling) != 0) {
      return reject(RejectionReason::capability_exceeds_policy,
                    "source " + source.path + " capability mask " +
                        hex_mask(source.capability_mask) + " exceeds policy ceiling " +
                        hex_mask(policy.capability_ceiling));
    }
  }

  // Every gate passed: accepted, no detail, no explanation.
  SubmissionDecision accepted;
  accepted.accepted = true;
  accepted.reason = RejectionReason::none;
  return accepted;
}

}  // namespace poko::publishing
