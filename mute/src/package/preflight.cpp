// PUB-02: local build and publish preflight. Build verdict from MUT-55,
// caps and determinism per source from MUT-24/36.
#include "poko/mute/preflight.hpp"

#include "poko/mute/declaration.hpp"
#include "poko/mute/hostcall.hpp"

#include <string>
#include <variant>

namespace poko::mute {

namespace {

std::string caps_line(std::uint32_t mask) {
  std::string out;
  for (const auto& entry : capability_entries) {
    if ((mask & entry.bit) == 0) continue;
    if (!out.empty()) out += ", ";
    out += entry.name;
  }
  if (out.empty()) out = "none";
  return out;
}

void indent_append(std::string& out, const std::string& block) {
  std::size_t start = 0;
  while (start < block.size()) {
    std::size_t end = block.find('\n', start);
    if (end == std::string::npos) end = block.size();
    out += "    ";
    out.append(block, start, end - start);
    out += '\n';
    start = end + 1;
  }
}

}  // namespace

bool PreflightReport::ok() const noexcept {
  if (build_error != BuildToolError::ok) return false;
  for (const auto& source : sources)
    if (!source.ok()) return false;
  return true;
}

PreflightReport run_preflight(const Manifest& manifest,
                              std::span<const ProjectSource> sources,
                              std::optional<std::string_view> expected_lock) {
  PreflightReport report;
  const BuildResult built = build_project(manifest, sources, expected_lock);
  report.build_error = built.error;
  report.build_diagnostic = built.diagnostic;
  if (built.ok()) {
    report.lock_text = built.lock_text;
    report.package_count = built.packages.size();
  }
  report.sources.reserve(sources.size());
  for (const auto& source : sources) {
    PreflightSourceReport entry;
    entry.path = source.path;
    entry.identity = declared_identity(source.source, entry.package_name, entry.package_version);
    DeclarationResult parsed = parse_declarations(source.source);
    if (const auto* ast = std::get_if<DeclarationAst>(&parsed)) {
      entry.parsed = true;
      entry.determinism = analyze_determinism(*ast);
      entry.capability_mask = program_capability_mask(*ast);
    }
    report.sources.push_back(std::move(entry));
  }
  return report;
}

std::string dump_preflight(const PreflightReport& report) {
  std::string out = "preflight report\n";
  if (report.build_error == BuildToolError::ok) {
    out += "build: ok " + std::to_string(report.package_count) + " package(s)\n";
  } else {
    out += "build: " + std::string(name(report.build_error));
    if (!report.build_diagnostic.empty()) out += ' ' + report.build_diagnostic;
    out += '\n';
  }
  for (const auto& source : report.sources) {
    out += "source: " + source.path + '\n';
    if (!source.package_name.empty()) {
      out += "  package: " + source.package_name + '@' + source.package_version + '\n';
    }
    if (!source.identity) out += "  identity: undeclared\n";
    if (!source.parsed) {
      out += "  parse: failed\n";
      continue;
    }
    out += "  caps: " + caps_line(source.capability_mask) + '\n';
    if (source.determinism.ok()) {
      out += "  determinism: ok\n";
    } else {
      out += "  determinism: " + std::to_string(source.determinism.diagnostics.size()) +
             " diagnostic(s)\n";
      indent_append(out, dump_determinism(source.determinism));
    }
  }
  out += report.ok() ? "preflight: ok\n" : "preflight: failed\n";
  return out;
}

}  // namespace poko::mute
