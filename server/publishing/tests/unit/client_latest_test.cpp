#include "poko/publishing/client_latest.hpp"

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
    std::cerr << "VER-10 failed: " << message << '\n';
    std::exit(1);
  }
}

ClientBuildRecord build(std::uint64_t position, std::uint64_t min_client_pos,
                        std::string windows_url, std::string apk_url) {
  ClientBuildRecord out;
  out.word = "Wobbly" + std::to_string(position);
  out.word_key = std::string(32, static_cast<char>('a' + position));
  out.position = position;
  out.min_client_pos = min_client_pos;
  out.manifest_cid = std::string(64, static_cast<char>('1' + position));
  out.registry_signature = std::string(128, static_cast<char>('2' + position));
  out.windows_url = std::move(windows_url);
  out.apk_url = std::move(apk_url);
  return out;
}

const char* const kBase = "https://github.com/RaftTheCrab/PokoX/releases/download/";

ClientBuildRecord release(std::uint64_t position, std::uint64_t min_client_pos) {
  const std::string prefix = std::string(kBase) + "pokox-" + std::to_string(position) + "/";
  return build(position, min_client_pos, prefix + "PokoX.exe", prefix + "PokoX.apk");
}
}  // namespace

int main() {
  // Build 3 needs a client at position 2 or later, so a position-1 client
  // must step through build 2 first.
  const std::vector<ClientBuildRecord> catalog{release(1, 0), release(2, 1), release(3, 2)};

  const auto stepping = resolve_client_latest(catalog, {ClientPlatform::windows, 1});
  check(stepping.ok(), "compatible build rejected");
  check(stepping.response->position == 2, "stepping-stone build not selected");
  check(stepping.response->update_available, "newer build not marked as update");
  check(stepping.response->installer_url.ends_with("/PokoX.exe"), "windows URL not returned");
  check(stepping.response->installer_url.find("api.github.com") == std::string::npos,
        "client/latest returned a GitHub API URL");

  const auto next = resolve_client_latest(catalog, {ClientPlatform::android, 2});
  check(next.ok() && next.response->position == 3, "latest build not offered after the step");
  check(next.response->update_available, "position 3 not marked as update for a position-2 client");
  check(next.response->installer_url.ends_with("/PokoX.apk"), "android URL not returned");

  const auto current = resolve_client_latest(catalog, {ClientPlatform::windows, 3});
  check(current.ok() && current.response->position == 3, "current build not returned");
  check(!current.response->update_available, "same-position build marked as update");

  // A client ahead of the catalog is never offered a downgrade.
  const auto ahead = resolve_client_latest(catalog, {ClientPlatform::windows, 100});
  check(ahead.ok() && ahead.response->position == 3 && !ahead.response->update_available,
        "client ahead of the catalog offered a downgrade");

  // Unpublished rows are invisible.
  std::vector<ClientBuildRecord> withdrawn = catalog;
  withdrawn[2].published = false;
  const auto fallback = resolve_client_latest(withdrawn, {ClientPlatform::windows, 2});
  check(fallback.ok() && fallback.response->position == 2, "withdrawn build still served");

  // The Worker must hand out direct asset URLs, never the GitHub API.
  std::vector<ClientBuildRecord> bad = catalog;
  bad[1].windows_url = "https://api.github.com/repos/RaftTheCrab/PokoX/releases/assets/99";
  check(resolve_client_latest(bad, {ClientPlatform::windows, 1}).error ==
            ClientLatestError::endpoint_misconfigured,
        "GitHub API URL accepted");

  // Every build needs a newer client than the caller has.
  const std::vector<ClientBuildRecord> gated{release(3, 5)};
  check(resolve_client_latest(gated, {ClientPlatform::windows, 1}).error ==
            ClientLatestError::no_compatible_build,
        "gated catalog served an incompatible build");

  const std::vector<ClientBuildRecord> empty;
  check(resolve_client_latest(empty, {ClientPlatform::windows, 1}).error ==
            ClientLatestError::empty_catalog,
        "empty catalog not reported");

  std::cout << "VER-10 client/latest endpoint model passed\n";
}
