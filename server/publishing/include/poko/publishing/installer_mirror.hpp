// VER-12: R2 installer mirror. Every client installer is published to GitHub
// Releases and mirrored to R2 under its content hash (`r2://poko-games/
// installers/<sha256>/<name>`), so a GitHub outage still serves the binary.
// The fetch plan tries GitHub first, then the mirror; whichever source answers
// still goes through VER-11's signature-and-hash gate, so a mirror cannot
// serve a different binary than the signed descriptor names. The transport is
// injected: this module owns the ordering, the fallback decision and the
// per-source audit trail.
#pragma once

#include "poko/publishing/installer_verify.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::publishing {

enum class InstallerSource : std::uint8_t { github, r2_mirror };

[[nodiscard]] inline const char* installer_source_name(InstallerSource source) {
  return source == InstallerSource::github ? "github" : "r2_mirror";
}

struct MirrorLocation {
  std::string github_url;
  std::string mirror_url;
};

// Deterministic mirror key: the bare content hash then the asset name, so the
// same bytes published under two words are stored once (PUB-04's rule).
[[nodiscard]] inline std::string r2_installer_key(std::string_view sha256,
                                                  std::string_view asset_name) {
  std::string key = "installers/";
  key.append(sha256);
  key.push_back('/');
  key.append(asset_name);
  return key;
}

[[nodiscard]] inline std::string r2_installer_uri(std::string_view sha256,
                                                  std::string_view asset_name) {
  return "r2://poko-games/" + r2_installer_key(sha256, asset_name);
}

// Download outcome per source; `bytes` is empty when the source failed.
struct FetchOutcome {
  bool reachable{false};
  std::vector<std::uint8_t> bytes;
};

using InstallerFetcher = std::function<FetchOutcome(InstallerSource, std::string_view url)>;

struct FetchAttempt {
  InstallerSource source{InstallerSource::github};
  bool reachable{false};
  InstallerVerifyError verify{InstallerVerifyError::none};
};

enum class MirrorFetchError : std::uint8_t {
  none,
  malformed_descriptor,
  all_sources_failed,  // nothing reachable, or every reachable copy failed VER-11
};

struct MirrorFetchResult {
  MirrorFetchError error{MirrorFetchError::none};
  std::optional<InstallerSource> served_by;
  std::vector<std::uint8_t> bytes;
  std::vector<FetchAttempt> attempts;

  [[nodiscard]] bool ok() const { return error == MirrorFetchError::none; }
};

// GitHub first, mirror second. A reachable source whose bytes fail VER-11 is
// recorded and skipped, never installed; the next source is tried.
[[nodiscard]] inline MirrorFetchResult fetch_installer_with_fallback(
    const InstallerDescriptor& descriptor, const MirrorLocation& location,
    const InstallerFetcher& fetch, const SignatureVerifier& verifier) {
  MirrorFetchResult result;
  if (!well_formed(descriptor) || !fetch) {
    result.error = MirrorFetchError::malformed_descriptor;
    return result;
  }

  const std::pair<InstallerSource, std::string_view> order[] = {
      {InstallerSource::github, location.github_url},
      {InstallerSource::r2_mirror, location.mirror_url},
  };

  for (const auto& [source, url] : order) {
    FetchAttempt attempt;
    attempt.source = source;
    if (url.empty()) {
      result.attempts.push_back(attempt);
      continue;
    }
    FetchOutcome outcome = fetch(source, url);
    attempt.reachable = outcome.reachable;
    if (!outcome.reachable) {
      result.attempts.push_back(attempt);
      continue;
    }
    attempt.verify = verify_installer(descriptor, outcome.bytes, verifier);
    result.attempts.push_back(attempt);
    if (should_install(attempt.verify)) {
      result.served_by = source;
      result.bytes = std::move(outcome.bytes);
      return result;
    }
  }

  result.error = MirrorFetchError::all_sources_failed;
  return result;
}

}  // namespace poko::publishing
