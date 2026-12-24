// PUB-02: preflight report shows caps and determinism per source, plus the
// MUT-55 build verdict.
#include "poko/mute/preflight.hpp"

#include "poko/mute/hostcall.hpp"

#include <iostream>
#include <optional>
#include <string>
#include <vector>

using namespace poko::mute;
namespace {
int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
  std::cerr << "FAIL line " << __LINE__ << ": " << #cond << '\n'; ++failures; \
} } while (0)

const Manifest kManifest{"sample", "V1?", {"app.mute", "dep.mute"}};

const std::vector<ProjectSource> kGoodSources{
  {"app.mute",
   "package \"sample\" version \"V1?\"\n"
   "allow: Net, Time\n"
   "import \"pkg://sample/dep@CalmOtter\" as dep\n"
   "fn main() -> i32 { return dep.value(); }\n"},
  {"dep.mute",
   "package \"sample/dep\" version \"CalmOtter\"\n"
   "fn value() -> i32 { return 7; }\n"},
};

void good_project() {
  // Bootstrap the canonical lock, then preflight against it.
  const auto bootstrap = run_preflight(kManifest, kGoodSources, std::nullopt);
  CHECK(bootstrap.build_error == BuildToolError::ok);
  CHECK(!bootstrap.lock_text.empty());
  const auto report = run_preflight(kManifest, kGoodSources, bootstrap.lock_text);
  CHECK(report.ok());
  CHECK(report.build_error == BuildToolError::ok);
  CHECK(report.package_count == 2);
  CHECK(report.sources.size() == 2);
  CHECK(report.sources[0].path == "app.mute");
  CHECK(report.sources[0].package_name == "sample");
  CHECK(report.sources[0].package_version == "V1?");
  CHECK(report.sources[0].capability_mask == (capability_net | capability_time));
  CHECK(report.sources[0].determinism.ok());
  CHECK(report.sources[1].capability_mask == 0);
  const std::string text = dump_preflight(report);
  CHECK(text.find("build: ok 2 package(s)\n") != std::string::npos);
  CHECK(text.find("source: app.mute\n") != std::string::npos);
  CHECK(text.find("  package: sample@V1?\n") != std::string::npos);
  CHECK(text.find("  caps: Net, Time\n") != std::string::npos);
  CHECK(text.find("  caps: none\n") != std::string::npos);
  CHECK(text.find("  determinism: ok\n") != std::string::npos);
  CHECK(text.rfind("preflight: ok\n") == text.size() - 14);
}

void determinism_failure() {
  const Manifest manifest{"sample", "V1?", {"app.mute"}};
  const std::vector<ProjectSource> sources{
    {"app.mute",
     "package \"sample\" version \"V1?\"\n"
     "fn main() -> i32 { return now(); }\n"},
  };
  const auto bootstrap = run_preflight(manifest, sources, std::nullopt);
  CHECK(bootstrap.build_error == BuildToolError::ok);
  const auto report = run_preflight(manifest, sources, bootstrap.lock_text);
  CHECK(!report.ok());
  CHECK(report.build_error == BuildToolError::ok);
  CHECK(report.sources.size() == 1);
  CHECK(!report.sources[0].determinism.ok());
  const std::string text = dump_preflight(report);
  CHECK(text.find("  determinism: 1 diagnostic(s)\n") != std::string::npos);
  CHECK(text.find("nondeterministic_operation") != std::string::npos);
  CHECK(text.rfind("preflight: failed\n") == text.size() - 18);
}

void lock_mismatch() {
  const auto bootstrap = run_preflight(kManifest, kGoodSources, std::nullopt);
  CHECK(bootstrap.build_error == BuildToolError::ok);
  std::string wrong = bootstrap.lock_text;
  const auto at = wrong.find("sample@V1? ");
  CHECK(at != std::string::npos);
  if (at != std::string::npos) wrong[at + 11] ^= 1;
  const auto report = run_preflight(kManifest, kGoodSources, wrong);
  CHECK(!report.ok());
  CHECK(report.build_error == BuildToolError::lock_mismatch);
  // Per-source analysis still runs so one preflight shows everything.
  CHECK(report.sources.size() == 2);
  CHECK(report.sources[0].parsed);
  const std::string text = dump_preflight(report);
  CHECK(text.find("build: lock_mismatch") != std::string::npos);
  CHECK(text.find("  caps: Net, Time\n") != std::string::npos);
  CHECK(text.rfind("preflight: failed\n") == text.size() - 18);
}

}  // namespace

int main() {
  good_project();
  determinism_failure();
  lock_mismatch();
  if (failures) { std::cerr << failures << " preflight test(s) failed\n"; return 1; }
  std::cout << "preflight tests passed\n";
  return 0;
}
