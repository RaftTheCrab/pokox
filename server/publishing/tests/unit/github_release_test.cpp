#include "poko/publishing/github_release.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace poko::publishing;

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "VER-09 failed: " << message << '\n';
    std::exit(1);
  }
}

ClientReleaseAsset asset(ClientAssetKind kind, std::string name, char hash) {
  return {kind, std::move(name), std::string(64, hash), 1024};
}
}  // namespace

int main() {
  const std::vector<ClientReleaseAsset> assets{
      asset(ClientAssetKind::windows_installer, "PokoX-Setup.exe", '1'),
      asset(ClientAssetKind::android_apk, "PokoX.apk", '2'),
      asset(ClientAssetKind::manifest, "manifest.cbor", '3'),
      asset(ClientAssetKind::signature, "manifest.sig", '4')};

  const auto result = plan_github_release(
      "RaftTheCrab/PokoX", "SecretV1?", "0123456789abcdef0123456789abcdef", 42, assets);
  check(result.ok(), "valid release plan rejected");
  check(result.plan->tag == "pokox-42-0123456789abcdef0123456789abcdef",
        "Git-safe immutable tag changed");
  check(result.plan->display_word == "SecretV1?", "word not preserved as display name");
  check(result.plan->assets.size() == 4 && result.plan->download_urls.size() == 4,
        "release does not contain all four assets");
  check(result.plan->download_urls[0].ends_with("/PokoX-Setup.exe"),
        "direct asset URL malformed");

  auto missing = assets;
  missing.pop_back();
  check(plan_github_release("RaftTheCrab/PokoX", "publish",
                            "0123456789abcdef0123456789abcdef", 1, missing).error ==
            GitHubReleaseError::missing_asset,
        "release without detached signature accepted");

  auto duplicate = assets;
  duplicate[1].kind = ClientAssetKind::windows_installer;
  check(plan_github_release("RaftTheCrab/PokoX", "publish",
                            "0123456789abcdef0123456789abcdef", 1, duplicate).error ==
            GitHubReleaseError::duplicate_asset,
        "duplicate asset kind accepted");

  std::cout << "VER-09 GitHub release plan passed\n";
}
