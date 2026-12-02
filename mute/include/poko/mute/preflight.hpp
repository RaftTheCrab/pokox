#pragma once

#include "poko/mute/build_tool.hpp"
#include "poko/mute/determinism.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace poko::mute {

// PUB-02: local build and publish preflight. Runs the MUT-55 local build
// (manifest, sources, canonical mute.lock), then the MUT-24 determinism and
// capability analysis on every listed source. The report is what Studio shows
// before upload: each package's `allow:` capability ceiling (caps) and every
// determinism diagnostic, plus the lock verdict. No registry, upload or
// signing here; those stay in PUB-01/PUB-03.
struct PreflightSourceReport {
  std::string path;                 // source path as listed in the manifest
  std::string package_name;         // declared identity, empty if undeclared
  std::string package_version;
  std::uint32_t capability_mask{};  // allow: ceiling as a mask (MUT-36)
  DeterminismResult determinism;
  bool parsed{false};               // false = declaration parse failed
  bool identity{true};              // false = package/version declaration missing
  [[nodiscard]] bool ok() const noexcept { return parsed && identity && determinism.ok(); }
};

struct PreflightReport {
  BuildToolError build_error{BuildToolError::ok};
  std::string build_diagnostic;
  std::string lock_text;            // canonical lock from the build when ok
  std::size_t package_count{};
  std::vector<PreflightSourceReport> sources;
  [[nodiscard]] bool ok() const noexcept;
};

// Runs the build and the per-source analysis. Analysis runs even when the
// build fails so one preflight shows every problem at once.
[[nodiscard]] PreflightReport run_preflight(const Manifest& manifest,
                                            std::span<const ProjectSource> sources,
                                            std::optional<std::string_view> expected_lock);

// Deterministic human-readable report: one caps line and one determinism
// verdict per source, the build verdict, then "preflight: ok" or
// "preflight: failed". Ends with a newline.
[[nodiscard]] std::string dump_preflight(const PreflightReport& report);

}  // namespace poko::mute
